// SPDX-License-Identifier: Apache-2.0
/*
 * Browser control panel for the NOSTRA terminal (fallback for the LCD).
 *
 *   GET  /        single-page UI (polls /state)
 *   GET  /state   JSON snapshot of the session
 *   POST /start   start (or repeat) a screening cycle
 *   POST /stop    stop the cycle and end the voice session
 *
 * The flow mirrors components/app_hello: the voice session is queued first,
 * the Arduino cycle is started, then a 250 ms ticker walks the phases and
 * reports each one to the agent; after recovery it reads this cycle's result.
 */
#include "app_web.h"

#include <stdio.h>
#include <string.h>

#include "app_hello.h"
#include "app_rtc.h"
#include "app_sensor.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "app_web";

#define TICK_MS             250
#define TICKS_PER_SECOND    (1000 / TICK_MS)
#define BASELINE_SECONDS    10   /* must match BASELINE_MS on the Arduino */
#define BREATH_SECONDS      8    /* must match BREATH_MS */
#define RECOVERY_SECONDS    13   /* Arduino RECOVERY_MS is 12 s; +1 s margin */
#define RESULT_WAIT_TICKS   (8 * TICKS_PER_SECOND)
#define VOICE_WAIT_TICKS    (25 * TICKS_PER_SECOND)

typedef enum {
    WEB_IDLE = 0,
    WEB_CONNECTING,
    WEB_BASELINE,
    WEB_BREATH,
    WEB_RECOVERY,
    WEB_ANALYZING,
    WEB_RESULT,
} web_phase_t;

static struct {
    SemaphoreHandle_t lock;
    web_phase_t phase;
    int ticks_left;
    bool sensor_ok;
    bool has_result;
    nostra_result_t result;
} s;

static httpd_handle_t s_server;

static const char *phase_name(web_phase_t phase)
{
    switch (phase) {
    case WEB_CONNECTING: return "connecting";
    case WEB_BASELINE: return "baseline";
    case WEB_BREATH: return "breath";
    case WEB_RECOVERY: return "recovery";
    case WEB_ANALYZING: return "analyzing";
    case WEB_RESULT: return "result";
    default: return "idle";
    }
}

static const char *class_wire_name(nostra_class_t model_class)
{
    switch (model_class) {
    case NOSTRA_CLASS_NORMAL: return "Normal_Simulated";
    case NOSTRA_CLASS_PREDIABETES: return "Prediabetes_Simulated";
    case NOSTRA_CLASS_DIABETES: return "Diabetes_Simulated";
    default: return NULL;
    }
}

static const char *class_label(nostra_class_t model_class)
{
    switch (model_class) {
    case NOSTRA_CLASS_NORMAL: return "NORMAL";
    case NOSTRA_CLASS_PREDIABETES: return "PREDIABETES";
    case NOSTRA_CLASS_DIABETES: return "DIABETES";
    default: return "NO RESULT";
    }
}

/* Caller holds s.lock. */
static void enter_phase(web_phase_t phase)
{
    s.phase = phase;
    switch (phase) {
    case WEB_BASELINE:
        app_rtc_notify_phase("baseline");
        s.ticks_left = BASELINE_SECONDS * TICKS_PER_SECOND;
        break;
    case WEB_BREATH:
        app_rtc_notify_phase("breath");
        s.ticks_left = BREATH_SECONDS * TICKS_PER_SECOND;
        break;
    case WEB_RECOVERY:
        app_rtc_notify_phase("recovery");
        s.ticks_left = RECOVERY_SECONDS * TICKS_PER_SECOND;
        break;
    case WEB_ANALYZING:
        s.ticks_left = RESULT_WAIT_TICKS;
        if (app_sensor_request_result_async() != ESP_OK) {
            ESP_LOGW(TAG, "Result fetch not queued");
        }
        break;
    default:
        s.ticks_left = 0;
        break;
    }
}

/* Caller holds s.lock. */
static void finish_with(const nostra_result_t *fresh)
{
    if (fresh) {
        s.result = *fresh;
        s.has_result = true;
        app_rtc_notify_result(class_wire_name(fresh->model_class), fresh->vote_share,
                              fresh->quality, fresh->session_id);
    } else {
        s.has_result = false;
        memset(&s.result, 0, sizeof(s.result));
        app_rtc_notify_result(NULL, 0.0f, NULL, NULL);
    }
    s.phase = WEB_RESULT;
    s.ticks_left = 0;
}

