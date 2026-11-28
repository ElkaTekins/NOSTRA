// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define APP_VOICE_DEFAULT_VOLUME 100U
/* Extra digital gain on the agent's voice (x2, clipped): TTS arrives quiet. */
#define APP_VOICE_OUTPUT_GAIN    2

/** Init ES8311 speaker/mic, AEC and Opus codecs. Call once after Wi-Fi is up. */
esp_err_t app_voice_init(void);

/**
 * Join the Agora channel over duplex WHIP with the URL and bearer JWT issued by
 * the NOSTRA backend (/api/device/session-prepare). Returns after signaling;
 * use app_voice_wait_connected() for the media path.
 */
esp_err_t app_voice_start(const char *whip_url, const char *bearer_token);

/** Block up to timeout_ms until media is connected. Returns false on failure. */
bool app_voice_wait_connected(uint32_t timeout_ms);

bool app_voice_is_connected(void);

/** Leave the channel and release the audio pipeline. Safe to call anytime. */
void app_voice_stop(void);

void app_voice_set_volume(unsigned volume);

#ifdef __cplusplus
}
#endif
