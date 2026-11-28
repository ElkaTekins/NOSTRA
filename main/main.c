// SPDX-License-Identifier: Apache-2.0
#include "app_config.h"
#include "app_display.h"
#include "app_hello.h"
#include "app_rtc.h"
#include "app_sensor.h"
#include "app_web.h"
#include "esp_event.h"
#include "esp_iris.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "iris_ota_support.h"
#include "iris_screen_mirror.h"
#include "mbedtls/platform_util.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "ui_bundle.h"

#include <string.h>

static const char *TAG = "nostra";

static struct {
    esp_gsp_handle_t ui;
    app_nostra_handle_t controller;
} application;

/* ═══════════════════════════════════════════════════════════════════
 * Wi-Fi STA — connect using Vibe Mode credentials from shared NVS.
 * Without this, neither the Arduino sensor nor the cloud backend
 * can be reached over HTTP/HTTPS.
 * ═══════════════════════════════════════════════════════════════════ */

static EventGroupHandle_t s_wifi_event_group;
static const int WIFI_CONNECTED_BIT = BIT0;
static const int WIFI_FAIL_BIT      = BIT1;
static int s_retry_count = 0;
#define WIFI_MAX_RETRY 10

static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data)
{
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        /* Never give up: phone hotspots can take a while to accept a client,
         * and the link may drop during a demo. */
        s_retry_count++;
        if (s_retry_count <= WIFI_MAX_RETRY || s_retry_count % 10 == 0) {
            ESP_LOGW(TAG, "Wi-Fi disconnected, retrying (%d)...", s_retry_count);
        }
        if (s_retry_count == WIFI_MAX_RETRY) {
            xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
        }
        xEventGroupClearBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
        esp_wifi_connect();
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
        ESP_LOGI(TAG, "Wi-Fi connected — IP: " IPSTR, IP2STR(&event->ip_info.ip));
        s_retry_count = 0;
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
    }
}

static bool wifi_sta_init(const char *ssid, const char *password)
{
    s_wifi_event_group = xEventGroupCreate();

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    esp_event_handler_instance_t instance_any_id;
    esp_event_handler_instance_t instance_got_ip;
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                    &wifi_event_handler, NULL, &instance_any_id));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                    &wifi_event_handler, NULL, &instance_got_ip));

    wifi_config_t wifi_config = {
        .sta = {
            .threshold.authmode = strlen(password) > 0 ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN,
        },
    };
    /* Use WIFI_STORAGE_RAM: credentials come from shared NVS, not Wi-Fi NVS. */
    strlcpy((char *)wifi_config.sta.ssid, ssid, sizeof(wifi_config.sta.ssid));
    strlcpy((char *)wifi_config.sta.password, password, sizeof(wifi_config.sta.password));

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "Connecting to Wi-Fi SSID: %s ...", ssid);

    EventBits_t bits = xEventGroupWaitBits(s_wifi_event_group,
                                           WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
                                           pdFALSE, pdFALSE, pdMS_TO_TICKS(30000));

    if (bits & WIFI_CONNECTED_BIT) {
        return true;
    }
    ESP_LOGW(TAG, "Wi-Fi not connected yet; still retrying in the background");
    return false;
}

/* Touch UI on the CO5300. Returns false if the display cannot start; the
 * sensor, voice and web panel still run in that case. */
static bool start_display(void)
{
    /* ── Display & UI ───────────────────────────────────────── */
    esp_gsp_config_t config;
    const esp_err_t err = ui_bundle_open(&config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "GSP UI unavailable (0x%x); Recovery RPC remains active", err);
        return false;
    }
    esp_gsp_esp_lcd_config_t display;
    const esp_err_t display_err = app_display_init(&display);
    if (display_err != ESP_OK) {
        ESP_LOGE(TAG, "Display unavailable (0x%x); Recovery RPC remains active", display_err);
        return false;
    }
    ESP_ERROR_CHECK(iris_screen_mirror_init());
    const esp_err_t start_err = esp_gsp_esp_lcd_start(&config, &display, &application.ui);
    if (start_err != ESP_OK) {
        /* Do not abort: a crash here boot-loops the device. */
        ESP_LOGE(TAG, "GSP display start failed (0x%x); Recovery RPC remains active", start_err);
        return false;
    }
    ESP_ERROR_CHECK(iris_screen_mirror_attach(application.ui));
    ESP_ERROR_CHECK(app_nostra_create(application.ui, &application.controller));
    return true;

}

void app_main(void)
{
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_iris_boot_probe());
    ESP_ERROR_CHECK(nvs_flash_init());
    iris_ota_support_start();

    /* ── Wi-Fi connection ───────────────────────────────────── */
    bool wifi_ok = false;
    app_config_wifi_t wifi;
    const esp_err_t wifi_err = app_config_load_wifi(&wifi);
    if (wifi_err == ESP_OK) {
        ESP_LOGI(TAG, "Wi-Fi configuration available for SSID: %s", wifi.ssid);
        wifi_ok = wifi_sta_init(wifi.ssid, wifi.password);
    } else {
        /* Fallback: Hubungkan langsung ke Wi-Fi lab / itswifi */
        ESP_LOGI(TAG, "NVS Wi-Fi empty, connecting to default SSID: itswifi ...");
        wifi_ok = wifi_sta_init("itswifi", "teensy41");
    }
    mbedtls_platform_zeroize(&wifi, sizeof(wifi));

    /* ── Display & UI (touch screen) ─────────────────────────── */
    const bool display_ok = start_display();

    /* ── Sensor client ──────────────────────────────────────── */
    app_sensor_config_t sensor_cfg = {
        .base_url = "http://10.101.176.49",
        .secret = "nostra-sensor-secret-demo",
        .timeout_ms = 3000,
    };
    app_sensor_init(&sensor_cfg);

    /* ── Agora RTC agent client ─────────────────────────────── */
    app_rtc_config_t rtc_cfg = {
        .backend_url = "https://nostra-backend-4xj1.onrender.com",
        .device_id = "nostra-mosaico-terminal",
        .device_key = "device-key-local-demo",
    };
    app_rtc_init(&rtc_cfg);

    /* ── Web control panel (http://<terminal-ip>/) ─────────── */
    if (wifi_err == ESP_OK && app_web_start() != ESP_OK) {
        ESP_LOGW(TAG, "Web control panel unavailable");
    }

    /* ── Propagate connectivity status to UI ─────────────────── */
    if (display_ok) {
        app_nostra_set_status(application.controller, wifi_ok, false);
    }

    ESP_LOGI(TAG, "NOSTRA terminal ready (wifi=%s display=%s); web panel on http://<terminal-ip>/",
             wifi_ok ? "connected" : "offline", display_ok ? "ok" : "unavailable");
}
