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
    char whip_base_url[128];/* Agora WHIP endpoint */
    char app_id[64];
    char app_cert[64];
} app_rtc_config_t;

/** Initialize RTC audio component. */
esp_err_t app_rtc_init(const app_rtc_config_t *config);

/** Prepare session with backend, obtain channel credentials, and connect WebRTC duplex audio. */
esp_err_t app_rtc_connect(void);

/** Disconnect WebRTC audio and stop agent session. */
esp_err_t app_rtc_disconnect(void);

/** Check if WebRTC audio is actively connected. */
bool app_rtc_is_connected(void);

#ifdef __cplusplus
}
#endif
