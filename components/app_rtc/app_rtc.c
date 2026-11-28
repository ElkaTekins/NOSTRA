// SPDX-License-Identifier: Apache-2.0

#include "app_rtc.h"
#include "app_voice.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static const char *TAG = "app_rtc";

/*
 * All backend traffic runs on one worker task so the UI thread never blocks on
 * HTTPS round-trips to the cloud backend. Commands are processed strictly in
 * order: connect → phase events → result → disconnect.
 */
#define HTTP_TIMEOUT_MS        15000  /* Render can be slow to answer right after waking */
#define WARMUP_TIMEOUT_MS      60000  /* Render free tier cold start */
#define PHASE_EVENT_MAX_AGE_MS 4000   /* older phase prompts are dropped, not spoken late */
#define VOICE_CONNECT_TIMEOUT_MS 20000 /* ICE + DTLS to the Agora WHIP gateway */

typedef enum {
    RTC_CMD_WARMUP,
    RTC_CMD_CONNECT,
    RTC_CMD_EVENT,
    RTC_CMD_DISCONNECT,
} rtc_cmd_type_t;

typedef struct {
    rtc_cmd_type_t type;
    char event[16];
    char predicted_class[32];
    char quality[16];
    char session_id[40];
    float vote_share;
    bool has_result;
    TickType_t queued_at;
} rtc_cmd_t;

static app_rtc_config_t s_config;
static bool s_initialized = false;
static volatile bool s_connected = false;
static char s_current_agent_id[128] = {0};
static char s_current_channel[64] = {0};
static QueueHandle_t s_queue = NULL;
static bool s_voice_ready = false;

static void warmup(void)
{
    char url[256];
    snprintf(url, sizeof(url), "%s/health", s_config.backend_url);
    esp_http_client_config_t http_cfg = {
        .url = url,
        .method = HTTP_METHOD_GET,
        .timeout_ms = WARMUP_TIMEOUT_MS,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };
    esp_http_client_handle_t client = esp_http_client_init(&http_cfg);
    if (!client) {
        return;
    }
    esp_err_t err = esp_http_client_perform(client);
    int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
    if (err == ESP_OK && status == 200) {
        ESP_LOGI(TAG, "Backend is awake (%s)", url);
    } else {
        ESP_LOGW(TAG, "Backend warm-up failed: %s HTTP %d", esp_err_to_name(err), status);
    }
}

static esp_err_t http_post_json(const char *url, const char *body,
                                const char *device_key,
                                char *resp_buf, size_t resp_size,
                                int *out_status)
{
    esp_http_client_config_t http_cfg = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = HTTP_TIMEOUT_MS,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };
    esp_http_client_handle_t client = esp_http_client_init(&http_cfg);
    if (!client) {
        ESP_LOGE(TAG, "Failed to init HTTP client for %s", url);
        return ESP_FAIL;
    }

    esp_http_client_set_header(client, "Content-Type", "application/json");
    if (device_key && device_key[0] != '\0') {
        esp_http_client_set_header(client, "x-device-key", device_key);
    }

    const int body_len = (int)strlen(body);
    esp_err_t err = esp_http_client_open(client, body_len);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "HTTP open failed for %s: %s", url, esp_err_to_name(err));
        esp_http_client_cleanup(client);
        return err;
    }

    esp_http_client_write(client, body, body_len);
    esp_http_client_fetch_headers(client);
    int status = esp_http_client_get_status_code(client);
    int read_len = esp_http_client_read(client, resp_buf, (int)resp_size - 1);
    esp_http_client_cleanup(client);

    resp_buf[read_len > 0 ? read_len : 0] = '\0';
    if (out_status) {
        *out_status = status;
    }
    return ESP_OK;
}

static void do_disconnect(void);

