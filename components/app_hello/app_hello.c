// SPDX-License-Identifier: Apache-2.0

#include "app_hello.h"
#include "app_sensor.h"
#include "app_rtc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bundle_gsp.h"
#include "esp_log.h"

static const char *TAG = "app_hello";

struct app_nostra {
    esp_gsp_handle_t ui;
    nostra_phase_t phase;
    void *timer;
    uint32_t phase_time_left;
    nostra_result_t result;
    bool wifi_ok;
    bool sensor_ok;
    esp_gsp_err_t last_error;
};

static void remember_error(struct app_nostra *state, esp_gsp_err_t err)
{
    if (err != ESP_GSP_OK) {
        state->last_error = err;
    }
}

static void show_page(struct app_nostra *state, int page_idx)
{
    // 0: home, 1: measure, 2: result
    remember_error(state, gsp_nostra_home_page_set_visible(state->ui, page_idx == 0));
    remember_error(state, gsp_nostra_measure_page_set_visible(state->ui, page_idx == 1));
    remember_error(state, gsp_nostra_result_page_set_visible(state->ui, page_idx == 2));
}

static void start_measure_phase(struct app_nostra *state, nostra_phase_t phase)
{
    state->phase = phase;
    switch (phase) {
    case NOSTRA_PHASE_BASELINE:
        state->phase_time_left = 10;
        remember_error(state, gsp_nostra_phase_label_set_text(state->ui, "BASELINE"));
        remember_error(state, gsp_nostra_phase_prompt_set_text(state->ui, "Measuring baseline air..."));
        remember_error(state, gsp_nostra_phase_subprompt_set_text(state->ui, "Please remain still. Do not breathe into sensor."));
        break;
    case NOSTRA_PHASE_BREATH:
        state->phase_time_left = 8;
        remember_error(state, gsp_nostra_phase_label_set_text(state->ui, "BREATHE"));
        remember_error(state, gsp_nostra_phase_prompt_set_text(state->ui, "Breathe out gently..."));
        remember_error(state, gsp_nostra_phase_subprompt_set_text(state->ui, "Direct breath steadily toward sensor intake."));
        break;
    case NOSTRA_PHASE_RECOVERY:
        state->phase_time_left = 13;
        remember_error(state, gsp_nostra_phase_label_set_text(state->ui, "RECOVERY"));
        remember_error(state, gsp_nostra_phase_prompt_set_text(state->ui, "Recovering chamber..."));
        remember_error(state, gsp_nostra_phase_subprompt_set_text(state->ui, "Analyzing sample metrics & chamber reset."));
        break;
    default:
        break;
    }

    char count_str[8];
    snprintf(count_str, sizeof(count_str), "%u", (unsigned)state->phase_time_left);
    remember_error(state, gsp_nostra_count_label_set_text(state->ui, count_str));
}

static void display_result(struct app_nostra *state)
{
    state->phase = NOSTRA_PHASE_COMPLETE;
    show_page(state, 2);

    const char *class_str = "NO RESULT";
    switch (state->result.model_class) {
    case NOSTRA_CLASS_NORMAL:
        class_str = "NORMAL";
        break;
    case NOSTRA_CLASS_PREDIABETES:
        class_str = "PREDIABETES";
        break;
    case NOSTRA_CLASS_DIABETES:
        class_str = "DIABETES";
        break;
    default:
        break;
    }
    remember_error(state, gsp_nostra_model_class_title_set_text(state->ui, class_str));

    char score_buf[64];
    snprintf(score_buf, sizeof(score_buf), "RF votes: %.3f | Quality: %s",
             state->result.vote_share,
             state->result.quality[0] ? state->result.quality : "SIMULATED");
    remember_error(state, gsp_nostra_score_text_set_text(state->ui, score_buf));

    char rh_buf[16];
    snprintf(rh_buf, sizeof(rh_buf), "%.1f%%", state->result.rh);
    remember_error(state, gsp_nostra_rh_stat_set_text(state->ui, rh_buf));

    char temp_buf[16];
    snprintf(temp_buf, sizeof(temp_buf), "%.1fC", state->result.temp_c);
    remember_error(state, gsp_nostra_temp_stat_set_text(state->ui, temp_buf));

    char sample_buf[16];
    snprintf(sample_buf, sizeof(sample_buf), "%u", (unsigned)state->result.samples);
    remember_error(state, gsp_nostra_sample_stat_set_text(state->ui, sample_buf));
}

static void timer_tick(esp_gsp_handle_t ui, void *ctx)
{
    struct app_nostra *state = ctx;
    if (!state) {
        return;
    }
    if (state->phase == NOSTRA_PHASE_IDLE || state->phase == NOSTRA_PHASE_COMPLETE) {
        return;
    }

    if (state->phase_time_left > 1) {
        state->phase_time_left--;
        char count_str[8];
        snprintf(count_str, sizeof(count_str), "%u", (unsigned)state->phase_time_left);
        remember_error(state, gsp_nostra_count_label_set_text(ui, count_str));
        return;
    }

    // Step transition
    if (state->phase == NOSTRA_PHASE_BASELINE) {
        start_measure_phase(state, NOSTRA_PHASE_BREATH);
    } else if (state->phase == NOSTRA_PHASE_BREATH) {
        start_measure_phase(state, NOSTRA_PHASE_RECOVERY);
    } else if (state->phase == NOSTRA_PHASE_RECOVERY) {
        if (state->timer) {
            esp_gsp_timer_delete(ui, state->timer);
            state->timer = NULL;
        }

        // Fetch final sensor result from Arduino UNO R4 if available (with 1 retry if node is concluding inference)
        nostra_result_t polled_result;
        bool has_result = false;
        esp_err_t poll_err = app_sensor_poll_status(NULL, &polled_result, &has_result);
        if ((poll_err != ESP_OK || !has_result)) {
            // Give Arduino 300ms if inference just completed at the edge of the 12th second
            vTaskDelay(pdMS_TO_TICKS(300));
            poll_err = app_sensor_poll_status(NULL, &polled_result, &has_result);
        }

        if (poll_err == ESP_OK && has_result) {
            state->result = polled_result;
            state->sensor_ok = true;
        } else {
            ESP_LOGW(TAG, "Sensor poll failed or no result (err=%s has=%d)",
                     esp_err_to_name(poll_err), has_result);
            state->sensor_ok = false;
            /* Keep default/previous result — still show something on screen. */
        }

        display_result(state);
    }
}

