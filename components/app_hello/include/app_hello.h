// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_gsp.h"

#ifdef __cplusplus
extern "C" {
#endif

/** NOSTRA screening session phases. */
typedef enum {
    NOSTRA_PHASE_IDLE = 0,
    NOSTRA_PHASE_BASELINE,
    NOSTRA_PHASE_BREATH,
    NOSTRA_PHASE_RECOVERY,
    NOSTRA_PHASE_COMPLETE,
    NOSTRA_PHASE_ERROR,
} nostra_phase_t;

/** Synthetic model scenarios. These are not health or clinical risk labels. */
typedef enum {
    NOSTRA_CLASS_UNKNOWN = 0,
    NOSTRA_CLASS_NORMAL,
    NOSTRA_CLASS_PREDIABETES,
    NOSTRA_CLASS_DIABETES,
} nostra_class_t;

/** Session result received from the e-nose backend. */
typedef struct {
    nostra_class_t model_class;
    float vote_share;
    char quality[16];
    float temp_c;
    float rh;
    uint16_t samples;
    char session_id[40];   /* node-assigned cycle id, e.g. "nostra-virtual-01-123456" */
    bool is_synthetic;
    bool valid;
} nostra_result_t;

/** Opaque UI controller handle. */
typedef struct app_nostra *app_nostra_handle_t;

/** Read-only snapshot for diagnostics. */
typedef struct {
    nostra_phase_t phase;
    uint32_t phase_elapsed_ms;
    uint32_t phase_duration_ms;
    nostra_result_t result;
    bool wifi_connected;
    bool sensor_connected;
    esp_gsp_err_t last_error;
} app_nostra_snapshot_t;

/** Create NOSTRA controller. */
esp_gsp_err_t app_nostra_create(esp_gsp_handle_t ui, app_nostra_handle_t *out_handle);

/** Copy diagnostic snapshot. */
esp_gsp_err_t app_nostra_read(app_nostra_handle_t handle, app_nostra_snapshot_t *out);

/** Inject a screening result from network fetch. */
esp_gsp_err_t app_nostra_set_result(app_nostra_handle_t handle, const nostra_result_t *result);

/** Update connection status indicators. */
esp_gsp_err_t app_nostra_set_status(app_nostra_handle_t handle, bool wifi_ok, bool sensor_ok);

/** Destroy controller and release resources. */
esp_gsp_err_t app_nostra_destroy(app_nostra_handle_t *handle);

#ifdef __cplusplus
}
#endif
