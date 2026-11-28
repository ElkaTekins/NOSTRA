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

/** Initialize the sensor client. */
esp_err_t app_sensor_init(const app_sensor_config_t *config);

/** Trigger a new measurement cycle on the sensor node (/start). */
esp_err_t app_sensor_start_cycle(void);

/** Poll current status and retrieve completed result if available (/status). */
esp_err_t app_sensor_poll_status(nostra_phase_t *out_phase, nostra_result_t *out_result, bool *out_has_result);

#ifdef __cplusplus
}
#endif
