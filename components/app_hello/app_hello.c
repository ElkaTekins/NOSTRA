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

/*
 * Screening state machine. Everything here runs on the GSP render task, so
 * nothing in this file may block: Arduino and backend traffic is queued to the
 * app_sensor / app_rtc worker tasks and their results are picked up by the tick.
 */
#define TICK_MS              250
#define TICKS_PER_SECOND     (1000 / TICK_MS)
#define BASELINE_SECONDS     10   /* must match BASELINE_MS on the Arduino */
#define BREATH_SECONDS       8    /* must match BREATH_MS */
#define RECOVERY_SECONDS     13   /* Arduino RECOVERY_MS is 12 s; +1 s margin */
#define RESULT_WAIT_TICKS    (8 * TICKS_PER_SECOND) /* give up on the node after 8 s */
#define VOICE_WAIT_TICKS     (25 * TICKS_PER_SECOND) /* wait for the agent before the cycle */

struct app_nostra {
    esp_gsp_handle_t ui;
    nostra_phase_t phase;
    void *timer;
    uint32_t ticks_left;       /* remaining ticks in the current phase */
    bool awaiting_result;      /* recovery finished, waiting for app_sensor */
    bool awaiting_voice;       /* Start pressed, waiting for the Agora voice session */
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

static const char *class_wire_name(nostra_class_t model_class)
{
    switch (model_class) {
    case NOSTRA_CLASS_NORMAL:
        return "Normal_Simulated";
    case NOSTRA_CLASS_PREDIABETES:
        return "Prediabetes_Simulated";
    case NOSTRA_CLASS_DIABETES:
        return "Diabetes_Simulated";
    default:
        return NULL;
    }
}

static void stop_timer(struct app_nostra *state)
{
    if (state->timer) {
        esp_gsp_timer_delete(state->ui, state->timer);
        state->timer = NULL;
    }
}

static void show_countdown(struct app_nostra *state)
{
    char count_str[12]; /* fits any unsigned */
    const unsigned seconds = (state->ticks_left + TICKS_PER_SECOND - 1) / TICKS_PER_SECOND;
    snprintf(count_str, sizeof(count_str), "%u", seconds);
    remember_error(state, gsp_nostra_count_label_set_text(state->ui, count_str));
}

static void start_measure_phase(struct app_nostra *state, nostra_phase_t phase)
{
    state->phase = phase;
    /* Keep the voice agent in step with the screen (queued, non-blocking). */
    switch (phase) {
    case NOSTRA_PHASE_BASELINE:
        app_rtc_notify_phase("baseline");
        state->ticks_left = BASELINE_SECONDS * TICKS_PER_SECOND;
        remember_error(state, gsp_nostra_phase_label_set_text(state->ui, "BASELINE"));
        remember_error(state, gsp_nostra_phase_prompt_set_text(state->ui, "Measuring baseline air..."));
        remember_error(state, gsp_nostra_phase_subprompt_set_text(state->ui, "Please remain still. Do not breathe into sensor."));
        break;
    case NOSTRA_PHASE_BREATH:
        app_rtc_notify_phase("breath");
        state->ticks_left = BREATH_SECONDS * TICKS_PER_SECOND;
        remember_error(state, gsp_nostra_phase_label_set_text(state->ui, "BREATHE"));
        remember_error(state, gsp_nostra_phase_prompt_set_text(state->ui, "Breathe out gently..."));
        remember_error(state, gsp_nostra_phase_subprompt_set_text(state->ui, "Direct breath steadily toward sensor intake."));
        break;
    case NOSTRA_PHASE_RECOVERY:
        app_rtc_notify_phase("recovery");
        state->ticks_left = RECOVERY_SECONDS * TICKS_PER_SECOND;
        remember_error(state, gsp_nostra_phase_label_set_text(state->ui, "RECOVERY"));
        remember_error(state, gsp_nostra_phase_prompt_set_text(state->ui, "Recovering chamber..."));
        remember_error(state, gsp_nostra_phase_subprompt_set_text(state->ui, "Analyzing sample metrics & chamber reset."));
        break;
    default:
        return;
    }
    show_countdown(state);
}

static void display_result(struct app_nostra *state)
{
    state->phase = NOSTRA_PHASE_COMPLETE;
    show_page(state, 2);

    const bool has = state->result.model_class != NOSTRA_CLASS_UNKNOWN;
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

    /* Never show placeholder numbers next to "NO RESULT". */
    char score_buf[64];
    if (has) {
        snprintf(score_buf, sizeof(score_buf), "RF votes: %.3f", state->result.vote_share);
    } else {
        snprintf(score_buf, sizeof(score_buf), "Sensor unavailable - tap Repeat");
    }
    remember_error(state, gsp_nostra_score_text_set_text(state->ui, score_buf));

    char buf[48];
    if (has) {
        snprintf(buf, sizeof(buf), "%.1f%%", state->result.rh);
    } else {
        strlcpy(buf, "--", sizeof(buf));
    }
    remember_error(state, gsp_nostra_rh_stat_set_text(state->ui, buf));
    if (has) {
        snprintf(buf, sizeof(buf), "%.1fC", state->result.temp_c);
    } else {
        strlcpy(buf, "--", sizeof(buf));
    }
    remember_error(state, gsp_nostra_temp_stat_set_text(state->ui, buf));
    if (has) {
        snprintf(buf, sizeof(buf), "%u", (unsigned)state->result.samples);
    } else {
        strlcpy(buf, "--", sizeof(buf));
    }
    remember_error(state, gsp_nostra_sample_stat_set_text(state->ui, buf));
}

static void begin_result_wait(struct app_nostra *state)
{
    state->awaiting_result = true;
    state->ticks_left = RESULT_WAIT_TICKS;
    remember_error(state, gsp_nostra_phase_label_set_text(state->ui, "ANALYZING"));
    remember_error(state, gsp_nostra_phase_prompt_set_text(state->ui, "Reading the result..."));
    remember_error(state, gsp_nostra_phase_subprompt_set_text(state->ui, "Edge AI model is classifying your breath pattern."));
    remember_error(state, gsp_nostra_count_label_set_text(state->ui, "..."));
    if (app_sensor_request_result_async() != ESP_OK) {
        ESP_LOGW(TAG, "Result fetch not queued");
    }
}

static void finish_with(struct app_nostra *state, const nostra_result_t *fresh)
{
    state->awaiting_result = false;
    stop_timer(state);
    if (fresh) {
        state->result = *fresh;
        state->sensor_ok = true;
        app_rtc_notify_result(class_wire_name(fresh->model_class), fresh->vote_share,
                              fresh->quality, fresh->session_id);
    } else {
        state->sensor_ok = false;
        state->result.model_class = NOSTRA_CLASS_UNKNOWN;
        state->result.vote_share = 0.0f;
        app_rtc_notify_result(NULL, 0.0f, NULL, NULL);
    }
    display_result(state);
}

static void timer_tick(esp_gsp_handle_t ui, void *ctx)
{
    (void)ui;
    struct app_nostra *state = ctx;
    if (!state || state->phase < NOSTRA_PHASE_BASELINE || state->phase > NOSTRA_PHASE_RECOVERY) {
        return; /* idle/complete, or a late callback from a deleted timer */
    }

    if (state->awaiting_voice) {
        /* Hold the cycle until the agent can speak, so it guides from baseline. */
        if (app_rtc_is_connected() || state->ticks_left <= 1) {
            if (!app_rtc_is_connected()) {
                ESP_LOGW(TAG, "Voice not ready; running the screening without guidance");
            }
            state->awaiting_voice = false;
            state->sensor_ok = app_sensor_start_cycle_async() == ESP_OK;
            if (!state->sensor_ok) {
                ESP_LOGW(TAG, "Sensor start not queued; this cycle will show NO RESULT");
            }
            start_measure_phase(state, NOSTRA_PHASE_BASELINE);
        } else {
            state->ticks_left--;
        }
        return;
    }

    if (state->awaiting_result) {
        nostra_result_t fresh;
        const app_sensor_fetch_t fetch = app_sensor_take_result(&fresh);
        if (fetch == APP_SENSOR_FETCH_OK) {
            finish_with(state, &fresh);
        } else if (fetch == APP_SENSOR_FETCH_NO_RESULT || state->ticks_left <= 1) {
            ESP_LOGW(TAG, "No fresh sensor result (%s)",
                     fetch == APP_SENSOR_FETCH_NO_RESULT ? "node reported none" : "timed out");
            finish_with(state, NULL);
        } else {
            state->ticks_left--;
        }
        return;
    }

    if (state->ticks_left > 1) {
        state->ticks_left--;
        if (state->ticks_left % TICKS_PER_SECOND == 0) {
            show_countdown(state);
        }
        return;
    }

    if (state->phase == NOSTRA_PHASE_BASELINE) {
        start_measure_phase(state, NOSTRA_PHASE_BREATH);
    } else if (state->phase == NOSTRA_PHASE_BREATH) {
        start_measure_phase(state, NOSTRA_PHASE_RECOVERY);
    } else {
        begin_result_wait(state);
    }
}

static void on_gsp_event(esp_gsp_handle_t ui, const esp_gsp_event_t *event, void *ctx)
{
    struct app_nostra *state = ctx;
    if (!state) {
        return;
    }

    if (gsp_nostra_event_is_start_screening(event) || gsp_nostra_event_is_repeat_screening(event)) {
        stop_timer(state);
        state->awaiting_result = false;
        state->awaiting_voice = false;

        /* Voice session first, so the baseline event is queued behind it.
         * A repeat screening reuses a session that is still open. */
        if (app_rtc_connect() != ESP_OK) {
            ESP_LOGW(TAG, "Voice session not queued (guidance unavailable)");
        }
        /* The Arduino cycle and countdown start once the voice session is up
         * (see timer_tick), so the agent's baseline guidance is not lost. */
        show_page(state, 1);
        state->phase = NOSTRA_PHASE_BASELINE;
        state->awaiting_voice = true;
        state->ticks_left = VOICE_WAIT_TICKS;
        remember_error(state, gsp_nostra_phase_label_set_text(state->ui, "CONNECTING"));
        remember_error(state, gsp_nostra_phase_prompt_set_text(state->ui, "Connecting to NOSTRA..."));
        remember_error(state, gsp_nostra_phase_subprompt_set_text(state->ui, "The voice assistant will guide you in a moment."));
        remember_error(state, gsp_nostra_count_label_set_text(state->ui, "..."));

        state->timer = esp_gsp_timer_create(ui, TICK_MS, timer_tick, state);
        if (!state->timer) {
            ESP_LOGE(TAG, "Failed to create phase countdown timer");
            remember_error(state, ESP_GSP_ERR_NO_MEM);
        }
        return;
    }

    if (gsp_nostra_event_is_stop_session(event)) {
        stop_timer(state);
        state->awaiting_result = false;
        state->awaiting_voice = false;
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
        .phase_duration_ms = handle->ticks_left * TICK_MS,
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
