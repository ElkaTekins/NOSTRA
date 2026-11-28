// SPDX-License-Identifier: Apache-2.0

#include "app_sensor.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static const char *TAG = "app_sensor";

/*
 * All HTTP traffic to the Arduino node runs on one worker task, so an
 * unreachable node can never freeze the UI countdown.
 *
 * Cycle generations: every app_sensor_start_cycle_async() bumps s_generation.
 * Commands and results carry the generation they belong to; anything from an
 * older generation (e.g. Stop then Start again) is discarded.
 */
#define START_ATTEMPTS        2
#define START_RETRY_DELAY_MS  300
#define FETCH_ATTEMPTS        10   /* × FETCH_RETRY_DELAY_MS ≈ 4 s for the node to finish */
#define FETCH_RETRY_DELAY_MS  400
#define STATUS_BUF_SIZE       4096

typedef enum { SENSOR_CMD_START, SENSOR_CMD_FETCH } sensor_cmd_type_t;

typedef struct {
    sensor_cmd_type_t type;
    uint32_t generation;
} sensor_cmd_t;

static app_sensor_config_t s_config;
static bool s_initialized = false;
static QueueHandle_t s_queue = NULL;
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;

/* Guarded by s_lock. */
static uint32_t s_generation = 0;
static uint32_t s_started_generation = 0;  /* generation whose /start succeeded */
static uint32_t s_fetch_generation = 0;    /* generation of the requested fetch */
static app_sensor_fetch_t s_fetch_state = APP_SENSOR_FETCH_NO_RESULT;
static nostra_result_t s_fetch_result;

static char s_status_buf[STATUS_BUF_SIZE]; /* worker-task only */

static uint32_t current_generation(void)
{
    taskENTER_CRITICAL(&s_lock);
    uint32_t gen = s_generation;
    taskEXIT_CRITICAL(&s_lock);
    return gen;
}

static esp_err_t do_start(void)
{
    char url[256];
    snprintf(url, sizeof(url), "%s/start", s_config.base_url);

    esp_err_t last_err = ESP_FAIL;
    for (int attempt = 0; attempt < START_ATTEMPTS; attempt++) {
        if (attempt > 0) {
            vTaskDelay(pdMS_TO_TICKS(START_RETRY_DELAY_MS));
        }
        esp_http_client_config_t http_cfg = {
            .url = url,
            .method = HTTP_METHOD_POST,
            .timeout_ms = (int)s_config.timeout_ms,
        };
        esp_http_client_handle_t client = esp_http_client_init(&http_cfg);
        if (!client) {
            last_err = ESP_ERR_NO_MEM;
            continue;
        }
        if (s_config.secret[0] != '\0') {
            esp_http_client_set_header(client, "X-Secret", s_config.secret);
        }
        esp_http_client_set_post_field(client, "", 0);

        esp_err_t err = esp_http_client_perform(client);
        int status = esp_http_client_get_status_code(client);
        esp_http_client_cleanup(client);

        if (err == ESP_OK && (status == 200 || status == 201)) {
            ESP_LOGI(TAG, "Sensor cycle started on %s", url);
            return ESP_OK;
        }
        if (err == ESP_OK && (status == 401 || status == 409)) {
            /* Wrong secret or node busy with a cycle it will not restart: not retriable. */
            ESP_LOGW(TAG, "Sensor rejected /start: HTTP %d", status);
            return status == 401 ? ESP_ERR_INVALID_ARG : ESP_ERR_INVALID_STATE;
        }
        last_err = (err != ESP_OK) ? err : ESP_FAIL;
        ESP_LOGW(TAG, "Start attempt %d failed: err=%s status=%d", attempt + 1, esp_err_to_name(err), status);
    }
    return last_err;
}

static void parse_phase(cJSON *root, nostra_phase_t *out_phase)
{
    cJSON *phase_item = cJSON_GetObjectItem(root, "phase");
    if (!out_phase || !cJSON_IsString(phase_item)) {
        return;
    }
    const char *p = phase_item->valuestring;
    if (strcmp(p, "BASELINE") == 0) {
        *out_phase = NOSTRA_PHASE_BASELINE;
    } else if (strcmp(p, "BREATH") == 0) {
        *out_phase = NOSTRA_PHASE_BREATH;
    } else if (strcmp(p, "RECOVERY") == 0) {
        *out_phase = NOSTRA_PHASE_RECOVERY;
    } else {
        *out_phase = NOSTRA_PHASE_IDLE;
    }
}

