// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "esp_capture_audio_src_if.h"
#include "esp_codec_dev.h"

void mic_capture_set_microphone(esp_codec_dev_handle_t microphone);
esp_capture_audio_src_if_t *mic_capture_source(void);
