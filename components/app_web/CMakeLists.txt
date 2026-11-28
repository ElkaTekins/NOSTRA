idf_component_register(SRCS "app_web.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_http_server
    PRIV_REQUIRES app_sensor app_rtc app_hello esp_timer)
