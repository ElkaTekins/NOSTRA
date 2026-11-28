idf_component_register(SRCS "app_rtc.c"
    INCLUDE_DIRS "include"
        "../../../submodule/esp-webrtc-solution/solutions/agora_demo/main"
    REQUIRES esp_http_client json mbedtls)
