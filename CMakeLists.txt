cmake_minimum_required(VERSION 3.16)
set(MOSAICO_UTILS_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../submodule/esp-mosaico-utils")
set(MOSAICO_BSP_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../submodule/esp-mosaico-bsp")
if(NOT SDKCONFIG)
    set(SDKCONFIG "${CMAKE_BINARY_DIR}/sdkconfig")
endif()
if(NOT SDKCONFIG_DEFAULTS)
    set(SDKCONFIG_DEFAULTS "sdkconfig.defaults;sdkconfig.application.defaults")
endif()
include("${MOSAICO_UTILS_ROOT}/mosaico-tools/cmake/gsp_compiler.cmake")
list(APPEND EXTRA_COMPONENT_DIRS
    "${MOSAICO_UTILS_ROOT}/mosaico-tools/components/esp_mosaico_app_recovery"
    "${MOSAICO_UTILS_ROOT}/mosaico-tools/components/esp_mosaico_gsp_bundle"
    "${MOSAICO_UTILS_ROOT}/mosaico-tools/components/esp_mosaico_gsp_iris"
    # Only the WebRTC pieces used by components/app_voice (codec_board does not support esp32s31).
    "${CMAKE_CURRENT_LIST_DIR}/../../submodule/esp-webrtc-solution/components/esp_peer"
    "${CMAKE_CURRENT_LIST_DIR}/../../submodule/esp-webrtc-solution/components/esp_webrtc"
    "${CMAKE_CURRENT_LIST_DIR}/../../submodule/esp-webrtc-solution/components/av_render"
    "${CMAKE_CURRENT_LIST_DIR}/../../submodule/esp-webrtc-solution/components/media_lib_utils"
    "${CMAKE_CURRENT_LIST_DIR}/../../submodule/esp-webrtc-solution/components/webrtc_utils")
include("${MOSAICO_UTILS_ROOT}/mosaico-tools/cmake/mosaico_idf_project.cmake")
project(nostra VERSION 1.0.0)
include("${MOSAICO_UTILS_ROOT}/mosaico-tools/cmake/system_update.cmake")