static void ticker_task(void *arg)
{
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(TICK_MS));
        xSemaphoreTake(s.lock, portMAX_DELAY);
        if (s.phase == WEB_CONNECTING) {
            /* Start the cycle once the agent can speak (or give up after 25 s). */
            if (app_rtc_is_connected() || s.ticks_left <= 1) {
                s.sensor_ok = app_sensor_start_cycle_async() == ESP_OK;
                enter_phase(WEB_BASELINE);
            } else {
                s.ticks_left--;
            }
        } else if (s.phase == WEB_ANALYZING) {
            nostra_result_t fresh;
            const app_sensor_fetch_t fetch = app_sensor_take_result(&fresh);
            if (fetch == APP_SENSOR_FETCH_OK) {
                finish_with(&fresh);
            } else if (fetch == APP_SENSOR_FETCH_NO_RESULT || s.ticks_left <= 1) {
                ESP_LOGW(TAG, "No fresh sensor result");
                finish_with(NULL);
            } else {
                s.ticks_left--;
            }
        } else if (s.phase >= WEB_BASELINE && s.phase <= WEB_RECOVERY) {
            if (s.ticks_left > 1) {
                s.ticks_left--;
            } else if (s.phase == WEB_BASELINE) {
                enter_phase(WEB_BREATH);
            } else if (s.phase == WEB_BREATH) {
                enter_phase(WEB_RECOVERY);
            } else {
                enter_phase(WEB_ANALYZING);
            }
        }
        xSemaphoreGive(s.lock);
    }
}