static esp_err_t do_connect(void)
{
    if (s_connected) {
        ESP_LOGW(TAG, "Already connected (agentId=%s)", s_current_agent_id);
        return ESP_OK;
    }

    ESP_LOGI(TAG, "Preparing Agora agent session with backend %s...", s_config.backend_url);

    char url[256];
    snprintf(url, sizeof(url), "%s/api/device/session-prepare", s_config.backend_url);
    char req_body[128];
    snprintf(req_body, sizeof(req_body), "{\"deviceId\":\"%s\"}", s_config.device_id);

    static char resp_buf[2048];
    int status = 0;
    esp_err_t err = http_post_json(url, req_body, s_config.device_key, resp_buf, sizeof(resp_buf), &status);
    if (err != ESP_OK) {
        return err;
    }
    if (status != 200 && status != 201) {
        ESP_LOGE(TAG, "session-prepare returned HTTP %d: %.256s", status, resp_buf);
        return ESP_FAIL;
    }

    cJSON *root = cJSON_Parse(resp_buf);
    if (!root) {
        ESP_LOGE(TAG, "Failed to parse session-prepare JSON response");
        return ESP_FAIL;
    }
    cJSON *channel_item = cJSON_GetObjectItem(root, "channel");
    cJSON *uid_item = cJSON_GetObjectItem(root, "uid");
    cJSON *whip_url_item = cJSON_GetObjectItem(root, "whipUrl");
    cJSON *whip_token_item = cJSON_GetObjectItem(root, "whipToken");
    if (!cJSON_IsString(channel_item) || !cJSON_IsString(uid_item) ||
        !cJSON_IsString(whip_url_item) || !cJSON_IsString(whip_token_item)) {
        ESP_LOGE(TAG, "session-prepare response missing channel, uid or WHIP credential");
        cJSON_Delete(root);
        return ESP_FAIL;
    }
    strlcpy(s_current_channel, channel_item->valuestring, sizeof(s_current_channel));
    ESP_LOGI(TAG, "Session prepared: channel=%s uid=%s", s_current_channel, uid_item->valuestring);

    /* Start the agent first, then join over WHIP (same order as the MyBot demo):
     * the duplex gateway closed a session that joined an empty channel. */
    snprintf(url, sizeof(url), "%s/api/device/session-start", s_config.backend_url);
    char start_body[256];
    snprintf(start_body, sizeof(start_body), "{\"deviceId\":\"%s\",\"channel\":\"%s\"}",
             s_config.device_id, s_current_channel);
    static char start_resp[512];
    status = 0;
    err = http_post_json(url, start_body, s_config.device_key, start_resp, sizeof(start_resp), &status);
    if (err != ESP_OK || (status != 200 && status != 201)) {
        ESP_LOGE(TAG, "session-start returned HTTP %d: %.256s", status, start_resp);
        cJSON_Delete(root);
        s_current_channel[0] = '\0';
        return err != ESP_OK ? err : ESP_FAIL;
    }
    cJSON *agent_root = cJSON_Parse(start_resp);
    cJSON *agent_id = agent_root ? cJSON_GetObjectItem(agent_root, "agentId") : NULL;
    if (!cJSON_IsString(agent_id)) {
        ESP_LOGE(TAG, "session-start response missing agentId");
        cJSON_Delete(agent_root);
        cJSON_Delete(root);
        s_current_channel[0] = '\0';
        return ESP_FAIL;
    }
    strlcpy(s_current_agent_id, agent_id->valuestring, sizeof(s_current_agent_id));
    cJSON_Delete(agent_root);
    ESP_LOGI(TAG, "Agora agent started, agentId=%s; joining channel", s_current_agent_id);

    /* app_voice_start copies the URL and token, so the JSON can be freed after. */
    err = s_voice_ready ? app_voice_start(whip_url_item->valuestring, whip_token_item->valuestring)
                        : ESP_ERR_INVALID_STATE;
    cJSON_Delete(root);
    if (err != ESP_OK || !app_voice_wait_connected(VOICE_CONNECT_TIMEOUT_MS)) {
        ESP_LOGE(TAG, "Mosaico could not join the Agora channel; stopping the agent");
        app_voice_stop();
        s_connected = true; /* let do_disconnect send session-stop */
        do_disconnect();
        return ESP_FAIL;
    }
    ESP_LOGI(TAG, "Mosaico joined Agora channel %s", s_current_channel);

    s_connected = true;
    return ESP_OK;
}

