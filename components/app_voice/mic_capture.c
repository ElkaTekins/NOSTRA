// SPDX-License-Identifier: Apache-2.0
/*
 * Onboard-microphone capture source for esp_capture.
 * Adapted from the Mosaico MyBot demo (usb_capture.c), microphone path only:
 * ES8311 delivers interleaved [ADC mic, DAC reference] at 48 kHz; both feed the
 * ESP-SR AEC so the agent's own voice from the speaker is not sent back.
 */
#include "mic_capture.h"

#include <stdatomic.h>
#include <string.h>

#include "aec_processor.h"
#include "esp_attr.h"
#include "esp_log.h"

static const char *TAG = "voice_mic";

static atomic_bool s_started;
static uint64_t s_samples_read;
static esp_codec_dev_handle_t s_mic;
static bool s_mic_open;
/* esp_codec_dev_read copies from the I2S driver's internal DMA buffers. */
static EXT_RAM_BSS_ATTR int16_t s_frame[AEC_CAPTURE_FRAMES_48K * AEC_CAPTURE_CHANNELS];

void mic_capture_set_microphone(esp_codec_dev_handle_t handle)
{
    s_mic = handle;
}

static bool open_microphone(void)
{
    if (!s_mic) {
        return false;
    }
    esp_codec_dev_sample_info_t info = {
        .sample_rate = 48000,
        .bits_per_sample = 16,
        /* ES8311 REG44=0x58 supplies ADC-left and DAC-reference-right. */
        .channel = AEC_CAPTURE_CHANNELS,
        .channel_mask = 0,
    };
    int result = esp_codec_dev_open(s_mic, &info);
    if (result != ESP_CODEC_DEV_OK) {
        esp_codec_dev_close(s_mic);
        ESP_LOGE(TAG, "Open onboard microphone failed: %d", result);
        return false;
    }
    int reference_config = 0;
    result = esp_codec_dev_read_reg(s_mic, 0x44, &reference_config);
    if (result != ESP_CODEC_DEV_OK || (reference_config & 0x70) != 0x50) {
        ESP_LOGE(TAG, "ES8311 DAC reference is unavailable: REG44=0x%02x, error=%d",
                 reference_config, result);
        esp_codec_dev_close(s_mic);
        return false;
    }
    if (esp_codec_dev_set_in_gain(s_mic, 30.0f) != ESP_CODEC_DEV_OK) {
        ESP_LOGW(TAG, "Set onboard microphone gain failed");
    }
    s_mic_open = true;
    ESP_LOGI(TAG, "Microphone open: 48 kHz stereo [mic, DAC ref], gain 30 dB");
    return true;
}

static esp_capture_err_t source_open(esp_capture_audio_src_if_t *src)
{
    (void)src;
    return ESP_CAPTURE_ERR_OK;
}

static esp_capture_err_t source_codecs(esp_capture_audio_src_if_t *src,
                                       const esp_capture_format_id_t **codecs, uint8_t *count)
{
    (void)src;
    static const esp_capture_format_id_t pcm = ESP_CAPTURE_FMT_ID_PCM;
    *codecs = &pcm;
    *count = 1;
    return ESP_CAPTURE_ERR_OK;
}

static esp_capture_err_t source_caps(esp_capture_audio_src_if_t *src,
                                     esp_capture_audio_info_t *requested,
                                     esp_capture_audio_info_t *actual)
{
    (void)src;
    if (requested->format_id != ESP_CAPTURE_FMT_ID_PCM) {
        return ESP_CAPTURE_ERR_NOT_SUPPORTED;
    }
    *actual = (esp_capture_audio_info_t) {
        .format_id = ESP_CAPTURE_FMT_ID_PCM,
        .sample_rate = 48000,
        .channel = 1,
        .bits_per_sample = 16,
    };
    return ESP_CAPTURE_ERR_OK;
}

static esp_capture_err_t source_fixed(esp_capture_audio_src_if_t *src,
                                      const esp_capture_audio_info_t *caps)
{
    (void)src;
    return caps->format_id == ESP_CAPTURE_FMT_ID_PCM && caps->sample_rate == 48000 &&
           caps->channel == 1 && caps->bits_per_sample == 16 ?
           ESP_CAPTURE_ERR_OK : ESP_CAPTURE_ERR_NOT_SUPPORTED;
}

static esp_capture_err_t source_start(esp_capture_audio_src_if_t *src)
{
    (void)src;
    s_samples_read = 0;
    if (aec_processor_reset() != ESP_OK) {
        ESP_LOGE(TAG, "Could not reset AEC processing");
        return ESP_CAPTURE_ERR_INTERNAL;
    }
    if (!open_microphone()) {
        return ESP_CAPTURE_ERR_NOT_SUPPORTED;
    }
    atomic_store(&s_started, true);
    return ESP_CAPTURE_ERR_OK;
}

static esp_capture_err_t source_read(esp_capture_audio_src_if_t *src,
                                     esp_capture_stream_frame_t *frame)
{
    (void)src;
    if (!frame || !frame->data || frame->size <= 0 || frame->size % 2) {
        return ESP_CAPTURE_ERR_INVALID_ARG;
    }
    if (!atomic_load(&s_started) || !s_mic || !s_mic_open) {
        return ESP_CAPTURE_ERR_INVALID_STATE;
    }
    size_t samples = frame->size / sizeof(int16_t);
    size_t produced = 0;
    while (produced < samples && atomic_load(&s_started)) {
        produced += aec_processor_read_microphone_48k((int16_t *)frame->data + produced,
                                                      samples - produced);
        if (produced == samples) {
            break;
        }
        /* I2S paces capture; no second software clock. */
        int result = esp_codec_dev_read(s_mic, s_frame, sizeof(s_frame));
        if (result != ESP_CODEC_DEV_OK) {
            ESP_LOGE(TAG, "Read microphone/DAC reference failed: %d", result);
            return ESP_CAPTURE_ERR_INTERNAL;
        }
        if (aec_processor_feed_capture_48k(s_frame, AEC_CAPTURE_FRAMES_48K) != ESP_OK) {
            ESP_LOGE(TAG, "AEC processing failed");
            return ESP_CAPTURE_ERR_INTERNAL;
        }
    }
    if (produced != samples) {
        return ESP_CAPTURE_ERR_INVALID_STATE;
    }
    frame->pts = s_samples_read * 1000 / 48000;
    s_samples_read += samples;
    return ESP_CAPTURE_ERR_OK;
}

static esp_capture_err_t source_stop(esp_capture_audio_src_if_t *src)
{
    (void)src;
    atomic_store(&s_started, false);
    if (s_mic_open) {
        esp_codec_dev_close(s_mic);
        s_mic_open = false;
    }
    return ESP_CAPTURE_ERR_OK;
}

esp_capture_audio_src_if_t *mic_capture_source(void)
{
    static esp_capture_audio_src_if_t source = {
        .open = source_open, .close = source_stop, .start = source_start, .stop = source_stop,
        .get_support_codecs = source_codecs, .set_fixed_caps = source_fixed,
        .negotiate_caps = source_caps, .read_frame = source_read,
    };
    return &source;
}
