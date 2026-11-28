idf_component_register(
    SRCS "app_voice.c" "mic_capture.c" "aec_processor.c" "pcm_ring.c" "agora_signaling.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "."
    REQUIRES esp_err
    PRIV_REQUIRES esp-mosaico-bsp esp_webrtc esp_peer av_render media_lib_utils
                  esp_http_client esp_timer mbedtls)
