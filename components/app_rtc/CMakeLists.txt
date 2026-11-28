idf_component_register(SRCS "app_rtc.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_http_client mbedtls
    PRIV_REQUIRES app_voice)
