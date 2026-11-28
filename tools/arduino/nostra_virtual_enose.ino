// =====================================================
// NOSTRA Virtual Breath E-Nose — Arduino UNO R4 WiFi
//
// PoC only: values below are synthetic sensor responses, not measurements
// from a person and not a diabetes screening result.
// Simulated channels follow docs/hackathon/sensor_recommendation.md:
// MQ-138, TGS822, MQ-3, TGS2602, TGS2620, MQ-135 + SHT31/DHT22.
// =====================================================
#include <WiFiS3.h>

// =====================================================
// EMBEDDED RANDOM FOREST MODEL (Inlined for Cloud Editor)
// =====================================================
static constexpr uint16_t NOSTRA_RF_TREE_COUNT = 48;
static constexpr uint16_t NOSTRA_RF_NODE_COUNT = 242;
static constexpr uint8_t NOSTRA_RF_CLASS_COUNT = 3;
static constexpr uint8_t NOSTRA_RF_FEATURE_COUNT = 20;
static const char* const NOSTRA_RF_LABELS[NOSTRA_RF_CLASS_COUNT] = {
    "Normal_Simulated", "Prediabetes_Simulated", "Diabetes_Simulated"
};
struct NostraRfNode { int8_t feature; int8_t label; int16_t left; int16_t right; float threshold; };
static const uint16_t NOSTRA_RF_TREE_OFFSETS[49] = {
    0, 5, 10, 15, 20, 25, 30, 35, 40, 45, 50, 55, 60, 65, 72, 77, 82, 87, 92, 97, 102, 107, 112, 117, 122, 127, 132, 137, 142, 147, 152, 157, 162, 167, 172, 177, 182, 187, 192, 197, 202, 207, 212, 217, 222, 227, 232, 237, 242
};
static const NostraRfNode NOSTRA_RF_NODES[NOSTRA_RF_NODE_COUNT] = {
    {12, 2, 1, 4, 0.0405603051f},
    {9, 1, 2, 3, 0.0829399309f},
    {-1, 0, -1, -1, 0.0f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {7, 2, 6, 9, 0.201324775f},
    {10, 0, 7, 8, 0.0511632168f},
    {-1, 0, -1, -1, 0.0f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {15, 2, 11, 14, 0.0220468071f},
    {0, 1, 12, 13, 0.198658856f},
    {-1, 0, -1, -1, 0.0f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {6, 0, 16, 17, 0.15489994f},
    {-1, 0, -1, -1, 0.0f},
    {16, 1, 18, 19, 0.0137927211f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {13, 1, 21, 22, 0.0168223698f},
    {-1, 0, -1, -1, 0.0f},
    {6, 1, 23, 24, 0.273879049f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {6, 2, 26, 29, 0.27416717f},
    {2, 1, 27, 28, 0.083108359f},
    {-1, 0, -1, -1, 0.0f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {0, 1, 31, 34, 0.350688749f},
    {3, 1, 32, 33, 0.104110543f},
    {-1, 0, -1, -1, 0.0f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {6, 1, 36, 39, 0.273879049f},
    {17, 1, 37, 38, 0.0109533373f},
    {-1, 0, -1, -1, 0.0f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {5, 1, 41, 44, 0.160964321f},
    {10, 1, 42, 43, 0.0518011469f},
    {-1, 0, -1, -1, 0.0f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {10, 0, 46, 47, 0.0512208898f},
    {-1, 0, -1, -1, 0.0f},
    {6, 2, 48, 49, 0.273879049f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {2, 2, 51, 54, 0.141352192f},
    {6, 1, 52, 53, 0.15489994f},
    {-1, 0, -1, -1, 0.0f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {10, 0, 56, 57, 0.0511632168f},
    {-1, 0, -1, -1, 0.0f},
    {12, 2, 58, 59, 0.0406475678f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {12, 2, 61, 64, 0.0409115351f},
    {6, 1, 62, 63, 0.154416951f},
    {-1, 0, -1, -1, 0.0f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {2, 0, 66, 67, 0.0800842283f},
    {-1, 0, -1, -1, 0.0f},
    {16, 1, 68, 71, 0.0139345974f},
    {9, 1, 69, 70, 0.0863381031f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {1, 0, 73, 74, 0.146714831f},
    {-1, 0, -1, -1, 0.0f},
    {11, 1, 75, 76, 0.128836741f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {1, 1, 78, 81, 0.257743155f},
    {17, 1, 79, 80, 0.0108609846f},
    {-1, 0, -1, -1, 0.0f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {9, 0, 83, 84, 0.0830942335f},
    {-1, 0, -1, -1, 0.0f},
    {12, 1, 85, 86, 0.0406475678f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {7, 1, 88, 91, 0.201324775f},
    {12, 1, 89, 90, 0.0231260621f},
    {-1, 0, -1, -1, 0.0f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {3, 0, 93, 94, 0.107441602f},
    {-1, 0, -1, -1, 0.0f},
    {0, 1, 95, 96, 0.349636526f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {0, 2, 98, 101, 0.348517634f},
    {12, 1, 99, 100, 0.0231260621f},
    {-1, 0, -1, -1, 0.0f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {3, 0, 103, 104, 0.104110543f},
    {-1, 0, -1, -1, 0.0f},
    {6, 1, 105, 106, 0.275792337f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {11, 1, 108, 109, 0.0724565121f},
    {-1, 0, -1, -1, 0.0f},
    {7, 1, 110, 111, 0.201324775f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {12, 0, 113, 114, 0.0229273018f},
    {-1, 0, -1, -1, 0.0f},
    {13, 1, 115, 116, 0.0302301218f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {14, 2, 118, 121, 0.0163625654f},
    {6, 1, 119, 120, 0.155312752f},
    {-1, 0, -1, -1, 0.0f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {12, 2, 123, 126, 0.0406475678f},
    {15, 1, 124, 125, 0.0124601257f},
    {-1, 0, -1, -1, 0.0f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {2, 1, 128, 131, 0.142476281f},
    {11, 1, 129, 130, 0.0731023123f},
    {-1, 0, -1, -1, 0.0f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {10, 2, 133, 136, 0.0919628938f},
    {12, 1, 134, 135, 0.0229273018f},
    {-1, 0, -1, -1, 0.0f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {2, 0, 138, 139, 0.0819943654f},
    {-1, 0, -1, -1, 0.0f},
    {11, 1, 140, 141, 0.128003778f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {12, 1, 143, 146, 0.0408094552f},
    {15, 1, 144, 145, 0.0122404197f},
    {-1, 0, -1, -1, 0.0f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {11, 0, 148, 149, 0.0731023123f},
    {-1, 0, -1, -1, 0.0f},
    {6, 2, 150, 151, 0.273523038f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {10, 0, 153, 154, 0.0518011469f},
    {-1, 0, -1, -1, 0.0f},
    {1, 1, 155, 156, 0.257743155f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {11, 1, 158, 159, 0.0724565121f},
    {-1, 0, -1, -1, 0.0f},
    {7, 1, 160, 161, 0.201782108f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {9, 2, 163, 166, 0.14720083f},
    {16, 1, 164, 165, 0.00759929997f},
    {-1, 0, -1, -1, 0.0f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {11, 1, 168, 171, 0.129199744f},
    {16, 1, 169, 170, 0.00783830047f},
    {-1, 0, -1, -1, 0.0f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {6, 2, 173, 176, 0.273523038f},
    {8, 0, 174, 175, 0.0614725019f},
    {-1, 0, -1, -1, 0.0f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {8, 1, 178, 181, 0.110012287f},
    {1, 1, 179, 180, 0.146328621f},
    {-1, 0, -1, -1, 0.0f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {12, 2, 183, 186, 0.0406475678f},
    {12, 0, 184, 185, 0.0229273018f},
    {-1, 0, -1, -1, 0.0f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {12, 2, 188, 191, 0.0405603051f},
    {16, 1, 189, 190, 0.00786860788f},
    {-1, 0, -1, -1, 0.0f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {14, 1, 193, 194, 0.00907517695f},
    {-1, 0, -1, -1, 0.0f},
    {12, 1, 195, 196, 0.0409211287f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {2, 2, 198, 201, 0.141352192f},
    {17, 0, 199, 200, 0.0108609846f},
    {-1, 0, -1, -1, 0.0f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {13, 1, 203, 206, 0.0302925469f},
    {17, 1, 204, 205, 0.0108609846f},
    {-1, 0, -1, -1, 0.0f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {17, 2, 208, 211, 0.0190727752f},
    {0, 0, 209, 210, 0.198013487f},
    {-1, 0, -1, -1, 0.0f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {9, 2, 213, 216, 0.147509343f},
    {1, 0, 214, 215, 0.144468836f},
    {-1, 0, -1, -1, 0.0f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {15, 0, 218, 219, 0.0122404197f},
    {-1, 0, -1, -1, 0.0f},
    {13, 1, 220, 221, 0.030078832f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {1, 0, 223, 224, 0.144632938f},
    {-1, 0, -1, -1, 0.0f},
    {13, 2, 225, 226, 0.030078832f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {0, 2, 228, 231, 0.35071536f},
    {3, 0, 229, 230, 0.103755785f},
    {-1, 0, -1, -1, 0.0f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {10, 0, 233, 234, 0.0515112369f},
    {-1, 0, -1, -1, 0.0f},
    {14, 2, 235, 236, 0.0161762893f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
    {0, 0, 238, 239, 0.198013487f},
    {-1, 0, -1, -1, 0.0f},
    {10, 2, 240, 241, 0.0919628938f},
    {-1, 1, -1, -1, 0.0f},
    {-1, 2, -1, -1, 0.0f},
};

static inline uint8_t nostra_rf_predict(const float* features, float* vote_fraction = nullptr) {
    uint16_t votes[NOSTRA_RF_CLASS_COUNT] = {0, 0, 0};
    for (uint16_t tree = 0; tree < NOSTRA_RF_TREE_COUNT; ++tree) {
        uint16_t node_index = NOSTRA_RF_TREE_OFFSETS[tree];
        const uint16_t end = NOSTRA_RF_TREE_OFFSETS[tree + 1];
        while (node_index < end && NOSTRA_RF_NODES[node_index].feature >= 0) {
            const NostraRfNode& node = NOSTRA_RF_NODES[node_index];
            node_index = features[static_cast<uint8_t>(node.feature)] <= node.threshold ?
                         static_cast<uint16_t>(node.left) : static_cast<uint16_t>(node.right);
        }
        if (node_index < end) ++votes[static_cast<uint8_t>(NOSTRA_RF_NODES[node_index].label)];
    }
    uint8_t best = 0;
    for (uint8_t c = 1; c < NOSTRA_RF_CLASS_COUNT; ++c) if (votes[c] > votes[best]) best = c;
    if (vote_fraction) for (uint8_t c = 0; c < NOSTRA_RF_CLASS_COUNT; ++c)
        vote_fraction[c] = static_cast<float>(votes[c]) / NOSTRA_RF_TREE_COUNT;
    return best;
}
// =====================================================

// Configure locally before upload. Do not commit real credentials/secrets.
const char* WIFI_SSID = "mosaico";
const char* WIFI_PASS = "mosaico12";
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
    } else {
      // The terminal is the session owner: a new /start (e.g. Stop then Start
      // mid-cycle) restarts the cycle instead of failing with 409 busy.
      const bool restarted = phase != IDLE;
      resetSession();
      sendResponse(client, 200, "OK", restarted
        ? "{\"ok\":true,\"message\":\"virtual session restarted\",\"is_dummy\":true}"
        : "{\"ok\":true,\"message\":\"virtual session started\",\"is_dummy\":true}");
    }
  } else {
    sendResponse(client, 404, "Not Found", "{\"ok\":false,\"error\":\"not_found\"}");
  }
  delay(1);
  client.stop();
}

const unsigned long WIFI_RETRY_MS = 10000;
unsigned long lastWifiAttempt = 0;
bool serverStarted = false;

// Non-blocking Wi-Fi supervision: retries every 10 s if the link drops (or
// never came up at boot) and (re)starts the HTTP server once connected.
void maintainWifi() {
  if (WiFi.status() == WL_CONNECTED) {
    if (!serverStarted) {
      httpServer.begin();
      serverStarted = true;
      Serial.print("HTTP server: http://"); Serial.println(WiFi.localIP());
      Serial.println("GET /health, GET /status, POST /start (X-Secret header)");
    }
    return;
  }
  if (serverStarted) {
    Serial.println("Wi-Fi lost; reconnecting...");
    serverStarted = false;
  }
  if (lastWifiAttempt == 0 || millis() - lastWifiAttempt >= WIFI_RETRY_MS) {
    lastWifiAttempt = millis();
    Serial.print("Wi-Fi retry: SSID=\""); Serial.print(WIFI_SSID);
    Serial.print("\" status="); Serial.println(WiFi.status());
    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_PASS);
  }
}

void setup() {
  Serial.begin(115200);
  randomSeed(analogRead(A1));
  Serial.println("NOSTRA virtual breath e-nose PoC (synthetic data only)");
  if (strcmp(WIFI_SSID, "CHANGE_ME") == 0 || strcmp(WIFI_PASS, "CHANGE_ME") == 0) {
    Serial.println("Set local Wi-Fi values in this sketch before connecting.");
    while (true) delay(1000);
  }
  Serial.print("Firmware Wi-Fi module: "); Serial.println(WiFi.firmwareVersion());
  Serial.print("Connecting to SSID \""); Serial.print(WIFI_SSID); Serial.println("\" (2.4 GHz only)...");
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  lastWifiAttempt = millis();
  for (uint8_t i = 0; i < 20 && WiFi.status() != WL_CONNECTED; ++i) delay(500);
  if (WiFi.status() != WL_CONNECTED) Serial.println("Wi-Fi not connected yet; will keep retrying");
  maintainWifi();
}

void loop() {
  maintainWifi();
  if (serverStarted) handleHttp();
  if (phase == IDLE || millis() - lastSampleAt < SAMPLE_MS) return;
  lastSampleAt = millis();
  sampleVirtualArray();
  updateStats();

  const unsigned long elapsed = millis() - phaseAt;
  if (phase == BASELINE && elapsed >= BASELINE_MS) finishBaseline();
  else if (phase == BREATH && elapsed >= BREATH_MS) { phase = RECOVERY; phaseAt = millis(); }
  else if (phase == RECOVERY && elapsed >= RECOVERY_MS) finishSession();
}
