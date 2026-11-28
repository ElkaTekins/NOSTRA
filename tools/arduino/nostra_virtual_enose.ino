// =====================================================
// NOSTRA Virtual Breath E-Nose — Arduino UNO R4 WiFi
//
// PoC only: values below are synthetic sensor responses, not measurements
// from a person and not a diabetes screening result.
// Simulated channels follow docs/hackathon/sensor_recommendation.md:
// MQ-138, TGS822, MQ-3, TGS2602, TGS2620, MQ-135 + SHT31/DHT22.
// =====================================================
#include <WiFiS3.h>
#include "nostra_rf_model.h"

// Configure locally before upload. Do not commit real credentials/secrets.
const char* WIFI_SSID = "itswifi";
const char* WIFI_PASS = "teensy41";
const char* HTTP_SECRET = "nostra-sensor-secret-demo";
const char* DEVICE_ID = "nostra-virtual-01";

const unsigned long BASELINE_MS = 10000;
const unsigned long BREATH_MS = 8000;
const unsigned long RECOVERY_MS = 12000;
const unsigned long SAMPLE_MS = 1000;
const uint8_t CHANNELS = 6;

enum Phase { IDLE, BASELINE, BREATH, RECOVERY };
Phase phase = IDLE;
WiFiServer httpServer(80);

struct ChannelStats {
  float baselineSum, baseline, breathDeltaSum, peakBreathDelta, recoveryTailDeltaSum;
  uint16_t baselineN, breathN, recoveryTailN;
};
ChannelStats stats[CHANNELS] = {};
float current[CHANNELS] = {};
float currentTemp = 25.0f, currentRh = 50.0f;
float tempSum = 0.0f, rhSum = 0.0f, breathResponse = 0.0f;
float baselineTempSum = 0.0f, baselineRhSum = 0.0f;
float breathTempSum = 0.0f, breathRhSum = 0.0f;
uint16_t baselineEnvN = 0, breathEnvN = 0;
float resultFeatures[NOSTRA_RF_FEATURE_COUNT] = {};
float resultVotes[NOSTRA_RF_CLASS_COUNT] = {};
float virtualScenarioScale = 1.0f;
const char* virtualScenarioLabel = "Normal_Simulated";
uint16_t samples = 0;
unsigned long phaseAt = 0, lastSampleAt = 0;
bool resultValid = false;
uint8_t resultClass = 0;
char sessionId[40] = "";

const char* const FEATURE_NAMES[NOSTRA_RF_FEATURE_COUNT] = {
  "mq138_peak_delta_norm", "tgs822_peak_delta_norm", "mq3_peak_delta_norm",
  "tgs2602_peak_delta_norm", "tgs2620_peak_delta_norm", "mq135_peak_delta_norm",
  "mq138_breathe_mean_delta_norm", "tgs822_breathe_mean_delta_norm", "mq3_breathe_mean_delta_norm",
  "tgs2602_breathe_mean_delta_norm", "tgs2620_breathe_mean_delta_norm", "mq135_breathe_mean_delta_norm",
  "mq138_recovery_tail_delta_norm", "tgs822_recovery_tail_delta_norm", "mq3_recovery_tail_delta_norm",
  "tgs2602_recovery_tail_delta_norm", "tgs2620_recovery_tail_delta_norm", "mq135_recovery_tail_delta_norm",
  "rh_breathe_delta_percent", "temp_breathe_delta_c"
};

float randomFloat(float low, float high) {
  return low + (high - low) * (random(0, 10000) / 10000.0f);
}

void resetSession() {
  memset(stats, 0, sizeof(stats));
  samples = 0;
  tempSum = rhSum = breathResponse = 0.0f;
  baselineTempSum = baselineRhSum = breathTempSum = breathRhSum = 0.0f;
  baselineEnvN = breathEnvN = 0;
  memset(resultFeatures, 0, sizeof(resultFeatures));
  memset(resultVotes, 0, sizeof(resultVotes));
  resultValid = false;
  resultClass = 0;
  const uint8_t scenario = static_cast<uint8_t>(random(0, 3));
  if (scenario == 0) {
    virtualScenarioLabel = NOSTRA_RF_LABELS[0];
    virtualScenarioScale = randomFloat(0.34f, 0.65f);
  } else if (scenario == 1) {
    virtualScenarioLabel = NOSTRA_RF_LABELS[1];
    virtualScenarioScale = randomFloat(0.72f, 1.18f);
  } else {
    virtualScenarioLabel = NOSTRA_RF_LABELS[2];
    virtualScenarioScale = randomFloat(1.25f, 1.82f);
  }
  phase = BASELINE;
  phaseAt = millis();
  lastSampleAt = phaseAt;
}

