# NOSTRA System Architecture

NOSTRA (**Non-Invasive Breath Screening & Edge Intelligence Assistant**) combines full on-device edge machine learning with real-time conversational voice intelligence. It provides non-invasive breath pattern classification, on-device interactive visualization, and bilingual/trilingual conversational AI guidance.

---

## 1. High-Level Architecture Diagram

```mermaid
flowchart TD
    subgraph PhysicalEdge["Physical Edge Hardware (Laptop-Free Operation)"]
        direction TB
        subgraph ArduinoNode["Arduino UNO R4 WiFi (Sensor & Edge ML Engine)"]
            Sensors["6-Channel Virtual/Physical Gas Array<br/>(MQ-138, TGS-822, MQ-3, TGS-2602, TGS-2620, MQ-135)<br/>+ Temperature & Humidity (SHT31/DHT22)"]
            StateMachine["Breath Cycle State Machine<br/>(10s BASELINE ➔ 8s BREATHE ➔ 12s RECOVERY)"]
            FeatureExt["Feature Extraction Pipeline<br/>(20 Normalized Delta & Environmental Features)"]
            RFModel["On-Chip Random Forest Classifier<br/>(48 Decision Trees, 242 Nodes in C++ Flash)"]
            ArduinoServer["Local HTTP REST Server<br/>(:80, /status, /start, /health)"]

            Sensors --> StateMachine --> FeatureExt --> RFModel --> ArduinoServer
        end

        subgraph MosaicoTerminal["ESP-Mosaico Development Terminal"]
            LCD["ESP-LCD Capacitive Touch Display<br/>(Real-Time Visuals, Charts, Results)"]
            AudioIO["Audio Front-End<br/>(On-board Microphone & Speaker Amplifier)"]
            MosaicoApp["NOSTRA Application Controller<br/>(app_hello, app_sensor, app_rtc, app_config)"]

            MosaicoApp --> LCD
            MosaicoApp <--> AudioIO
        end
    end

    subgraph LocalNetwork["Local Wi-Fi / Hotspot LAN"]
        MosaicoApp <== "Direct Local HTTP REST" ==> ArduinoServer
    end

    subgraph CloudControlPlane["Cloud Control Plane (Render.com / Standalone Server)"]
        BackendAPI["NOSTRA Backend Service (Node.js/TypeScript :8787)<br/>agora/src/server.ts"]
        MemoryStore["In-Memory Resilient Session & CSV Cache"]
        KeepAlive["Self-Ping Keep-Alive Worker (12-min intervals)"]
        QuotaGuard["Quota Tracking & Auto-Stop Sentinel (3-min hard cutoff)"]
        CloudStorage[("Cloud Dataset Persistence<br/>GitHub Repo / Supabase / In-Memory")]

        BackendAPI --- MemoryStore
        BackendAPI --- KeepAlive
        BackendAPI --- QuotaGuard
        BackendAPI ==> CloudStorage
    end

    subgraph AgoraVoice["Agora Conversational AI Infrastructure"]
        AgoraRTC["Agora Real-Time Voice Channel (RTC)"]
        STT["Deepgram Nova-3 Speech-to-Text"]
        LLM["OpenAI GPT-4o-mini (Medical Breath Guide Prompt)"]
        TTS["OpenAI Voice Synthesis (Alloy Voice)"]

        AgoraRTC <--> STT --> LLM --> TTS --> AgoraRTC
    end

    MosaicoTerminal <== "HTTPS /api/device/*" ==> BackendAPI
    BackendAPI <== "Agora Agents SDK" ==> AgoraVoice
    MosaicoTerminal <== "Full-Duplex RTC Voice Stream" ==> AgoraRTC

    style PhysicalEdge fill:#f4fbf7,stroke:#27ae60,stroke-width:2px
    style CloudControlPlane fill:#f0f7ff,stroke:#2980b9,stroke-width:2px
    style AgoraVoice fill:#fef9e7,stroke:#f39c12,stroke-width:2px
    style LocalNetwork fill:#ffffff,stroke:#7f8c8d,stroke-width:1px,stroke-dasharray: 5 5
```

---

## 2. Component Specifications