static void parse_result(cJSON *root, cJSON *last_session, nostra_result_t *out)
{
    memset(out, 0, sizeof(*out));
    out->valid = true;
    out->is_synthetic = true;

    cJSON *pred_class = cJSON_GetObjectItem(last_session, "predicted_class");
    out->model_class = NOSTRA_CLASS_UNKNOWN;
    if (cJSON_IsString(pred_class)) {
        /* Check "Prediabetes" before "Diabetes": the latter is a substring of the former. */
        if (strstr(pred_class->valuestring, "Normal")) {
            out->model_class = NOSTRA_CLASS_NORMAL;
        } else if (strstr(pred_class->valuestring, "Prediabetes")) {
            out->model_class = NOSTRA_CLASS_PREDIABETES;
        } else if (strstr(pred_class->valuestring, "Diabetes")) {
            out->model_class = NOSTRA_CLASS_DIABETES;
        }
    }

    cJSON *item = cJSON_GetObjectItem(last_session, "vote_share");
    if (cJSON_IsNumber(item)) {
        out->vote_share = (float)item->valuedouble;
    }
    item = cJSON_GetObjectItem(last_session, "quality");
    strlcpy(out->quality, cJSON_IsString(item) ? item->valuestring : "simulated", sizeof(out->quality));
    item = cJSON_GetObjectItem(last_session, "session_id");
    if (cJSON_IsString(item)) {
        strlcpy(out->session_id, item->valuestring, sizeof(out->session_id));
    }
    item = cJSON_GetObjectItem(root, "temp_c");
    if (cJSON_IsNumber(item)) {
        out->temp_c = (float)item->valuedouble;
    }
    item = cJSON_GetObjectItem(root, "rh");
    if (cJSON_IsNumber(item)) {
        out->rh = (float)item->valuedouble;
    }
    item = cJSON_GetObjectItem(root, "samples");
    if (cJSON_IsNumber(item)) {
        out->samples = (uint16_t)item->valueint;
    }
}

/* Worker-task only (uses the shared static buffer). */
static esp_err_t status_request(nostra_phase_t *out_phase, nostra_result_t *out_result, bool *out_has_result)
{
    if (out_has_result) {
        *out_has_result = false;
    }

    char url[256];
    snprintf(url, sizeof(url), "%s/status", s_config.base_url);
    esp_http_client_config_t http_cfg = {
        .url = url,
        .method = HTTP_METHOD_GET,
        .timeout_ms = (int)s_config.timeout_ms,
    };
    esp_http_client_handle_t client = esp_http_client_init(&http_cfg);
    if (!client) {
        return ESP_ERR_NO_MEM;
    }
    esp_err_t err = esp_http_client_open(client, 0);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "GET /status open failed: %s", esp_err_to_name(err));
        esp_http_client_cleanup(client);
        return err;
    }
    esp_http_client_fetch_headers(client);
    int status = esp_http_client_get_status_code(client);

    /* Read until the body ends; a single read may return a partial body. */
    int total = 0;
    while (total < STATUS_BUF_SIZE - 1) {
        int n = esp_http_client_read(client, s_status_buf + total, STATUS_BUF_SIZE - 1 - total);
        if (n <= 0) {
            break;
        }
        total += n;
    }
    esp_http_client_cleanup(client);
    s_status_buf[total] = '\0';

    if (status != 200 || total <= 0) {
        ESP_LOGW(TAG, "GET /status: HTTP %d, %d bytes", status, total);
        return ESP_FAIL;
    }
    if (total >= STATUS_BUF_SIZE - 1) {
        ESP_LOGW(TAG, "GET /status body truncated at %d bytes", total);
        return ESP_ERR_INVALID_SIZE;
    }

    cJSON *root = cJSON_Parse(s_status_buf);
    if (!root) {
        ESP_LOGW(TAG, "GET /status: JSON parse failed");
        return ESP_FAIL;
    }
    parse_phase(root, out_phase);
    cJSON *last_session = cJSON_GetObjectItem(root, "last_session");
    if (cJSON_IsObject(last_session) && out_result) {
        parse_result(root, last_session, out_result);
        if (out_has_result) {
            *out_has_result = true;
        }
    }
    cJSON_Delete(root);
    return ESP_OK;
}

static void finish_fetch(uint32_t generation, app_sensor_fetch_t state, const nostra_result_t *result)
{
    taskENTER_CRITICAL(&s_lock);
    if (generation == s_generation && generation == s_fetch_generation) {
        if (result) {
            s_fetch_result = *result;
        }
        s_fetch_state = state;
    }
    taskEXIT_CRITICAL(&s_lock);
}

