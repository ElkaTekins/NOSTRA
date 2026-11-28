// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    char backend_url[128];  /* e.g. "http://192.168.1.50:8787" */
    char device_id[48];     /* e.g. "nostra-device-01" */
    char device_key[64];    /* x-device-key */
    /* The Agora App Certificate stays on the backend: it signs the WHIP JWT
     * returned by /api/device/session-prepare. */
} app_rtc_config_t;

/** Initialize the Agora session client and the on-device voice pipeline. */
esp_err_t app_rtc_init(const app_rtc_config_t *config);

/*
 * All calls below are non-blocking: they queue a command for the RTC worker
 * task, which talks to the backend in order. Failures are logged there.
 */

/** Queue: prepare + start the Agora agent session for this device. */
esp_err_t app_rtc_connect(void);

/** Queue: tell the agent the screen entered a phase ("baseline", "breath", "recovery"). */
esp_err_t app_rtc_notify_phase(const char *phase);

/**
 * Queue: tell the agent this cycle's result so it can read it out.
 * Pass predicted_class = NULL to report that no result is available.
 */
esp_err_t app_rtc_notify_result(const char *predicted_class, float vote_share, const char *quality,
                                const char *session_id);

/** Queue: stop the agent session. */
esp_err_t app_rtc_disconnect(void);

/** True while an agent session is active (Mosaico in the Agora channel). */
bool app_rtc_is_connected(void);

#ifdef __cplusplus
}
#endif
