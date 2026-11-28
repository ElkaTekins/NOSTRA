// SPDX-License-Identifier: Apache-2.0

#include "app_rtc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_http_client.h"
#include "esp_log.h"

static const char *TAG = "app_rtc";
static app_rtc_config_t s_config;
static bool s_initialized = false;
static bool s_connected = false;
static char s_current_agent_id[128] = {0};
static char s_current_channel[64] = {0};

/* ── Helper: HTTP POST with JSON body, returns heap-allocated response ── */
static esp_err_t http_post_json(const char *url, const char *body,
                                const char *device_key,
                                char *resp_buf, size_t resp_size,
                                int *out_status)
{
    esp_http_client_config_t http_cfg = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = 6000,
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
    esp_http_client_set_post_field(client, body, strlen(body));

    esp_err_t err = esp_http_client_open(client, strlen(body));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "HTTP open failed for %s: %s", url, esp_err_to_name(err));
        esp_http_client_cleanup(client);
        return err;
    }

    esp_http_client_write(client, body, strlen(body));
    esp_http_client_fetch_headers(client);
    int status = esp_http_client_get_status_code(client);
    int read_len = esp_http_client_read(client, resp_buf, (int)resp_size - 1);
    esp_http_client_cleanup(client);

    if (read_len > 0) {
        resp_buf[read_len] = '\0';
    } else {
        resp_buf[0] = '\0';
    }

    if (out_status) {
        *out_status = status;
    }

    return ESP_OK;
}

esp_err_t app_rtc_init(const app_rtc_config_t *config)
{
    if (!config) {
        return ESP_ERR_INVALID_ARG;
    }
    s_config = *config;
    s_initialized = true;
    s_connected = false;
    s_current_agent_id[0] = '\0';
    s_current_channel[0] = '\0';
    ESP_LOGI(TAG, "RTC audio module initialized for device %s", s_config.device_id);
    return ESP_OK;
}

esp_err_t app_rtc_connect(void)
{
    if (!s_initialized || s_config.backend_url[0] == '\0') {
        ESP_LOGE(TAG, "RTC not initialized or backend_url empty");
        return ESP_ERR_INVALID_STATE;
    }

    /* Prevent double-connect without explicit disconnect first. */
    if (s_connected) {
        ESP_LOGW(TAG, "Already connected (agentId=%s); disconnect first", s_current_agent_id);
        return ESP_ERR_INVALID_STATE;
    }

    ESP_LOGI(TAG, "Preparing Agora agent session with backend %s...", s_config.backend_url);

    /* ── Step 1: session-prepare ── */
    char url[256];
    snprintf(url, sizeof(url), "%s/api/device/session-prepare", s_config.backend_url);

    char req_body[128];
    snprintf(req_body, sizeof(req_body), "{\"deviceId\":\"%s\"}", s_config.device_id);

    char resp_buf[2048] = {0};
    int status = 0;
    esp_err_t err = http_post_json(url, req_body, s_config.device_key, resp_buf, sizeof(resp_buf), &status);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "session-prepare HTTP request failed: %s", esp_err_to_name(err));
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
    if (!channel_item || !cJSON_IsString(channel_item) ||
        !uid_item || !cJSON_IsNumber(uid_item)) {
        ESP_LOGE(TAG, "session-prepare response missing channel or uid");
        cJSON_Delete(root);
        return ESP_FAIL;
    }

    /* Safe copy with explicit null-termination. */
    memset(s_current_channel, 0, sizeof(s_current_channel));
    strncpy(s_current_channel, channel_item->valuestring, sizeof(s_current_channel) - 1);

    unsigned int device_uid = (unsigned)uid_item->valueint;
    cJSON_Delete(root);

    ESP_LOGI(TAG, "Session prepared: channel=%s uid=%u", s_current_channel, device_uid);

    /* ── Step 2: session-start ── */
    snprintf(url, sizeof(url), "%s/api/device/session-start", s_config.backend_url);
    char start_body[256];
    snprintf(start_body, sizeof(start_body), "{\"deviceId\":\"%s\",\"channel\":\"%s\"}",
             s_config.device_id, s_current_channel);

    memset(resp_buf, 0, sizeof(resp_buf));
    status = 0;
    err = http_post_json(url, start_body, s_config.device_key, resp_buf, sizeof(resp_buf), &status);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "session-start HTTP request failed: %s", esp_err_to_name(err));
        return err;
    }
    if (status != 200 && status != 201) {
        ESP_LOGE(TAG, "session-start returned HTTP %d: %.256s", status, resp_buf);
        return ESP_FAIL;
    }

    cJSON *agent_root = cJSON_Parse(resp_buf);
    if (!agent_root) {
        ESP_LOGE(TAG, "Failed to parse session-start JSON response");
        return ESP_FAIL;
    }

    cJSON *agent_id = cJSON_GetObjectItem(agent_root, "agentId");
    if (agent_id && cJSON_IsString(agent_id)) {
        memset(s_current_agent_id, 0, sizeof(s_current_agent_id));
        strncpy(s_current_agent_id, agent_id->valuestring, sizeof(s_current_agent_id) - 1);
    } else {
        ESP_LOGW(TAG, "session-start response missing agentId");
        cJSON_Delete(agent_root);
        return ESP_FAIL;
    }
    cJSON_Delete(agent_root);

    s_connected = true;
    ESP_LOGI(TAG, "Agora agent started successfully, agentId=%s", s_current_agent_id);
    return ESP_OK;
}

esp_err_t app_rtc_disconnect(void)
{
    if (!s_connected) {
        return ESP_OK;
    }

    if (s_current_agent_id[0] != '\0') {
        char url[256];
        snprintf(url, sizeof(url), "%s/api/device/session-stop", s_config.backend_url);
        char req_body[256];
        snprintf(req_body, sizeof(req_body), "{\"deviceId\":\"%s\",\"agentId\":\"%s\"}",
                 s_config.device_id, s_current_agent_id);

        char resp_buf[512] = {0};
        int status = 0;
        esp_err_t err = http_post_json(url, req_body, s_config.device_key, resp_buf, sizeof(resp_buf), &status);
        if (err != ESP_OK || (status != 200 && status != 0)) {
            ESP_LOGW(TAG, "session-stop returned HTTP %d (err=%s)", status, esp_err_to_name(err));
        } else {
            ESP_LOGI(TAG, "Agent session stopped: %s", s_current_agent_id);
        }
        s_current_agent_id[0] = '\0';
    }

    s_current_channel[0] = '\0';
    s_connected = false;
    ESP_LOGI(TAG, "RTC audio session disconnected");
    return ESP_OK;
}

bool app_rtc_is_connected(void)
{
    return s_connected;
}