static esp_err_t start_handler(httpd_req_t *req)
{
    xSemaphoreTake(s.lock, portMAX_DELAY);
    /* Voice session first, so the baseline event is queued behind it. */
    if (app_rtc_connect() != ESP_OK) {
        ESP_LOGW(TAG, "Voice session not queued");
    }
    s.has_result = false;
    s.phase = WEB_CONNECTING;
    s.ticks_left = VOICE_WAIT_TICKS;
    xSemaphoreGive(s.lock);
    ESP_LOGI(TAG, "Screening started from the web panel");
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

static esp_err_t stop_handler(httpd_req_t *req)
{
    xSemaphoreTake(s.lock, portMAX_DELAY);
    s.phase = WEB_IDLE;
    s.ticks_left = 0;
    app_rtc_disconnect();
    xSemaphoreGive(s.lock);
    ESP_LOGI(TAG, "Session stopped from the web panel");
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

static esp_err_t state_handler(httpd_req_t *req)
{
    char body[512];
    xSemaphoreTake(s.lock, portMAX_DELAY);
    const int seconds = (s.ticks_left + TICKS_PER_SECOND - 1) / TICKS_PER_SECOND;
    snprintf(body, sizeof(body),
             "{\"phase\":\"%s\",\"seconds\":%d,\"voice\":%s,\"sensor_ok\":%s,"
             "\"has_result\":%s,\"label\":\"%s\",\"vote_share\":%.3f,"
             "\"quality\":\"%s\",\"temp_c\":%.1f,\"rh\":%.1f,\"samples\":%u}",
             phase_name(s.phase), (s.phase == WEB_ANALYZING || s.phase == WEB_CONNECTING) ? 0 : seconds,
             app_rtc_is_connected() ? "true" : "false", s.sensor_ok ? "true" : "false",
             s.has_result ? "true" : "false",
             s.has_result ? class_label(s.result.model_class) : "NO RESULT",
             (double)s.result.vote_share, s.has_result ? s.result.quality : "",
             (double)s.result.temp_c, (double)s.result.rh, (unsigned)s.result.samples);
    xSemaphoreGive(s.lock);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, body);
}

static const char INDEX_HTML[] =
"<!doctype html><html lang=en><head><meta charset=utf-8>"
"<meta name=viewport content='width=device-width,initial-scale=1'>"
"<title>NOSTRA Terminal</title><style>"
":root{color-scheme:dark}body{margin:0;font-family:system-ui,sans-serif;background:#0b1220;color:#e6edf6;"
"display:flex;min-height:100vh;align-items:center;justify-content:center}"
".card{width:min(440px,92vw);background:#111a2e;border:1px solid #22304d;border-radius:20px;padding:28px;text-align:center}"
"h1{margin:0 0 4px;font-size:22px;letter-spacing:.08em}.sub{color:#8ea0bf;font-size:13px;margin-bottom:22px}"
"#phase{font-size:28px;font-weight:700;letter-spacing:.06em}#prompt{color:#b8c6dd;margin:8px 0 2px;min-height:22px}"
"#count{font-size:72px;font-weight:800;margin:10px 0;font-variant-numeric:tabular-nums}"
"#label{font-size:34px;font-weight:800;margin:10px 0}.stats{display:grid;grid-template-columns:repeat(3,1fr);gap:8px;margin:14px 0}"
".stat{background:#0b1220;border-radius:10px;padding:8px;font-size:12px;color:#8ea0bf}.stat b{display:block;color:#e6edf6;font-size:16px}"
"button{font:inherit;font-weight:700;border:0;border-radius:12px;padding:14px 18px;margin:6px;cursor:pointer}"
"#start{background:#22c55e;color:#06210f;min-width:200px}#stop{background:#334155;color:#e6edf6}"
".pill{display:inline-block;font-size:12px;padding:3px 10px;border-radius:99px;background:#1e293b;color:#8ea0bf;margin:2px}"
".on{background:#14532d;color:#bbf7d0}.note{font-size:11px;color:#6b7c99;margin-top:18px;line-height:1.5}"
"</style></head><body><div class=card>"
"<h1>NOSTRA</h1><div class=sub>Edge-AI breath screening &middot; ESP-Mosaico terminal</div>"
"<div><span id=voice class=pill>voice: off</span><span id=sensor class=pill>sensor</span></div>"
"<div id=phase>READY</div><div id=prompt>Tap Start Screening to begin.</div>"
"<div id=count></div><div id=label></div>"
"<div id=stats class=stats style=display:none><div class=stat>RF votes<b id=vs>-</b></div>"
"<div class=stat>Temp<b id=tc>-</b></div><div class=stat>RH<b id=rh>-</b></div></div>"
"<div><button id=start onclick=act('start')>Start Screening</button><button id=stop onclick=act('stop')>Stop</button></div>"
"<div class=note>Screening indication only, not a medical diagnosis. Model trained on synthetic data.</div>"
"</div><script>"
"const P={idle:['READY','Tap Start Screening to begin.'],baseline:['BASELINE','Measuring room air. Do not breathe into the sensor.'],"
"breath:['BREATHE','Breathe out gently and steadily toward the intake.'],recovery:['RECOVERY','Chamber resetting. Analyzing your breath...'],"
"connecting:['CONNECTING','Connecting to the NOSTRA voice assistant...'],analyzing:['ANALYZING','Edge AI model is classifying your breath pattern.'],result:['RESULT','Ask NOSTRA about your result.']};"
"const $=i=>document.getElementById(i);"
"async function act(a){try{await fetch('/'+a,{method:'POST'})}catch(e){}poll()}"
"async function poll(){try{const s=await (await fetch('/state')).json();const p=P[s.phase]||P.idle;"
"$('phase').textContent=p[0];$('prompt').textContent=p[1];"
"$('count').textContent=(s.phase==='baseline'||s.phase==='breath'||s.phase==='recovery')?s.seconds:(s.phase==='analyzing'?'...':'');"
"const r=s.phase==='result';$('label').textContent=r?s.label:'';$('stats').style.display=r&&s.has_result?'grid':'none';"
"$('vs').textContent=s.vote_share.toFixed(2);$('tc').textContent=s.temp_c.toFixed(1)+' C';$('rh').textContent=s.rh.toFixed(1)+'%';"
"$('start').textContent=r?'Repeat Screening':'Start Screening';"
"$('voice').textContent='voice: '+(s.voice?'live':'off');$('voice').className='pill'+(s.voice?' on':'');"
"$('sensor').textContent='sensor: '+(s.sensor_ok?'ok':'n/a');$('sensor').className='pill'+(s.sensor_ok?' on':'');"
"}catch(e){$('prompt').textContent='Terminal not reachable...'}}"
"setInterval(poll,500);poll();"
"</script></body></html>";

static esp_err_t index_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html");
    return httpd_resp_send(req, INDEX_HTML, sizeof(INDEX_HTML) - 1);
}

esp_err_t app_web_start(void)
{
    if (s_server) {
        return ESP_OK;
    }
    s.lock = xSemaphoreCreateMutex();
    if (!s.lock) {
        return ESP_ERR_NO_MEM;
    }
    if (xTaskCreate(ticker_task, "app_web_tick", 4096, NULL, 5, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = 80;
    config.lru_purge_enable = true;
    config.stack_size = 6144;
    esp_err_t err = httpd_start(&s_server, &config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "HTTP server failed to start: %s", esp_err_to_name(err));
        s_server = NULL;
        return err;
    }
    const httpd_uri_t routes[] = {
        {.uri = "/", .method = HTTP_GET, .handler = index_handler},
        {.uri = "/state", .method = HTTP_GET, .handler = state_handler},
        {.uri = "/start", .method = HTTP_POST, .handler = start_handler},
        {.uri = "/stop", .method = HTTP_POST, .handler = stop_handler},
    };
    for (size_t i = 0; i < sizeof(routes) / sizeof(routes[0]); ++i) {
        httpd_register_uri_handler(s_server, &routes[i]);
    }
    ESP_LOGI(TAG, "Web control panel ready on port 80");
    return ESP_OK;
}
