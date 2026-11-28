# NOSTRA — Intelligent Non-Invasive Breath E-Nose System

[![TypeScript](https://img.shields.io/badge/TypeScript-5.8-blue.svg)](agora/tsconfig.json)
[![ESP-IDF](https://img.shields.io/badge/ESP--IDF-%3E%3Dv6.2-red.svg)](docs/architecture.md)
[![Machine Learning](https://img.shields.io/badge/ML-Random%20Forest%20Edge-green.svg)](tools/ml/)
[![Agora Voice AI](https://img.shields.io/badge/Voice%20AI-Trilingual%20(EN%2FID%2FMY)-orange.svg)](agora/)
[![License](https://img.shields.io/badge/License-Apache%202.0-lightgrey.svg)](../../LICENSE)

NOSTRA is a next-generation **Full-Edge Non-Invasive Breath Screening and Interactive Voice Assistant** device. It pairs an on-chip Random Forest machine learning classifier running on edge microcontrollers with a trilingual conversational AI voice agent (English, Bahasa Indonesia, Bahasa Melayu) in a fully standalone, laptop-free hardware package.

---

## 🌍 Problem Statement & Clinical Motivation

> *"What if checking for diabetes were as easy as breathing?"*

According to the official **National Health and Morbidity Survey (NHMS) 2023** released by Malaysia's Ministry of Health (KKM) and the [International Diabetes Federation (IDF) Diabetes Atlas for Malaysia](https://diabetesatlas.org/data-by-location/country/malaysia/):

* **High Adult Prevalence (15.6% – 21.1%):** 
  * National health surveillance (NHMS 2023) records **15.6%** (~1 in 6 Malaysian adults living with diabetes).
  * Global age-standardized estimates by the **IDF Diabetes Atlas** place Malaysian adult prevalence even higher at **21.1%** (~4.75 million adults), marking Malaysia as having one of the highest diabetes rates in Southeast Asia.
* **The Silent Epidemic (Up to 50.4% Undiagnosed):** 
  * Nationally, nearly **4 in 10** adults are completely unaware of their condition.
  * The **IDF Atlas estimates that 50.4% (half of all cases)** remain entirely undiagnosed.
  * Alarmingly, among young adults aged 18 to 29, **over 80%** of those with diabetes do not know they have it.
* **Economic & Human Cost:** 
  * Direct healthcare expenditure reaches **~RM4.38 billion annually**, with IDF estimating an annual direct cost of **~USD 2,179 (~RM 10,200+) per person** living with diabetes.
  * By the time classic symptoms or clinical complications trigger a doctor visit, irreversible microvascular damage to the retina (diabetic retinopathy), kidneys (nephropathy), and cardiovascular system has often already started.
* **Healthcare Reach & Screening Bottlenecks:** 
  * Proactive government schemes such as *PeKa B40* cover 6.74 million eligible citizens, yet **only ~2.1 million have utilized it since 2019** — leaving over 4.6 million high-risk individuals unscreened.
  * **Elderly Population Barrier:** Malaysia officially transitions into an ageing nation by 2030 (population aged $\ge 60$ exceeding 15%).
  * **Geographic Inequality:** Rural communities in Sabah and Sarawak face remote clinic distances, limited internet infrastructure, and periodic suspensions of critical outreach like the Flying Doctor Service.
  * **Invasive Friction:** Current gold standards mandate painful finger-pricks, blood draws, recurring test-strip expenses, trained clinical phlebotomists, and travel to physical healthcare facilities.

### The Science: Breath Acetone Biomarkers
When cellular glucose uptake is impaired due to insulin deficiency or resistance, the human body metabolizes fats, yielding ketone bodies. **Acetone** evaporates readily into alveolar breath:
* **Healthy Individuals:** $\sim 300\text{ -- }900\text{ ppb}$ exhaled breath acetone.
* **Diabetic / Impaired Metabolism:** Frequently exceeds $1,800\text{ ppb}$.

Rather than relying on a fragile single-gas sensor, **NOSTRA** samples the complete cross-reactive VOC pattern via a 6-channel metal oxide semiconductor (MOS) sensor array, functioning as an electronic nose (*e-nose*) that recognizes metabolic breath signatures instantly on edge silicon.

---

## 📑 Table of Contents
1. [Problem Statement & Clinical Motivation](#-problem-statement--clinical-motivation)
2. [Key Features](#-key-features)
3. [Hardware Setup & Bill of Materials](#-hardware-setup--bill-of-materials)
4. [Quick Start: Step-by-Step Deployment](#-quick-start-step-by-step-deployment)
   - [Step 1: Deploy Cloud Backend (Render.com)](#step-1-deploy-cloud-backend-rendercom)
   - [Step 2: Flash Arduino Sensor & Edge ML Node](#step-2-flash-arduino-sensor--edge-ml-node)
   - [Step 3: Build & Flash ESP-Mosaico Terminal](#step-3-build--flash-esp-mosaico-terminal)
5. [Laptop-Free Demo Day Operation](#-laptop-free-demo-day-operation)
6. [How the Device Works & Patient Guidance Flow](#-how-the-device-works--patient-guidance-flow)
7. [Accessing Datasets & Cloud Storage](#-accessing-datasets--cloud-storage)
8. [Model Retraining Pipeline](#-model-retraining-pipeline)
9. [Repository Layout](#-repository-layout)
10. [Safety & Data Provenance Disclaimer](#-safety--data-provenance-disclaimer)

---

## 🌟 Key Features

* **100% Full Edge ML Inference:** A 48-tree Random Forest classifier runs directly on-chip within the microcontroller firmware (< 2.5 ms execution latency). No cloud connectivity is required for breath screening or simulated scenario classification.
* **100% Standalone & Laptop-Free:** Operates completely untethered using standard 5V USB-C / powerbank power and a shared Wi-Fi connection.
* **Trilingual Interactive Conversational AI:** Native English voice guidance with real-time automatic language switching to Bahasa Indonesia and Bahasa Melayu powered by Agora Conversational AI, Deepgram Nova-3 STT, and GPT-4o-mini.
* **Zero-Cost Demo Day Quota Sentinel:** Built-in safeguards enforce a 3-minute session cutoff, 30-second idle disconnect, and an automated 12-minute keep-alive ping to ensure 100% free operation within Agora and Render free tiers throughout extended exhibition events.
* **Automated Cloud Dataset Persistence:** Every completed breath screening session automatically formats a 30-sample 17-column CSV dataset and syncs it to GitHub, Supabase, or in-memory stores in the background.

---

## 🛠 Hardware Setup & Bill of Materials

```
                     ┌──────────────────────────────────────────────┐
                     │          NOSTRA Physical Hardware            │
                     │                                              │
                     │   ┌──────────────────┐   ┌────────────────┐  │
                     │   │   ESP-Mosaico    │   │ Arduino UNO R4 │  │
                     │   │ Terminal Board   │   │ WiFi Sensor    │  │
                     │   │ (LCD/Mic/Speaker)│   │ (Gas Array+ML) │  │
                     │   └────────┬─────────┘   └────────┬───────┘  │
                     └────────────┼──────────────────────┼──────────┘
                                  │                      │
                             USB-C Power            USB-C Power
                                  │                      │
                     ┌────────────┴──────────────────────┴──────────┐
                     │   Power Bank / 5V USB Wall Charger Supply    │
                     └──────────────────────────────────────────────┘
```

| Component | Role | Specifications / Model |
|---|---|---|
| **ESP-Mosaico** | Interactive Terminal | ESP32-S31 Dual-Core, 480x480 CO5300 QSPI LCD, I2S Audio Codec, Speaker, Microphone |
| **Arduino UNO R4 WiFi** | Sensor Node & Edge ML | Renesas RA4M1 (Arm Cortex-M4 @ 48 MHz) + ESP32-S3 Wi-Fi |
| **E-Nose Gas Array** | Breath VOC Sensing | 6 Channels: MQ-138, TGS-822, MQ-3, TGS-2602, TGS-2620, MQ-135 |
| **Environmental Sensor**| Climate Compensation | SHT31 or DHT22 (Temperature & Relative Humidity) |
| **Power Supply** | Portable Operation | Any standard 5V / 2A+ Power Bank with dual USB outputs |

---

## 🚀 Quick Start: Step-by-Step Deployment

### Step 1: Deploy Cloud Backend (Render.com)

The backend service lives in [`agora/`](agora/) and acts as the secure control plane for conversational voice sessions and dataset logging.

1. Create a free account at [Render.com](https://render.com/).
2. Click **New +** ➔ **Web Service** and connect your GitHub repository.
3. Configure the service settings:
   * **Root Directory:** `esp-mosaico-vibe/projects/nostra/agora`
   * **Environment:** `Node`
   * **Build Command:** `npm install`
   * **Start Command:** `npm start`
   * **Plan:** `Free`
4. Set the following **Environment Variables** in the Render dashboard:
   ```env
   AGORA_APP_ID=your_agora_app_id
   AGORA_APP_CERTIFICATE=your_agora_app_certificate
   DEVICE_API_KEY=device-key-local-demo
   NOSTRA_SENSOR_URL=http://192.168.4.1
   NOSTRA_SENSOR_SECRET=nostra-sensor-secret-demo
   AGORA_AREA=US
   AGORA_LANGUAGE=en-US
   NOSTRA_STT_LANGUAGE=en
   NOSTRA_MAX_SESSION_MS=180000
   NOSTRA_IDLE_TIMEOUT=30
   
   # Optional: Automatic dataset sync directly into your GitHub repo
   GITHUB_TOKEN=ghp_yourPersonalAccessTokenWithRepoScope
   GITHUB_REPO=your_username/your_repository
   GITHUB_BRANCH=main
   ```
5. Click **Deploy Web Service**. Render will assign a public URL (e.g., `https://nostra-backend.onrender.com`).
6. Test service health: Open `https://<your-render-url>/health` in your browser. It should respond with `{"ok":true,"service":"nostra-agora-agent"}`.

---

### Step 2: Flash Arduino Sensor & Edge ML Node

The Arduino firmware contains the complete 30-second acquisition cycle and the on-chip Random Forest classifier.

1. Open [`tools/arduino/nostra_virtual_enose.ino`](tools/arduino/nostra_virtual_enose.ino) in the **Arduino IDE**.
2. Verify Wi-Fi network settings:
   ```cpp
   const char* WIFI_SSID = "your_wifi_ssid";
   const char* WIFI_PASS = "your_wifi_password";
   const char* HTTP_SECRET = "nostra-sensor-secret-demo";
   ```
3. Connect the Arduino UNO R4 WiFi via USB.
4. Select board: **Arduino UNO R4 WiFi** and the appropriate COM port.
5. Click **Upload**.
6. Open the Serial Monitor (115200 baud). Confirm connection to Wi-Fi and note the local IP address assigned to the board.

---

### Step 3: Build & Flash ESP-Mosaico Terminal

The ESP-Mosaico firmware runs the GSP display, handles touchscreen inputs, and interfaces with the cloud control plane.

1. Open [`main/main.c`](main/main.c) and verify your deployed backend URL:
   ```c
   app_rtc_config_t rtc_cfg = {
       .backend_url = "https://your-render-url.onrender.com", 
       .device_id = "nostra-mosaico-terminal",
       .device_key = "device-key-local-demo",
   };
   app_rtc_init(&rtc_cfg);
   ```
2. Build and flash the firmware using ESP-IDF v6:
   ```bash
   cd projects/nostra
   idf.py build
   idf.py -p COM_PORT flash monitor
   ```

---

## 🎪 Laptop-Free Demo Day Operation

Follow this 3-step operational procedure at your exhibition booth:

1. **Power Up Hardware:**  
   Plug both the Arduino UNO R4 WiFi and ESP-Mosaico boards into your power bank or dual USB charger. Both boards will automatically connect to your designated Wi-Fi.
2. **Warm-Up Cloud Backend:**  
   Open `https://<your-render-url>/health` once on your smartphone to ensure the server container is warm.
3. **Screening Protocol per Visitor (~3 Minutes):**
   * **0:00 – 0:30 (Briefing):** Explain the purpose of NOSTRA verbally to the visitor.
   * **0:30 – 1:30 (Breath Screening):** Touch **Start Screening** on the ESP-Mosaico LCD. The voice assistant will guide the visitor through Baseline (10s), Exhale (8s), and Chamber Recovery (13s). The edge ML result will immediately appear on screen.
   * **1:30 – 2:30 (Trilingual Q&A):** The visitor may ask questions in English, Indonesian, or Malay.
   * **2:30 – 3:00 (Session Completion):** Press **Stop** (or allow the 3-minute hard cutoff to trigger). The session CSV is saved and committed to GitHub/database.

### Real-Time Quota Dashboard
Monitor live usage directly from your smartphone at any time:
```
https://<your-render-url>/api/quota
```
* Displays used minutes, remaining free minutes (out of 300), active connections, and safety indicator (`🟢 Quota healthy` / `🟡 Over 60%` / `⚠️ Over 80%`).

---

## 🫁 How the Device Works & Patient Guidance Flow

NOSTRA combines a terminal for the patient and operator, a sensor node, and optional online voice guidance. The terminal starts a sensor cycle and displays timed instructions. The sensor node samples its channels, extracts features, and runs its on-device classifier; the terminal then requests the reported cycle result. When internet and the voice service are available, the patient can also hear guidance and ask general questions. The screening cycle is designed to finish in about 30 seconds.

```mermaid
flowchart TD
    A[Operator explains the demo and obtains consent] --> B[Patient uses Start Screening on terminal]
    B --> C[Terminal requests a sensor cycle]
    B --> D[Optional voice session connects]
    C --> E[Baseline: 10 seconds<br/>Stay still; do not blow]
    E --> F[Breath: 8 seconds<br/>Exhale gently toward intake]
    F --> G[Recovery: about 12 seconds<br/>Wait while chamber resets]
    G --> H[Sensor node extracts features and runs edge model]
    H --> I[Terminal requests and displays reported result]
    I --> J[Operator explains demo result and limitations]
    J --> K[Stop session or return to start]
    D -. optional .-> E
    I -. if online .-> L[Optional general voice Q&A]
```

### Suggested operator and patient steps

1. **Explain and prepare:** Tell the patient this is a research demonstration using simulated data, not a medical test. Ask whether they are comfortable participating. Keep the sensor intake unobstructed and follow the event operator's hygiene procedure between participants.
2. **Start:** On the home screen, tap **Start Screening**. If the voice service is connected, it may provide spoken prompts; the on-screen instructions and countdown are the primary guide.
3. **Baseline (10 s):** Ask the patient to remain still and not exhale toward the intake while the device records its baseline.
4. **Exhale (8 s):** Ask them to exhale gently and steadily toward the intake, following the screen prompt. Do not ask them to force their breath or hold their breath.
5. **Recovery (about 12 s):** Ask them to wait while the sensor chamber resets and the model finishes processing. The terminal then displays the cycle output, if available.
6. **Finish:** Explain that the displayed class is synthetic/demo output and has no diagnostic meaning. Use **Stop** to end an active voice session and return home, or **Repeat Screening** if the patient wants another demo cycle. End or disconnect the voice session after any general Q&A.

### What happens to the data

The sensor node produces a cycle result locally, and the terminal polls its status endpoint after the timed flow. Online voice assistance and cloud dataset logging require their respective network services and configuration; they are not required to show the local UI flow. A session may end without a sensor result if the node is unavailable. The current UI result is explicitly synthetic, and neither a class label nor a voice response should be interpreted as a diagnosis or treatment recommendation.

> **Implementation note:** The terminal UI's current phases are timed prompts. It starts the Arduino cycle and polls for its result at the end, but does not synchronize each displayed phase transition to the node's live phase. Spoken prompts depend on the optional Agora integration and network availability.

---

## 💾 Accessing Datasets & Cloud Storage

Every completed screening cycle produces a standard 30-row CSV containing 17 columns (sample index, timestamps, phases, scenario labels, scale factor, and 6 gas channels + temperature & humidity).

### Method 1: Automatic GitHub Commits (Recommended)
If `GITHUB_TOKEN` and `GITHUB_REPO` are configured, CSVs are automatically committed into your repository under `projects/nostra/data/cycles/live_training/<sessionId>.csv`.

### Method 2: REST API Endpoints
All endpoints are secured with your pre-shared `X-Device-Key` header:

```bash
# 1. List all recorded sessions (JSON metadata)
curl -H "x-device-key: device-key-local-demo" https://<your-render-url>/api/database/sessions

# 2. List all available training cycle CSV files
curl -H "x-device-key: device-key-local-demo" https://<your-render-url>/api/database/csv

# 3. Download a specific cycle CSV file
curl -H "x-device-key: device-key-local-demo" -O https://<your-render-url>/api/database/csv/session-1732759200.csv

# 4. Download ALL recorded cycles concatenated into a single bulk CSV
curl -H "x-device-key: device-key-local-demo" -O https://<your-render-url>/api/database/csv-bulk
```

---

## 🧠 Model Retraining Pipeline

New cycles gathered during live sessions match the schema of the initial 600-cycle dataset. Retraining the on-chip Random Forest takes seconds:

1. Move newly acquired CSV files into the training directory:
   ```bash
   cp live_cycles/*.csv data/cycles/normal_simulated/
   ```
2. Run the retraining and model export script:
   ```bash
   python tools/ml/train_virtual_random_forest.py
   ```
3. The script evaluates CART split scores, produces updated PCA/LDA diagnostic charts in `tools/ml/artifacts/`, and automatically regenerates the bare-metal C++ header file:
   ```
   tools/arduino/nostra_rf_model.h
   ```
4. Re-upload [`tools/arduino/nostra_virtual_enose.ino`](tools/arduino/nostra_virtual_enose.ino) to update the edge hardware with the newly trained decision boundaries.

---

## 📂 Repository Layout

```
projects/nostra/
├── main/                  # ESP-IDF firmware entry point (main.c, CMakeLists.txt)
├── components/            # Modular firmware components
│   ├── app_hello/         # GSP graphical user interface & LCD scenes
│   ├── app_display/       # Hardware display drivers & backlight controls
│   ├── app_config/        # NVS-backed Wi-Fi loader and connection manager
│   ├── app_rtc/           # Agora RTC control plane client
│   └── app_sensor/        # REST client communicating with the Arduino node
├── agora/                 # Node.js 20+ Agora Agents SDK control service
│   ├── src/server.ts      # Cloud backend, API routes, quota guard & CSV engine
│   ├── Dockerfile         # Multi-stage production container specification
│   └── render.yaml        # 1-click infrastructure-as-code deployment blueprint
├── tools/
│   ├── arduino/           # Arduino UNO R4 WiFi sketch & nostra_rf_model.h
│   └── ml/                # Random Forest training script & artifacts
├── data/
│   └── cycles/            # 600 baseline synthetic training cycles
└── docs/
    ├── architecture.md    # Comprehensive system architecture & data flows
    └── hackathon/         # Sensor selection & array research documentation
```

---

## ⚠️ Safety & Data Provenance Disclaimer

> **IMPORTANT MEDICAL NOTICE:**  
> NOSTRA is a research demonstration and proof-of-concept prototype. All sensor profiles, cycle data, and scenario classes (`Normal_Simulated`, `Prediabetes_Simulated`, `Diabetes_Simulated`) are **strictly synthetic simulated values** designed to evaluate edge inference pipelines and interactive voice UX.  
>  
> This system is **NOT** a certified medical diagnostic device, does **NOT** measure physiological human blood glucose, and must **NEVER** be used as a substitute for professional medical screening, diagnosis, or clinical advice.