static void do_fetch(uint32_t generation)
{
    taskENTER_CRITICAL(&s_lock);
    const bool started = s_started_generation == generation;
    taskEXIT_CRITICAL(&s_lock);
    if (!started) {
        /* /start failed for this cycle, so last_session can only be an older cycle. */
        ESP_LOGW(TAG, "No result: sensor cycle %lu was never started", (unsigned long)generation);
        finish_fetch(generation, APP_SENSOR_FETCH_NO_RESULT, NULL);
        return;
    }

    nostra_result_t result;
    int http_failures = 0;
    for (int attempt = 0; attempt < FETCH_ATTEMPTS; attempt++) {
        if (current_generation() != generation) {
            return; /* superseded by a newer cycle */
        }
        if (attempt > 0) {
            vTaskDelay(pdMS_TO_TICKS(FETCH_RETRY_DELAY_MS));
        }
        nostra_phase_t phase = NOSTRA_PHASE_IDLE;
        bool has_result = false;
        esp_err_t err = status_request(&phase, &result, &has_result);
        if (err != ESP_OK) {
            if (++http_failures >= 2) {
                break; /* node unreachable: don't keep the patient waiting */
            }
            continue;
        }
        /*
         * The node returns to IDLE only after finishSession() stored the new
         * result, so IDLE + last_session after a successful /start is fresh.
         */
        if (phase == NOSTRA_PHASE_IDLE && has_result) {
            ESP_LOGI(TAG, "Fresh result for cycle %lu: class=%d votes=%.3f id=%s",
                     (unsigned long)generation, result.model_class, (double)result.vote_share,
                     result.session_id);
            finish_fetch(generation, APP_SENSOR_FETCH_OK, &result);
            return;
        }
    }
    ESP_LOGW(TAG, "No fresh result for cycle %lu", (unsigned long)generation);
    finish_fetch(generation, APP_SENSOR_FETCH_NO_RESULT, NULL);
}

static void sensor_worker(void *arg)
{
    (void)arg;
    sensor_cmd_t cmd;
    for (;;) {
        if (xQueueReceive(s_queue, &cmd, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        if (cmd.generation != current_generation()) {
            continue; /* stale command from a cancelled cycle */
        }
        if (cmd.type == SENSOR_CMD_START) {
            if (do_start() == ESP_OK) {
                taskENTER_CRITICAL(&s_lock);
                s_started_generation = cmd.generation;
                taskEXIT_CRITICAL(&s_lock);
            }
        } else {
            do_fetch(cmd.generation);
        }
    }
}

esp_err_t app_sensor_init(const app_sensor_config_t *config)
{
    if (!config) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_initialized) {
        return ESP_OK;
    }
    s_config = *config;
    if (s_config.timeout_ms == 0) {
        s_config.timeout_ms = 2000;
    }
    s_queue = xQueueCreate(4, sizeof(sensor_cmd_t));
    if (!s_queue) {
        return ESP_ERR_NO_MEM;
    }
    if (xTaskCreate(sensor_worker, "app_sensor", 6144, NULL, 4, NULL) != pdPASS) {
        vQueueDelete(s_queue);
        s_queue = NULL;
        return ESP_ERR_NO_MEM;
    }
    s_initialized = true;
    ESP_LOGI(TAG, "Sensor client initialized for %s", s_config.base_url);
    return ESP_OK;
}

static esp_err_t enqueue(sensor_cmd_type_t type, uint32_t generation)
{
    const sensor_cmd_t cmd = {.type = type, .generation = generation};
    if (xQueueSend(s_queue, &cmd, 0) != pdTRUE) {
        ESP_LOGW(TAG, "Sensor command queue full");
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

esp_err_t app_sensor_start_cycle_async(void)
{
    if (!s_initialized || s_config.base_url[0] == '\0') {
        return ESP_ERR_INVALID_STATE;
    }
    taskENTER_CRITICAL(&s_lock);
    const uint32_t gen = ++s_generation;
    s_fetch_generation = 0;
    s_fetch_state = APP_SENSOR_FETCH_NO_RESULT;
    taskEXIT_CRITICAL(&s_lock);
    return enqueue(SENSOR_CMD_START, gen);
}

esp_err_t app_sensor_request_result_async(void)
{
    if (!s_initialized || s_config.base_url[0] == '\0') {
        return ESP_ERR_INVALID_STATE;
    }
    taskENTER_CRITICAL(&s_lock);
    const uint32_t gen = s_generation;
    s_fetch_generation = gen;
    s_fetch_state = APP_SENSOR_FETCH_PENDING;
    taskEXIT_CRITICAL(&s_lock);
    esp_err_t err = enqueue(SENSOR_CMD_FETCH, gen);
    if (err != ESP_OK) {
        finish_fetch(gen, APP_SENSOR_FETCH_NO_RESULT, NULL);
    }
    return err;
}

app_sensor_fetch_t app_sensor_take_result(nostra_result_t *out_result)
{
    taskENTER_CRITICAL(&s_lock);
    const app_sensor_fetch_t state = s_fetch_state;
    if (state == APP_SENSOR_FETCH_OK && out_result) {
        *out_result = s_fetch_result;
    }
    taskEXIT_CRITICAL(&s_lock);
    return state;
}

esp_err_t app_sensor_poll_status(nostra_phase_t *out_phase, nostra_result_t *out_result, bool *out_has_result)
{
    if (!s_initialized || s_config.base_url[0] == '\0') {
        return ESP_ERR_INVALID_STATE;
    }
    return status_request(out_phase, out_result, out_has_result);
}
