// SPDX-License-Identifier: Apache-2.0
/*
 * NOSTRA on-device voice: the Mosaico joins the Agora RTC channel itself over
 * duplex WHIP (WebRTC), so the NOSTRA agent hears the onboard microphone and
 * speaks through the onboard speaker. No phone, browser or relay is involved.
 *
 * Media pipeline and WHIP signaling are adapted from the Mosaico MyBot demo
 * (github.com/qiuyanli1990/mosaico-BotStation), which derives agora_signaling.*
 * from Agora's demo for coin0/esp-webrtc-solution (dev/agora-demo).
 *
 *   ES8311 mic + DAC ref (48 kHz) -> ESP-SR AEC -> Opus 48 kHz mono -> Agora
 *   Agora -> Opus decode -> I2S render -> ES8311 speaker
 */
#include "app_voice.h"

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "aec_processor.h"
#include "agora_signaling.h"
#include "audio_render.h"
#include "av_render.h"
#include "av_render_default.h"
#include "bsp/esp_mosaico.h"
#include "esp_audio_dec_default.h"
#include "esp_audio_enc_default.h"
#include "esp_capture.h"
#include "esp_codec_dev.h"
#include "esp_log.h"
#include "esp_peer_default.h"
#include "esp_timer.h"
#include "esp_webrtc.h"
#include "freertos/FreeRTOS.h"
#include "media_lib_adapter.h"
#include "media_lib_os.h"
#include "mic_capture.h"

static const char *TAG = "app_voice";

#define VOICE_SAMPLE_RATE 48000
#define VOICE_CHANNELS    1

static bool s_ready;
static esp_codec_dev_handle_t s_speaker;
static esp_codec_dev_handle_t s_mic;
static esp_capture_handle_t s_capture;
static av_render_handle_t s_player;
static audio_render_handle_t s_gate;
static esp_webrtc_handle_t s_webrtc;
static atomic_bool s_enabled;
static atomic_uint s_volume = APP_VOICE_DEFAULT_VOLUME;
static volatile bool s_connected;
static volatile bool s_failed;
static char *s_token; /* signaling keeps pointers to the bearer token and URL, */
static char *s_url;   /* so both must outlive the caller's JSON response    */

/* ── Speaker renderer that is muted until the call is connected ─────────── */

typedef struct {
    audio_render_handle_t inner;
    unsigned applied_volume;
} gate_t;

static audio_render_handle_t gate_init(void *config, int size)
{
    if (size != sizeof(gate_t)) {
        return NULL;
    }
    gate_t *gate = calloc(1, sizeof(*gate));
    if (gate) {
        *gate = *(gate_t *)config;
    }
    return gate;
}

static int gate_open(audio_render_handle_t handle, av_render_audio_frame_info_t *info)
{
    gate_t *gate = handle;
    int result = audio_render_open(gate->inner, info);
    if (!result) {
        gate->applied_volume = atomic_load(&s_volume);
        result = esp_codec_dev_set_out_vol(s_speaker, gate->applied_volume);
        if (result != ESP_CODEC_DEV_OK) {
            audio_render_close(gate->inner);
        }
    }
    return result;
}

static int gate_write(audio_render_handle_t handle, av_render_audio_frame_t *frame)
{
    gate_t *gate = handle;
    if (!atomic_load(&s_enabled)) {
        return 0;
    }
    unsigned requested = atomic_load(&s_volume);
    if (requested != gate->applied_volume) {
        if (esp_codec_dev_set_out_vol(s_speaker, requested) != ESP_CODEC_DEV_OK) {
            return -1;
        }
        gate->applied_volume = requested;
    }
    /* Boost the agent's voice (16-bit PCM) with saturation. The ES8311 loops
     * the DAC output back into the capture's right slot, so AEC still sees the
     * boosted signal as its reference. */
    if (APP_VOICE_OUTPUT_GAIN > 1 && frame->data && frame->size >= 2) {
        int16_t *pcm = (int16_t *)frame->data;
        const size_t n = frame->size / sizeof(int16_t);
        for (size_t i = 0; i < n; ++i) {
            int32_t v = (int32_t)pcm[i] * APP_VOICE_OUTPUT_GAIN;
            pcm[i] = v > 32767 ? 32767 : (v < -32768 ? -32768 : (int16_t)v);
        }
    }
    return audio_render_write(gate->inner, frame);
}

static int gate_latency(audio_render_handle_t h, uint32_t *latency)
{
    return audio_render_get_latency(((gate_t *)h)->inner, latency);
}

static int gate_info(audio_render_handle_t h, av_render_audio_frame_info_t *info)
{
    return audio_render_get_frame_info(((gate_t *)h)->inner, info);
}

static int gate_speed(audio_render_handle_t h, float speed)
{
    return audio_render_set_speed(((gate_t *)h)->inner, speed);
}

static int gate_close(audio_render_handle_t h)
{
    return audio_render_close(((gate_t *)h)->inner);
}

static void gate_free(audio_render_handle_t h)
{
    gate_t *gate = h;
    audio_render_free_handle(gate->inner);
    free(gate);
}