void sampleVirtualArray() {
  // Smooth response to exhaled air, with small deterministic-style noise.
  // Profile values are generated data solely to exercise the UI/pipeline.
  const float target = (phase == BREATH) ? 1.0f : 0.0f;
  const float alpha = (phase == BREATH) ? 0.24f : 0.10f;
  breathResponse += (target - breathResponse) * alpha;

  // Illustrative normalized responses for the six recommended gas channels.
  // These coefficients are not fitted or calibrated against clinical data.
  const float baseline[CHANNELS] = { 420.0f, 510.0f, 360.0f, 600.0f, 470.0f, 540.0f };
  const float response[CHANNELS] = { 0.30f, 0.22f, 0.12f, 0.16f, 0.10f, 0.14f };
  for (uint8_t i = 0; i < CHANNELS; ++i) {
    const float noise = randomFloat(-0.008f, 0.008f);
    current[i] = baseline[i] * (1.0f + (response[i] + noise) * breathResponse * virtualScenarioScale);
  }

  // Simulated chamber environment; breath increases humidity.
  currentTemp = 29.0f + randomFloat(-0.2f, 0.2f);
  currentRh = 52.0f + 30.0f * breathResponse + randomFloat(-0.8f, 0.8f);
}

void updateStats() {
  for (uint8_t i = 0; i < CHANNELS; ++i) {
    if (phase == BASELINE) {
      stats[i].baselineSum += current[i];
      stats[i].baselineN++;
    } else if (stats[i].baselineN > 0 && phase == BREATH) {
      const float delta = current[i] - stats[i].baseline;
      stats[i].breathDeltaSum += delta;
      stats[i].breathN++;
      if (delta > stats[i].peakBreathDelta) stats[i].peakBreathDelta = delta;
    } else if (stats[i].baselineN > 0 && phase == RECOVERY &&
               millis() - phaseAt > RECOVERY_MS - 3 * SAMPLE_MS) {
      stats[i].recoveryTailDeltaSum += current[i] - stats[i].baseline;
      stats[i].recoveryTailN++;
    }
  }
  tempSum += currentTemp;
  rhSum += currentRh;
  samples++;
  if (phase == BASELINE) {
    baselineTempSum += currentTemp;
    baselineRhSum += currentRh;
    baselineEnvN++;
  } else if (phase == BREATH) {
    breathTempSum += currentTemp;
    breathRhSum += currentRh;
    breathEnvN++;
  }
}

void finishBaseline() {
  for (uint8_t i = 0; i < CHANNELS; ++i) {
    stats[i].baseline = stats[i].baselineN ? stats[i].baselineSum / stats[i].baselineN : 0.0f;
  }
  phase = BREATH;
  phaseAt = millis();
}

void extractModelFeatures() {
  for (uint8_t i = 0; i < CHANNELS; ++i) {
    const float baseline = stats[i].baseline;
    resultFeatures[i] = baseline > 1e-6f ? stats[i].peakBreathDelta / baseline : 0.0f;
    resultFeatures[CHANNELS + i] = baseline > 1e-6f && stats[i].breathN
      ? stats[i].breathDeltaSum / stats[i].breathN / baseline : 0.0f;
    resultFeatures[2 * CHANNELS + i] = baseline > 1e-6f && stats[i].recoveryTailN
      ? stats[i].recoveryTailDeltaSum / stats[i].recoveryTailN / baseline : 0.0f;
  }
  resultFeatures[3 * CHANNELS] = baselineEnvN && breathEnvN
    ? breathRhSum / breathEnvN - baselineRhSum / baselineEnvN : 0.0f;
  resultFeatures[3 * CHANNELS + 1] = baselineEnvN && breathEnvN
    ? breathTempSum / breathEnvN - baselineTempSum / baselineEnvN : 0.0f;
}

void finishSession() {
  extractModelFeatures();
  resultClass = nostra_rf_predict(resultFeatures, resultVotes);
  resultValid = true;
  snprintf(sessionId, sizeof(sessionId), "%s-%lu", DEVICE_ID, millis());
  Serial.print("[NOSTRA][RF] Synthetic scenario: "); Serial.println(virtualScenarioLabel);
  Serial.print("[NOSTRA][RF] Predicted class: "); Serial.println(NOSTRA_RF_LABELS[resultClass]);
  Serial.print("[NOSTRA][RF] Vote share (not probability): "); Serial.println(resultVotes[resultClass], 3);
  phase = IDLE;
}

const char* phaseName() {
  switch (phase) {
    case BASELINE: return "BASELINE";
    case BREATH: return "BREATH";
    case RECOVERY: return "RECOVERY";
    default: return "IDLE";
  }
}

void sendResponse(WiFiClient& client, int code, const char* label, const String& body) {
  client.print("HTTP/1.1 "); client.print(code); client.print(" "); client.println(label);
  client.println("Content-Type: application/json");
  client.println("Access-Control-Allow-Origin: *");
  client.println("Access-Control-Allow-Headers: Content-Type, X-Secret");
  client.println("Connection: close");
  client.print("Content-Length: "); client.println(body.length());
  client.println(); client.print(body);
}