static void do_event(const rtc_cmd_t *cmd)
{
    if (!s_connected) {
        ESP_LOGD(TAG, "Dropping event %s: no active voice session", cmd->event);
        return;
    }
    /* A phase prompt that waited behind a slow connect would be spoken at the
     * wrong time; drop it. Results are always delivered. */
    if (!cmd->has_result && strcmp(cmd->event, "no_result") != 0 &&
        (xTaskGetTickCount() - cmd->queued_at) > pdMS_TO_TICKS(PHASE_EVENT_MAX_AGE_MS)) {
        ESP_LOGI(TAG, "Dropping stale phase event %s", cmd->event);
        return;
    }

    char body[768]; /* room for a worst-case %.4f float */
    if (cmd->has_result) {
        snprintf(body, sizeof(body),
                 "{\"deviceId\":\"%s\",\"agentId\":\"%s\",\"event\":\"result\","
                 "\"result\":{\"predictedClass\":\"%s\",\"voteShare\":%.4f,\"quality\":\"%s\"%s%s%s}}",
                 s_config.device_id, s_current_agent_id, cmd->predicted_class,
                 (double)cmd->vote_share, cmd->quality,
                 cmd->session_id[0] ? ",\"sessionId\":\"" : "", cmd->session_id,
                 cmd->session_id[0] ? "\"" : "");
    } else {
        snprintf(body, sizeof(body), "{\"deviceId\":\"%s\",\"agentId\":\"%s\",\"event\":\"%s\"}",
                 s_config.device_id, s_current_agent_id, cmd->event);
    }

    char url[256];
    snprintf(url, sizeof(url), "%s/api/device/session-event", s_config.backend_url);
    char resp_buf[256];
    int status = 0;
    esp_err_t err = http_post_json(url, body, s_config.device_key, resp_buf, sizeof(resp_buf), &status);
    if (err == ESP_OK && (status == 404 || status == 410)) {
        /* Agent is gone (idle timeout, 3-min cap, or backend restart): forget it
         * so the next Start/Repeat opens a fresh session. */
        ESP_LOGW(TAG, "Voice session %s ended on the backend (HTTP %d)", s_current_agent_id, status);
        s_current_agent_id[0] = '\0';
        s_current_channel[0] = '\0';
        s_connected = false;
    } else if (err != ESP_OK || status != 200) {
        ESP_LOGW(TAG, "session-event %s failed: HTTP %d (%s) %.128s",
                 cmd->has_result ? "result" : cmd->event, status, esp_err_to_name(err), resp_buf);
    } else {
        ESP_LOGI(TAG, "Agent notified: %s", cmd->has_result ? cmd->predicted_class : cmd->event);
    }
}

static void do_disconnect(void)
{
    if (!s_connected) {
        app_voice_stop();
        return;
    }
    char url[256];
    snprintf(url, sizeof(url), "%s/api/device/session-stop", s_config.backend_url);
    char req_body[256];
    snprintf(req_body, sizeof(req_body), "{\"deviceId\":\"%s\",\"agentId\":\"%s\"}",
             s_config.device_id, s_current_agent_id);
    char resp_buf[512];
    int status = 0;
    esp_err_t err = http_post_json(url, req_body, s_config.device_key, resp_buf, sizeof(resp_buf), &status);
    if (err != ESP_OK || status != 200) {
        ESP_LOGW(TAG, "session-stop returned HTTP %d (err=%s)", status, esp_err_to_name(err));
    } else {
        ESP_LOGI(TAG, "Agent session stopped: %s", s_current_agent_id);
    }
    s_current_agent_id[0] = '\0';
    s_current_channel[0] = '\0';
    s_connected = false;
}