/* Opus and DTLS need larger stacks than the library defaults. */
static void media_thread_schedule(const char *name, media_lib_thread_cfg_t *config)
{
    if (strcmp(name, "aenc_0") == 0) {
        config->stack_size = 40 * 1024;
        config->priority = 10;
        config->core_id = 1;
    } else if (strcmp(name, "AUD_SRC") == 0 || strcmp(name, "Adec") == 0) {
        config->stack_size = 40 * 1024;
        config->priority = 15;
    } else if (strcmp(name, "pc_task") == 0) {
        config->stack_size = 25 * 1024;
        config->priority = 18;
        config->core_id = 1;
    }
}

static void capture_thread_schedule(const char *name, esp_capture_thread_schedule_cfg_t *config)
{
    media_lib_thread_cfg_t schedule = {
        .stack_size = config->stack_size,
        .priority = config->priority,
        .core_id = config->core_id,
    };
    media_thread_schedule(name, &schedule);
    config->stack_size = schedule.stack_size;
    config->priority = schedule.priority;
    config->core_id = schedule.core_id;
    config->stack_in_ext = true;
}

static void media_close(void)
{
    atomic_store(&s_enabled, false);
    if (s_capture) {
        esp_capture_close(s_capture);
        s_capture = NULL;
    }
    if (s_player) {
        av_render_close(s_player);
        s_player = NULL;
    }
    if (s_gate) {
        audio_render_free_handle(s_gate);
        s_gate = NULL;
    }
}

static esp_err_t media_open(esp_webrtc_media_provider_t *provider)
{
    atomic_store(&s_enabled, false);
    esp_capture_cfg_t capture_config = {
        .sync_mode = ESP_CAPTURE_SYNC_MODE_NONE,
        .audio_src = mic_capture_source(),
    };
    if (esp_capture_open(&capture_config, &s_capture) != ESP_CAPTURE_ERR_OK) {
        s_capture = NULL;
        return ESP_FAIL;
    }
    i2s_render_cfg_t output_config = {.fixed_clock = true, .play_handle = s_speaker};
    audio_render_handle_t inner = av_render_alloc_i2s_render(&output_config);
    if (!inner) {
        media_close();
        return ESP_ERR_NO_MEM;
    }
    gate_t gate_context = {.inner = inner};
    audio_render_cfg_t gate_config = {
        .ops = {.init = gate_init, .open = gate_open, .write = gate_write,
                .get_latency = gate_latency, .get_frame_info = gate_info,
                .set_speed = gate_speed, .close = gate_close, .deinit = gate_free},
        .cfg = &gate_context,
        .cfg_size = sizeof(gate_context),
    };
    s_gate = audio_render_alloc_handle(&gate_config);
    if (!s_gate) {
        audio_render_free_handle(inner);
        media_close();
        return ESP_ERR_NO_MEM;
    }
    av_render_cfg_t config = {
        .audio_render = s_gate,
        .audio_raw_fifo_size = 4 * 1024,
        .audio_render_fifo_size = 16 * 1024,
        .allow_drop_data = false,
    };
    s_player = av_render_open(&config);
    if (!s_player || av_render_set_audio_threshold(s_player, 4800 * sizeof(int16_t)) != 0) {
        media_close();
        return ESP_FAIL;
    }
    *provider = (esp_webrtc_media_provider_t) {.capture = s_capture, .player = s_player};
    return ESP_OK;
}

/* Data-channel messages (agent state/transcripts) are not shown on screen. */
static int on_custom_data(esp_webrtc_custom_data_via_t via, uint8_t *data, int size, void *ctx)
{
    (void)via;
    (void)data;
    (void)size;
    (void)ctx;
    return 0;
}

static int webrtc_event_handler(esp_webrtc_event_t *event, void *ctx)
{
    (void)ctx;
    switch (event->type) {
    case ESP_WEBRTC_EVENT_CONNECTING:
        ESP_LOGI(TAG, "WebRTC connecting");
        break;
    case ESP_WEBRTC_EVENT_PAIRED:
        ESP_LOGI(TAG, "WebRTC ICE pair selected");
        break;
    case ESP_WEBRTC_EVENT_CONNECTED:
        s_connected = true;
        s_failed = false;
        atomic_store(&s_enabled, true);
        ESP_LOGI(TAG, "WebRTC connected: Mosaico mic/speaker are live in the Agora channel");
        break;
    case ESP_WEBRTC_EVENT_CONNECT_FAILED:
        s_connected = false;
        s_failed = true;
        ESP_LOGE(TAG, "WebRTC connection failed");
        break;
    case ESP_WEBRTC_EVENT_DISCONNECTED:
        s_connected = false;
        s_failed = true;
        atomic_store(&s_enabled, false);
        ESP_LOGW(TAG, "WebRTC disconnected");
        break;
    default:
        break;
    }
    return 0;
}