static void on_gsp_event(esp_gsp_handle_t ui, const esp_gsp_event_t *event, void *ctx)
{
    struct app_nostra *state = ctx;
    if (!state) {
        return;
    }

    if (gsp_nostra_event_is_start_screening(event) || gsp_nostra_event_is_repeat_screening(event)) {
        show_page(state, 1);
        start_measure_phase(state, NOSTRA_PHASE_BASELINE);

        // Trigger physical/virtual sensor cycle on Arduino UNO R4
        esp_err_t sensor_err = app_sensor_start_cycle();
        if (sensor_err != ESP_OK) {
            ESP_LOGW(TAG, "Sensor start_cycle failed: %s (continuing with UI countdown)",
                     esp_err_to_name(sensor_err));
            state->sensor_ok = false;
        } else {
            state->sensor_ok = true;
        }

        // Start voice guidance RTC audio session
        esp_err_t rtc_err = app_rtc_connect();
        if (rtc_err != ESP_OK) {
            ESP_LOGW(TAG, "RTC connect failed: %s (voice guidance unavailable)",
                     esp_err_to_name(rtc_err));
            /* Non-fatal: screening continues without voice guidance. */
        }

        if (state->timer) {
            esp_gsp_timer_delete(ui, state->timer);
            state->timer = NULL;
        }
        state->timer = esp_gsp_timer_create(ui, 1000, timer_tick, state);
        if (!state->timer) {
            ESP_LOGE(TAG, "Failed to create phase countdown timer");
            remember_error(state, ESP_GSP_ERR_NO_MEM);
        }
        return;
    }

    if (gsp_nostra_event_is_stop_session(event)) {
        if (state->timer) {
            esp_gsp_timer_delete(ui, state->timer);
            state->timer = NULL;
        }
        app_rtc_disconnect();
        state->phase = NOSTRA_PHASE_IDLE;
        show_page(state, 0);
        return;
    }
}

esp_gsp_err_t app_nostra_create(esp_gsp_handle_t ui, app_nostra_handle_t *out_handle)
{
    if (!out_handle || !ui) {
        return ESP_GSP_ERR_INVALID_ARG;
    }
    *out_handle = NULL;

    struct app_nostra *state = calloc(1, sizeof(*state));
    if (!state) {
        return ESP_GSP_ERR_NO_MEM;
    }
    state->ui = ui;
    state->phase = NOSTRA_PHASE_IDLE;

    // Default prototype sample result
    state->result = (nostra_result_t){
        .model_class = NOSTRA_CLASS_UNKNOWN,
        .vote_share = 0.0f,
        .quality = "SIMULATED",
        .temp_c = 28.5f,
        .rh = 68.4f,
        .samples = 60,
        .is_synthetic = true,
        .valid = true,
    };

    show_page(state, 0);

    esp_gsp_err_t err = state->last_error;
    if (err == ESP_GSP_OK) {
        err = esp_gsp_on_event(ui, on_gsp_event, state);
    }

    if (err != ESP_GSP_OK) {
        free(state);
        return err;
    }

    *out_handle = state;
    return ESP_GSP_OK;
}

esp_gsp_err_t app_nostra_read(app_nostra_handle_t handle, app_nostra_snapshot_t *out)
{
    if (!handle || !out) {
        return ESP_GSP_ERR_INVALID_ARG;
    }
    *out = (app_nostra_snapshot_t){
        .phase = handle->phase,
        .phase_elapsed_ms = 0,
        .phase_duration_ms = handle->phase_time_left * 1000,
        .result = handle->result,
        .wifi_connected = handle->wifi_ok,
        .sensor_connected = handle->sensor_ok,
        .last_error = handle->last_error,
    };
    return ESP_GSP_OK;
}

esp_gsp_err_t app_nostra_set_result(app_nostra_handle_t handle, const nostra_result_t *result)
{
    if (!handle || !result) {
        return ESP_GSP_ERR_INVALID_ARG;
    }
    handle->result = *result;
    if (handle->phase == NOSTRA_PHASE_COMPLETE) {
        display_result(handle);
    }
    return ESP_GSP_OK;
}

esp_gsp_err_t app_nostra_set_status(app_nostra_handle_t handle, bool wifi_ok, bool sensor_ok)
{
    if (!handle) {
        return ESP_GSP_ERR_INVALID_ARG;
    }
    handle->wifi_ok = wifi_ok;
    handle->sensor_ok = sensor_ok;
    return ESP_GSP_OK;
}

esp_gsp_err_t app_nostra_destroy(app_nostra_handle_t *handle)
{
    if (!handle) {
        return ESP_GSP_ERR_INVALID_ARG;
    }
    struct app_nostra *state = *handle;
    if (!state) {
        return ESP_GSP_OK;
    }
    esp_gsp_on_event(state->ui, NULL, NULL);
    if (state->timer) {
        esp_gsp_timer_delete(state->ui, state->timer);
    }
    free(state);
    *handle = NULL;
    return ESP_GSP_OK;
}