static void rtc_worker(void *arg)
{
    (void)arg;
    rtc_cmd_t cmd;
    for (;;) {
        if (xQueueReceive(s_queue, &cmd, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        switch (cmd.type) {
        case RTC_CMD_WARMUP:
            if (!s_voice_ready) {
                esp_err_t verr = app_voice_init();
                s_voice_ready = verr == ESP_OK;
                if (!s_voice_ready) {
                    ESP_LOGE(TAG, "On-device voice unavailable: %s", esp_err_to_name(verr));
                }
            }
            warmup();
            break;
        case RTC_CMD_CONNECT: {
            esp_err_t err = do_connect();
            if (err != ESP_OK) {
                ESP_LOGW(TAG, "Voice guidance unavailable: %s", esp_err_to_name(err));
            }
            break;
        }
        case RTC_CMD_EVENT:
            do_event(&cmd);
            break;
        case RTC_CMD_DISCONNECT:
            do_disconnect();
            break;
        }
    }
}

static esp_err_t enqueue(const rtc_cmd_t *cmd)
{
    if (!s_initialized || s_config.backend_url[0] == '\0') {
        return ESP_ERR_INVALID_STATE;
    }
    rtc_cmd_t stamped = *cmd;
    stamped.queued_at = xTaskGetTickCount();
    if (xQueueSend(s_queue, &stamped, 0) != pdTRUE) {
        ESP_LOGW(TAG, "RTC command queue full; dropping command %d", cmd->type);
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

esp_err_t app_rtc_init(const app_rtc_config_t *config)
{
    if (!config) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_initialized) {
        return ESP_OK;
    }
    s_config = *config;
    s_queue = xQueueCreate(12, sizeof(rtc_cmd_t));
    if (!s_queue) {
        return ESP_ERR_NO_MEM;
    }
    if (xTaskCreate(rtc_worker, "app_rtc", 12288, NULL, 4, NULL) != pdPASS) {
        vQueueDelete(s_queue);
        s_queue = NULL;
        return ESP_ERR_NO_MEM;
    }
    s_initialized = true;
    ESP_LOGI(TAG, "RTC voice module initialized for device %s", s_config.device_id);
    /* Wake a sleeping Render instance at boot, before the first patient. */
    const rtc_cmd_t wake = {.type = RTC_CMD_WARMUP};
    enqueue(&wake);
    return ESP_OK;
}

esp_err_t app_rtc_connect(void)
{
    const rtc_cmd_t cmd = {.type = RTC_CMD_CONNECT};
    return enqueue(&cmd);
}

esp_err_t app_rtc_notify_phase(const char *phase)
{
    if (!phase) {
        return ESP_ERR_INVALID_ARG;
    }
    rtc_cmd_t cmd = {.type = RTC_CMD_EVENT};
    strlcpy(cmd.event, phase, sizeof(cmd.event));
    return enqueue(&cmd);
}

esp_err_t app_rtc_notify_result(const char *predicted_class, float vote_share, const char *quality,
                                const char *session_id)
{
    rtc_cmd_t cmd = {.type = RTC_CMD_EVENT};
    if (!predicted_class) {
        strlcpy(cmd.event, "no_result", sizeof(cmd.event));
        return enqueue(&cmd);
    }
    cmd.has_result = true;
    strlcpy(cmd.event, "result", sizeof(cmd.event));
    strlcpy(cmd.predicted_class, predicted_class, sizeof(cmd.predicted_class));
    strlcpy(cmd.quality, (quality && quality[0]) ? quality : "simulated", sizeof(cmd.quality));
    for (char *c = cmd.quality; *c; ++c) {
        if (*c == '"' || *c == '\\' || (unsigned char)*c < 0x20) {
            *c = '_';
        }
    }
    cmd.vote_share = vote_share;
    /* Only [A-Za-z0-9_-] goes into the JSON body (the backend enforces the same). */
    if (session_id) {
        size_t n = 0;
        for (const char *c = session_id; *c && n < sizeof(cmd.session_id) - 1; ++c) {
            if ((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') ||
                (*c >= '0' && *c <= '9') || *c == '-' || *c == '_') {
                cmd.session_id[n++] = *c;
            }
        }
        cmd.session_id[n] = '\0';
    }
    return enqueue(&cmd);
}

esp_err_t app_rtc_disconnect(void)
{
    const rtc_cmd_t cmd = {.type = RTC_CMD_DISCONNECT};
    return enqueue(&cmd);
}

bool app_rtc_is_connected(void)
{
    return s_connected;
}