esp_err_t app_voice_init(void)
{
    if (s_ready) {
        return ESP_OK;
    }
    if (media_lib_add_default_adapter() != ESP_OK) {
        return ESP_FAIL;
    }
    media_lib_thread_set_schedule_cb(media_thread_schedule);
    if (esp_capture_set_thread_scheduler(capture_thread_schedule) != ESP_CAPTURE_ERR_OK) {
        return ESP_FAIL;
    }
    if (esp_audio_enc_register_default() != ESP_AUDIO_ERR_OK ||
        esp_audio_dec_register_default() != ESP_AUDIO_ERR_OK) {
        return ESP_FAIL;
    }
    s_speaker = bsp_audio_codec_speaker_init();
    s_mic = bsp_audio_codec_microphone_init();
    if (!s_speaker || !s_mic) {
        ESP_LOGE(TAG, "ES8311 speaker/microphone unavailable");
        return ESP_FAIL;
    }
    esp_err_t err = aec_processor_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "AEC init failed: %s", esp_err_to_name(err));
        return err;
    }
    mic_capture_set_microphone(s_mic);
    s_ready = true;
    ESP_LOGI(TAG, "On-device voice ready (ES8311 + AEC + Opus 48 kHz)");
    return ESP_OK;
}

esp_err_t app_voice_start(const char *whip_url, const char *bearer_token)
{
    if (!s_ready || !whip_url || !whip_url[0] || !bearer_token || !bearer_token[0]) {
        return ESP_ERR_INVALID_STATE;
    }
    app_voice_stop();

    s_token = strdup(bearer_token);
    s_url = strdup(whip_url);
    if (!s_token || !s_url) {
        app_voice_stop();
        return ESP_ERR_NO_MEM;
    }
    s_connected = false;
    s_failed = false;

    esp_peer_default_cfg_t peer_cfg = {
        .rtp_cfg = {
            .audio_recv_jitter = {.cache_timeout = 200, .resend_delay = 20},
        },
    };
    agora_signaling_cfg_t signaling_cfg = {.bearer_token = s_token};
    esp_webrtc_cfg_t cfg = {
        .peer_cfg = {
            .audio_info = {
                .codec = ESP_PEER_AUDIO_CODEC_OPUS,
                .sample_rate = VOICE_SAMPLE_RATE,
                .channel = VOICE_CHANNELS,
            },
            .video_info = {.codec = ESP_PEER_VIDEO_CODEC_NONE},
            .audio_dir = ESP_PEER_MEDIA_DIR_SEND_RECV,
            .video_dir = ESP_PEER_MEDIA_DIR_NONE,
            .enable_data_channel = true,
            .no_auto_reconnect = true,
            .on_custom_data = on_custom_data,
            .extra_cfg = &peer_cfg,
            .extra_size = sizeof(peer_cfg),
        },
        .signaling_cfg = {
            .signal_url = s_url,
            .extra_cfg = &signaling_cfg,
            .extra_size = sizeof(signaling_cfg),
        },
        .peer_impl = esp_peer_get_default_impl(),
        .signaling_impl = agora_signaling_get_impl(),
    };

    ESP_LOGI(TAG, "WHIP offer -> %s", s_url);
    int ret = esp_webrtc_open(&cfg, &s_webrtc);
    if (ret != ESP_PEER_ERR_NONE) {
        s_webrtc = NULL;
        ESP_LOGE(TAG, "esp_webrtc_open failed: %d", ret);
        app_voice_stop();
        return ESP_FAIL;
    }
    esp_webrtc_media_provider_t provider = {0};
    if (media_open(&provider) != ESP_OK ||
        esp_webrtc_set_media_provider(s_webrtc, &provider) != ESP_PEER_ERR_NONE ||
        esp_webrtc_set_event_handler(s_webrtc, webrtc_event_handler, NULL) != ESP_PEER_ERR_NONE) {
        ESP_LOGE(TAG, "Failed to attach media to WebRTC");
        app_voice_stop();
        return ESP_FAIL;
    }
    ret = esp_webrtc_start(s_webrtc);
    if (ret != ESP_PEER_ERR_NONE) {
        ESP_LOGE(TAG, "WHIP signaling failed: %d", ret);
        app_voice_stop();
        return ESP_FAIL;
    }
    return ESP_OK;
}

bool app_voice_wait_connected(uint32_t timeout_ms)
{
    const int64_t deadline = esp_timer_get_time() + (int64_t)timeout_ms * 1000;
    while (!s_connected && !s_failed && s_webrtc && esp_timer_get_time() < deadline) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    return s_connected;
}

bool app_voice_is_connected(void)
{
    return s_connected;
}

void app_voice_stop(void)
{
    if (s_webrtc) {
        esp_webrtc_handle_t handle = s_webrtc;
        s_webrtc = NULL;
        ESP_LOGI(TAG, "Closing WebRTC session");
        esp_webrtc_close(handle);
    }
    media_close();
    s_connected = false;
    free(s_token);
    s_token = NULL;
    free(s_url);
    s_url = NULL;
}

void app_voice_set_volume(unsigned volume)
{
    atomic_store(&s_volume, volume > 100 ? 100 : volume);
}
