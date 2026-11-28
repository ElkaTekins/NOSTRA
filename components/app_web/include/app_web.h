// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Web control panel served by the terminal itself on the local Wi-Fi
 * (http://<terminal-ip>/). It runs the same screening flow as the touch UI
 * (baseline -> breath -> recovery -> result) with the same sensor and Agora
 * voice calls, so the demo works from any phone or laptop browser when the
 * built-in display is unavailable.
 *
 * Requires Wi-Fi, app_sensor_init() and app_rtc_init() to have been called.
 */
esp_err_t app_web_start(void);

#ifdef __cplusplus
}
#endif