### 2.1 Sensor & Edge ML Node (Arduino UNO R4 WiFi)
* **Processor:** Renesas RA4M1 (Arm Cortex-M4 @ 48 MHz) + ESP32-S3 Wi-Fi coprocessor.
* **Sampling Rate:** 1 Hz continuous acquisition over a deterministic 30-second protocol:
  * **0–9 s:** Baseline environmental baseline stabilization.
  * **10–17 s:** Exhaled breath intake phase (temperature/RH rise, VOC response).
  * **18–29 s:** Chamber recovery and wash-out phase.
* **On-Chip ML Model:** 48 CART decision trees, 242 total nodes, fully compiled as static C++ structures (`nostra_rf_model.h`).
* **Feature Vector (20 Dimensions):**
  * Peak normalized delta response per gas channel (6 features).
  * Mean breath phase delta response per gas channel (6 features).
  * Recovery tail delta per gas channel (6 features).
  * Differential relative humidity ($\Delta \text{RH}$) and temperature ($\Delta \text{T}$).
* **Execution Latency:** $< 2.5 \text{ ms}$ inference time on bare metal.
* **Network Role:** Exposes lightweight HTTP REST endpoints (`GET /health`, `GET /status`, `POST /start`) protected by an `X-Secret` token.

### 2.2 Interactive Terminal Node (ESP-Mosaico)
* **Processor:** Espressif ESP32-S31 Dual-Core Xtensa LX7 with AI Vector Instructions.
* **Display Engine:** Espressif Graphic Stack Platform (GSP) driving an onboard 480x480 CO5300 QSPI LCD display with capacitive touch interface.
* **Audio Hardware:** On-board I2S codec with noise-canceling microphone input and speaker power amplifier.
* **Controller Subsystems:**
  * `app_config`: NVS-backed Wi-Fi credentials loader and RAM-based station stack connector.
  * `app_sensor`: Polls and triggers cycle acquisition from the Arduino over local Wi-Fi with automatic retry mechanisms.
  * `app_rtc`: Initiates voice sessions with the cloud control plane (`session-prepare`, `session-start`, `session-stop`) with explicit memory safety and channel matching.
  * `app_display` & `app_hello`: Manages UI state machines, synchronized countdown timers (10s baseline, 8s breathe, 13s recovery margin), sensor metric graphs, and classification results.

### 2.3 Cloud Control Plane (`agora/src/server.ts`)
* **Framework:** Node.js 20+, TypeScript, Express 5.
* **Responsibilities:**
  * Proxies sensor lifecycle commands and validates payload integrity via Zod schemas.
  * Dynamically spawns Agora Conversational AI Agent sessions with patient-specific contextual prompts.
  * Generates short-lived RTC tokens for device hardware authentication.
  * Enforces **Zero-Cost Demo Day Quota Sentinel**: limits single session durations to 3 minutes and idle timeouts to 30 seconds.
  * Generates 30-sample standard dataset CSV cycles identical to the model training dataset.
  * Dispatches background commits to GitHub repository, Supabase, or webhooks for persistent dataset archiving.
  * Runs a 12-minute keep-alive ping loop to prevent free-tier cloud instances from entering idle sleep.

---

## 3. Communication Protocols & Security

| Interface | Protocol | Encryption / Auth | Payload Format |
|---|---|---|---|
| **ESP-Mosaico ➔ Arduino** | HTTP/1.1 (LAN) | Pre-Shared Key (`X-Secret`) | JSON |
| **ESP-Mosaico ➔ Backend** | HTTPS (WAN) | Timing-Safe API Key (`X-Device-Key`) | JSON |
| **ESP-Mosaico ➔ Agora** | Agora RTC UDP | AES-128 / Dynamic RTC Token | Opus Audio Stream (16 kHz / 48 kHz) |
| **Backend ➔ GitHub API** | HTTPS REST | Bearer PAT (`repo` scope) | Base64 Encoded CSV Data |
| **Backend ➔ Supabase** | HTTPS REST | API Key (`apikey` header) | JSON Relational Payload |

---

## 4. Full Edge Independence & Offline Resilience

The system operates in a decoupled hybrid-edge model:
1. **Full Edge Mode (Zero Internet):**  
   If Wi-Fi or internet connection is lost, the Arduino UNO R4 and ESP-Mosaico communicate over local Ad-Hoc / AP Wi-Fi. Screening, feature calculation, Random Forest inference, and UI rendering execute **100% locally on the microcontrollers**.
2. **Connected AI Voice Mode (With Internet):**  
   When internet access is active, the terminal unlocks interactive conversational voice assistance, trilingual consultations, cloud database logging, and automated GitHub dataset retraining synchronizations.