void handleHttp() {
  WiFiClient client = httpServer.available();
  if (!client) return;
  const unsigned long started = millis();
  while (!client.available() && millis() - started < 100) delay(1);
  if (!client.available()) { client.stop(); return; }

  String request;
  while (client.available() && request.length() < 768) request += (char)client.read();
  const int lineEnd = request.indexOf('\n');
  String requestLine = lineEnd >= 0 ? request.substring(0, lineEnd) : request;
  requestLine.trim();

  if (requestLine.startsWith("GET /health ")) {
    sendResponse(client, 200, "OK", "{\"ok\":true,\"device\":\"NOSTRA-virtual\",\"is_dummy\":true}");
  } else if (requestLine.startsWith("GET /status ")) {
    String body = "{\"phase\":\"" + String(phaseName()) + "\",\"is_dummy\":true,\"sensor_profile\":\"recommended_breath_array_virtual\",\"samples\":" + String(samples);
    body += ",\"temp_c\":" + String(samples ? tempSum / samples : currentTemp, 1);
    body += ",\"rh\":" + String(samples ? rhSum / samples : currentRh, 1);
    body += ",\"last_session\":";
    if (resultValid) {
      body += "{\"predicted_class\":\"" + String(NOSTRA_RF_LABELS[resultClass]) + "\",\"synthetic_scenario\":\"" + String(virtualScenarioLabel) + "\"";
      body += ",\"vote_share\":" + String(resultVotes[resultClass], 4);
      body += ",\"class_votes\":[" + String(resultVotes[0], 4) + "," + String(resultVotes[1], 4) + "," + String(resultVotes[2], 4) + "]";
      body += ",\"quality\":\"simulated\",\"session_id\":\"" + String(sessionId) + "\",\"is_synthetic\":true";
      body += ",\"interpretation_scope\":\"synthetic_scenario_only_not_medical_result\"";
      body += ",\"assistant_context\":\"Explain only the simulated sensor scenario; do not infer or diagnose diabetes.\"";
      body += ",\"model_type\":\"random_forest_synthetic_v1\",\"features\":{";
      for (uint8_t i = 0; i < NOSTRA_RF_FEATURE_COUNT; ++i) {
        if (i) body += ",";
        body += "\"" + String(FEATURE_NAMES[i]) + "\":" + String(resultFeatures[i], 6);
      }
      body += "}}";
    } else body += "null";
    body += "}";
    sendResponse(client, 200, "OK", body);
  } else if (requestLine.startsWith("POST /start ")) {
    const int secretAt = request.indexOf("X-Secret:");
    String supplied;
    if (secretAt >= 0) {
      const int valueStart = secretAt + 9;
      const int valueEnd = request.indexOf('\n', valueStart);
      supplied = request.substring(valueStart, valueEnd >= 0 ? valueEnd : request.length());
      supplied.trim();
    }
    if (!strcmp(HTTP_SECRET, "CHANGE_ME") || supplied != HTTP_SECRET) {
      sendResponse(client, 401, "Unauthorized", "{\"ok\":false,\"error\":\"unauthorized\"}");
    } else if (phase != IDLE) {
      sendResponse(client, 409, "Conflict", "{\"ok\":false,\"error\":\"busy\",\"phase\":\"" + String(phaseName()) + "\"}");
    } else {
      resetSession();
      sendResponse(client, 200, "OK", "{\"ok\":true,\"message\":\"virtual session started\",\"is_dummy\":true}");
    }
  } else {
    sendResponse(client, 404, "Not Found", "{\"ok\":false,\"error\":\"not_found\"}");
  }
  delay(1);
  client.stop();
}

void setup() {
  Serial.begin(115200);
  randomSeed(analogRead(A1));
  Serial.println("NOSTRA virtual breath e-nose PoC (synthetic data only)");
  if (strcmp(WIFI_SSID, "CHANGE_ME") == 0 || strcmp(WIFI_PASS, "CHANGE_ME") == 0) {
    Serial.println("Set local Wi-Fi values in this sketch before connecting.");
    return;
  }
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  for (uint8_t i = 0; i < 20 && WiFi.status() != WL_CONNECTED; ++i) delay(500);
  if (WiFi.status() != WL_CONNECTED) { Serial.println("Wi-Fi connection failed"); return; }
  httpServer.begin();
  Serial.print("HTTP server: http://"); Serial.println(WiFi.localIP());
  Serial.println("GET /health, GET /status, POST /start (X-Secret header)");
}

void loop() {
  if (WiFi.status() == WL_CONNECTED) handleHttp();
  if (phase == IDLE || millis() - lastSampleAt < SAMPLE_MS) return;
  lastSampleAt = millis();
  sampleVirtualArray();
  updateStats();

  const unsigned long elapsed = millis() - phaseAt;
  if (phase == BASELINE && elapsed >= BASELINE_MS) finishBaseline();
  else if (phase == BREATH && elapsed >= BREATH_MS) { phase = RECOVERY; phaseAt = millis(); }
  else if (phase == RECOVERY && elapsed >= RECOVERY_MS) finishSession();
}
