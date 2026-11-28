// SPDX-License-Identifier: Apache-2.0

#include "app_sensor.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "app_sensor";
static app_sensor_config_t s_config;
static bool s_initialized = false;

#define SENSOR_MAX_RETRIES 2
#define SENSOR_RETRY_DELAY_MS 500

esp_err_t app_sensor_init(const app_sensor_config_t *config)
{
    if (!config) {
        return ESP_ERR_INVALID_ARG;
    }
    s_config = *config;
    if (s_config.timeout_ms == 0) {
        s_config.timeout_ms = 3000;
    }
    s_initialized = true;
    ESP_LOGI(TAG, "Sensor client initialized for %s", s_config.base_url);
    return ESP_OK;
}

esp_err_t app_sensor_start_cycle(void)
{
    if (!s_initialized || s_config.base_url[0] == '\0') {
        return ESP_ERR_INVALID_STATE;
    }

    char url[256];
    snprintf(url, sizeof(url), "%s/start", s_config.base_url);

    esp_err_t last_err = ESP_FAIL;
    for (int attempt = 0; attempt <= SENSOR_MAX_RETRIES; attempt++) {
        if (attempt > 0) {
            ESP_LOGW(TAG, "Retrying start_cycle (attempt %d/%d)...", attempt + 1, SENSOR_MAX_RETRIES + 1);
            vTaskDelay(pdMS_TO_TICKS(SENSOR_RETRY_DELAY_MS));
        }

        esp_http_client_config_t http_cfg = {
            .url = url,
            .method = HTTP_METHOD_POST,
            .timeout_ms = s_config.timeout_ms,
        };

        esp_http_client_handle_t client = esp_http_client_init(&http_cfg);
        if (!client) {
            last_err = ESP_ERR_NO_MEM;
            continue;
        }

        if (s_config.secret[0] != '\0') {
            esp_http_client_set_header(client, "X-Secret", s_config.secret);
        }
        esp_http_client_set_header(client, "Content-Length", "0");

        esp_err_t err = esp_http_client_perform(client);
        int status = esp_http_client_get_status_code(client);
        esp_http_client_cleanup(client);

        if (err == ESP_OK && (status == 200 || status == 201)) {
            ESP_LOGI(TAG, "Successfully started sensor cycle on %s", url);
            return ESP_OK;
        }

        /* HTTP 409 = sensor busy (already running cycle); not retriable. */
        if (err == ESP_OK && status == 409) {
            ESP_LOGW(TAG, "Sensor busy (HTTP 409); cycle already in progress");
            return ESP_ERR_INVALID_STATE;
        }

        last_err = (err != ESP_OK) ? err : ESP_FAIL;
        ESP_LOGW(TAG, "Start cycle attempt %d failed: err=%s status=%d",
                 attempt + 1, esp_err_to_name(err), status);
    }

    ESP_LOGE(TAG, "Start cycle failed after %d attempts", SENSOR_MAX_RETRIES + 1);
    return last_err;
}

esp_err_t app_sensor_poll_status(nostra_phase_t *out_phase, nostra_result_t *out_result, bool *out_has_result)
{
    if (!s_initialized || s_config.base_url[0] == '\0') {
        return ESP_ERR_INVALID_STATE;
    }

    if (out_has_result) *out_has_result = false;

    char url[256];
    snprintf(url, sizeof(url), "%s/status", s_config.base_url);

    char response_buffer[2048] = {0};
    esp_http_client_config_t http_cfg = {
        .url = url,
        .method = HTTP_METHOD_GET,
        .timeout_ms = s_config.timeout_ms,
    };

    esp_http_client_handle_t client = esp_http_client_init(&http_cfg);
    if (!client) {
        return ESP_ERR_NO_MEM;
    }

    esp_err_t err = esp_http_client_open(client, 0);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "poll_status HTTP open failed: %s", esp_err_to_name(err));
        esp_http_client_cleanup(client);
        return err;
    }

    esp_http_client_fetch_headers(client);
    int status = esp_http_client_get_status_code(client);
    int read_bytes = esp_http_client_read(client, response_buffer, sizeof(response_buffer) - 1);
    esp_http_client_cleanup(client);

    if (status != 200 || read_bytes <= 0) {
        ESP_LOGW(TAG, "poll_status: HTTP %d, read_bytes=%d", status, read_bytes);
        return ESP_FAIL;
    }
    response_buffer[read_bytes] = '\0';

    cJSON *root = cJSON_Parse(response_buffer);
    if (!root) {
        ESP_LOGW(TAG, "poll_status: JSON parse failed");
        return ESP_FAIL;
    }

    cJSON *phase_item = cJSON_GetObjectItem(root, "phase");
    if (phase_item && cJSON_IsString(phase_item) && out_phase) {
        const char *phase_str = phase_item->valuestring;
        if (strcmp(phase_str, "BASELINE") == 0) {
            *out_phase = NOSTRA_PHASE_BASELINE;
        } else if (strcmp(phase_str, "BREATH") == 0) {
            *out_phase = NOSTRA_PHASE_BREATH;
        } else if (strcmp(phase_str, "RECOVERY") == 0) {
            *out_phase = NOSTRA_PHASE_RECOVERY;
        } else {
            *out_phase = NOSTRA_PHASE_IDLE;
        }
    }

    cJSON *last_session = cJSON_GetObjectItem(root, "last_session");
    if (last_session && !cJSON_IsNull(last_session) && out_result) {
        memset(out_result, 0, sizeof(*out_result));
        out_result->valid = true;
        out_result->is_synthetic = true;

        cJSON *pred_class = cJSON_GetObjectItem(last_session, "predicted_class");
        if (pred_class && cJSON_IsString(pred_class)) {
            /* Use strstr for flexible matching of "_Simulated" suffixed labels. */
            if (strstr(pred_class->valuestring, "Normal")) {
                out_result->model_class = NOSTRA_CLASS_NORMAL;
            } else if (strstr(pred_class->valuestring, "Prediabetes")) {
                out_result->model_class = NOSTRA_CLASS_PREDIABETES;
            } else if (strstr(pred_class->valuestring, "Diabetes")) {
                out_result->model_class = NOSTRA_CLASS_DIABETES;
            } else {
                out_result->model_class = NOSTRA_CLASS_UNKNOWN;
            }
        }

        cJSON *vote_share = cJSON_GetObjectItem(last_session, "vote_share");
        if (vote_share && cJSON_IsNumber(vote_share)) {
            out_result->vote_share = (float)vote_share->valuedouble;
        }

        cJSON *quality = cJSON_GetObjectItem(last_session, "quality");
        if (quality && cJSON_IsString(quality)) {
            strncpy(out_result->quality, quality->valuestring, sizeof(out_result->quality) - 1);
            out_result->quality[sizeof(out_result->quality) - 1] = '\0';
        } else {
            strcpy(out_result->quality, "SIMULATED");
        }

        cJSON *temp = cJSON_GetObjectItem(root, "temp_c");
        if (temp && cJSON_IsNumber(temp)) {
            out_result->temp_c = (float)temp->valuedouble;
        }

        cJSON *rh = cJSON_GetObjectItem(root, "rh");
        if (rh && cJSON_IsNumber(rh)) {
            out_result->rh = (float)rh->valuedouble;
        }

        cJSON *samples = cJSON_GetObjectItem(root, "samples");
        if (samples && cJSON_IsNumber(samples)) {
            out_result->samples = (uint16_t)samples->valueint;
        }

        if (out_has_result) *out_has_result = true;
    }

    cJSON_Delete(root);
    return ESP_OK;
}
