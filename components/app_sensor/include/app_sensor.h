// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "app_hello.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    char base_url[128];     /* e.g. "http://192.168.1.100" */
    char secret[64];       /* X-Secret token for /start */
    uint32_t timeout_ms;
} app_sensor_config_t;

/** Outcome of an asynchronous result fetch. */
typedef enum {
    APP_SENSOR_FETCH_PENDING = 0, /* still working */
    APP_SENSOR_FETCH_OK,          /* fresh result for the current cycle */
    APP_SENSOR_FETCH_NO_RESULT,   /* cycle never started, node unreachable, or result not ready */
} app_sensor_fetch_t;

/** Initialize the sensor client and its worker task. */
esp_err_t app_sensor_init(const app_sensor_config_t *config);

/**
 * Queue POST /start for a new cycle (non-blocking). Starts a new cycle
 * generation: any result still in flight for an older cycle is discarded.
 */
esp_err_t app_sensor_start_cycle_async(void);

/**
 * Queue a fetch of the current cycle's result (non-blocking). The worker
 * polls /status until the node is IDLE with a stored result, or gives up.
 */
esp_err_t app_sensor_request_result_async(void);

/**
 * Non-blocking check for the fetch started by app_sensor_request_result_async().
 * Returns APP_SENSOR_FETCH_PENDING until it finishes; on APP_SENSOR_FETCH_OK
 * *out_result holds this cycle's result.
 */
app_sensor_fetch_t app_sensor_take_result(nostra_result_t *out_result);

/** Blocking single GET /status (diagnostics; do not call from the UI thread). */
esp_err_t app_sensor_poll_status(nostra_phase_t *out_phase, nostra_result_t *out_result, bool *out_has_result);

#ifdef __cplusplus
}
#endif
