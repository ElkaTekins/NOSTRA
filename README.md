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
5. [How the Device Works & Patient Guidance Flow](#-how-the-device-works--patient-guidance-flow)
6. [Accessing Datasets & Cloud Storage](#-accessing-datasets--cloud-storage)
7. [Model Retraining Pipeline](#-model-retraining-pipeline)
8. [Repository Layout](#-repository-layout)
9. [Safety & Data Provenance Disclaimer](#-safety--data-provenance-disclaimer)

---

## 🌟 Key Features

* **100% Full Edge ML Inference:** A 48-tree Random Forest classifier runs directly on-chip within the microcontroller firmware (< 2.5 ms execution latency). No cloud connectivity is required for breath screening or simulated scenario classification.
* **100% Standalone & Laptop-Free:** Operates completely untethered using standard 5V USB-C / powerbank power and a shared Wi-Fi connection.
* **On-Device Voice over Agora WHIP:** the ESP-Mosaico joins the Agora RTC channel directly over WebRTC (onboard mic with echo cancellation + speaker, Opus 48 kHz); no phone, browser, or relay in the loop.
* **Spoken Intake Questions:** after the breath sample the agent asks sex, age, weight/height, last meal, smoking, family history of diabetes, and pregnancy (women only), then reads the result with that context (BMI, age, fasting, smoking, family history) and says when a blood test is advisable.
* **Trilingual Interactive Conversational AI:** Native English voice guidance with real-time automatic language switching to Bahasa Indonesia and Bahasa Melayu powered by Agora Conversational AI, Deepgram Nova-3 STT, and GPT-4o-mini.
* **Zero-Cost Demo Day Quota Sentinel:** Built-in safeguards enforce a 5-minute session cutoff, 30-second idle disconnect, and an automated 12-minute keep-alive ping to ensure 100% free operation within Agora and Render free tiers throughout extended exhibition events.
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
2. Use the ESP-IDF version this workspace pins: `master` at commit
   `7b9cc1ac79f865983f59bb8ff3ff43eb74ff1dbe` (see `docs/project-init.md` in the
   workspace root). Newer `master` builds fail: the bootloader grows past 0x6000
   bytes and the BSP's prebuilt `bmi270_sensor` library has no v6.3 build.
   ```bash
   git -C "$IDF_PATH" rev-parse HEAD   # must print 7b9cc1ac...
   ```
3. Build and install through the Mosaico CLI from the workspace root. This keeps
   Vibe Mode intact; a raw `idf.py flash` would overwrite it:
   ```bash
   python mosaico.py iris system-update --project projects/nostra
   ```
   Use `system-update` after layout/resource changes (this release changes the UI
   layout); `app-update` is enough for later code-only changes.

---

## 🫁 How the Device Works & Patient Guidance Flow

NOSTRA is made of **three cooperating parts**. The two boards on the table do all the sensing and classification locally; the cloud part only adds the voice assistant and dataset logging.

### Role of each part

| Part | Where it runs | What it does | What it does **not** do |
|---|---|---|---|
| **ESP-Mosaico terminal** | On the table, facing the patient | Shows the 480x480 touch UI (Start / Stop / Repeat), runs the phase countdown (Baseline 10 s → Exhale 8 s → Recovery 12 s), tells the Arduino to start a cycle, reads the result back, displays it, and **joins the Agora channel itself** over duplex WHIP/WebRTC: its onboard mic (with echo cancellation) and speaker carry the whole conversation, with no phone or relay. | Does not sense gas and does not run the ML model. |
| **Arduino UNO R4 WiFi (sensor node)** | Next to the terminal, holding the e-nose intake | Hosts a small HTTP server (`GET /health`, `GET /status`, `POST /start` with `X-Secret`). On `/start` it runs a 30-sample acquisition cycle over 6 gas channels + temperature/humidity, extracts features, and runs the on-chip 48-tree Random Forest. Reports `predicted_class`, `vote_share`, and `quality` in `/status`. | Needs no internet and does not talk to the patient. |
| **Agora Conversational AI (via Render backend)** | Cloud (`agora/src/server.ts` on Render + Agora) | Creates a voice channel for the terminal, then joins an AI agent named **NOSTRA** into it. The terminal pushes each phase change and the final result to the agent (`/api/device/session-event` → `session.think()`), so the agent speaks in step with the screen and in the patient's current language. Pipeline: Deepgram Nova-3 (speech-to-text) → GPT-4o-mini (reasoning, with NOSTRA's safety prompt) → OpenAI TTS (voice "alloy"). It greets the patient, gives spoken breath guidance, asks short **intake questions** after the breath sample (sex, age, weight/height, last meal, smoking, family history of diabetes, pregnancy for women), reads out the result with that context once the terminal reports it, and answers general questions in English, Bahasa Indonesia, or Bahasa Melayu. The backend also signs the device's WHIP credential, enforces quota limits (5-min session, 30-s idle) and logs session CSVs. | Does not classify the breath or change the result; it *reads* what the Arduino reported and only adds context from the intake answers. Never gives a diagnosis, glucose value, diet, or medication advice. |

```
 Patient ──speaks/listens──► ESP-Mosaico ◄──HTTP (local Wi-Fi)──► Arduino UNO R4 + e-nose
                               │  ▲                                (sense + edge ML)
   HTTPS (session API) │  │ WebRTC voice (duplex WHIP, Opus)
                       ▼  ▼
     Render backend ──► Agora RTC channel ◄── Agora Conversational AI
     (WHIP JWT, agent,                        (STT → GPT-4o-mini → TTS)
      quota, CSV log)
```

### Step-by-step: when a patient arrives

| # | Who | What happens | Device / system activity |
|---|---|---|---|
| 1 | Operator | Greets the patient, explains how NOSTRA works and that the result is a **screening indication, not a medical diagnosis**, and asks for consent. Cleans or replaces the mouthpiece. | Terminal shows the home screen. Both boards are already on the same Wi-Fi. |
| 2 | Patient | Taps **Start Screening** on the terminal. | Terminal sends `POST /start` to the Arduino and starts the countdown. On a background task (the screen never freezes) it calls `/api/device/session-prepare`, joins the Agora channel over WHIP with the returned credential, then `/api/device/session-start` launches the agent, which greets the patient through the Mosaico speaker. |
| 3 | Patient | **Baseline, 10 s:** sits still and does **not** blow into the intake. | Arduino samples clean room air as the reference. Terminal sends event `baseline`; the agent explains this phase. |
| 4 | Patient | **Exhale, 8 s:** brings mouth close to the intake and exhales gently and steadily. | Arduino captures the breath VOC response on all 6 channels. Event `breath`: the agent tells the patient to exhale now. |
| 5 | Patient ↔ AI | **Recovery, ~12 s:** waits and starts answering the intake questions. | Chamber flushes; Arduino extracts features and runs the Random Forest (< 2.5 ms). Event `recovery`: the agent says the breath is being analyzed and starts the intake questions, one at a time (all skippable): sex, age, weight and height, hours since the last meal, smoking/vaping, parent or sibling with diabetes, and, for women only, pregnancy. |
| 6 | Terminal | Shows the result. | Screen shows *ANALYZING* while a background task polls `GET /status` until the Arduino is back to `IDLE` (up to ~4 s), so it only accepts **this** cycle's result, then shows the class (e.g. `NORMAL`) and sends event `result` to the agent. The agent finishes any remaining intake questions first, then reads the result with context: BMI (Asian cut-offs 23 / 27.5), age ≥ 35, fasting or a recent meal (fasting raises breath acetone), smoking (less reliable reading), family history, and pregnancy (recommend an oral glucose tolerance test). It recommends a fasting glucose or HbA1c test when the pattern is Prediabetes/Diabetes or there are two or more risk factors. The breath class itself is never changed. If there is no fresh result, the screen shows `NO RESULT` and the agent suggests Repeat Screening. |
| 7 | Patient ↔ AI | Optional Q&A by voice. | Agora agent answers under its safety rules. Each voice session is capped at 5 minutes; if the agent has ended, the terminal opens a fresh one on the next Start/Repeat. |
| 8 | Operator | Explains that the result has no diagnostic meaning and recommends a real check-up at a clinic if the patient has health concerns. Taps **Stop** (back to home) or **Repeat Screening**. | Voice session ends (`/api/device/session-stop`); the session CSV is saved to GitHub/Supabase/memory if configured. |

```mermaid
flowchart TD
    A[Operator explains demo and gets consent] --> B[Patient taps Start Screening]
    B --> C[Terminal: POST /start to Arduino]
    B --> D[Terminal: prepare + start Agora voice session]
    D --> D2[NOSTRA agent greets patient]
    C --> E[Baseline 10 s - stay still]
    E --> F[Exhale 8 s - breathe gently into intake]
    F --> G[Recovery ~12 s - chamber resets]
    G --> H[Arduino extracts features + runs Random Forest]
    G --> Q[Agent asks intake questions: sex, age, weight/height, last meal, smoking, family history, pregnancy]
    H --> I[Terminal polls GET /status and shows result]
    I --> R[Agent reads result with intake context]
    Q --> R
    R --> J[Optional trilingual voice Q&A]
    J --> K[Operator explains limits, taps Stop or Repeat]
    K --> L[Voice session closed, CSV logged]
```

### Example conversations (full session, start to finish)

The agent always opens in English and switches automatically when the patient speaks Bahasa Indonesia or Bahasa Melayu. The wording below is illustrative; real replies are generated live by GPT-4o-mini under the NOSTRA prompt. Times are measured from the moment **Start Screening** is tapped.

#### Session A: English

| Time | Screen | Conversation |
|---|---|---|
| before start | Home | **Operator:** Hi! This is NOSTRA, a research prototype that looks at breath patterns. It gives a screening indication, not a medical diagnosis. Would you like to try? · **Patient:** Sure. · **Operator:** Please tap *Start Screening*. |
| 0:00 | Baseline 10 s | **NOSTRA:** Hello, I am NOSTRA. Your screening session is ready. You may speak to me in English, Bahasa Indonesia, or Bahasa Melayu. How can I help you? |
| 0:03 | Baseline | **Patient:** What should I do now? <br>**NOSTRA:** We are measuring baseline room air for 10 seconds. Please relax and do not blow into the intake yet. |
| 0:10 | Exhale 8 s | **NOSTRA:** Now, please bring your mouth close to the intake mouthpiece and exhale steadily for 8 seconds. |
| 0:12 | Exhale | **Patient:** Like this? Do I blow hard? <br>**NOSTRA:** No need to blow hard. Just a gentle, steady breath out is perfect. |
| 0:18 | Recovery ~12 s | **NOSTRA:** Great job! Your breath is being analyzed. Meanwhile, a few quick questions; you can skip any of them. Are you male or female? · **Patient:** Male. |
| 0:24 | Recovery | **NOSTRA:** How old are you? · **Patient:** 42. · **NOSTRA:** What are your weight and height? · **Patient:** 80 kg, 170 cm. |
| 0:34 | Result | **NOSTRA:** The result is ready; two more questions first. When did you last eat? · **Patient:** About 3 hours ago. · **NOSTRA:** Do you smoke or vape? · **Patient:** No. · **NOSTRA:** Does a parent or sibling have diabetes? · **Patient:** My father does. |
| 0:55 | Result | **NOSTRA:** Thank you. Your breath shows a **Prediabetes** pattern. Your BMI is about 27.7, which is in the obese range for Asian adults, you are over 35, and your father has diabetes, so I recommend a fasting glucose or HbA1c blood test at a clinic. This is a screening indication, not a diagnosis. Feel free to ask me anything. |
| 0:35 | Result | **Patient:** Prediabetes? Does that mean I'm getting diabetes? <br>**NOSTRA:** Not necessarily. This is a breath-pattern screening indication, not a medical diagnosis, so it can't tell you whether you have diabetes. |
| 0:50 | Result | **Patient:** Then how does it actually work? <br>**NOSTRA:** NOSTRA is an electronic nose. Six gas sensors read the pattern of organic compounds in breath, such as acetone, which research links to how the body burns fat when glucose use is impaired. A small machine-learning model on the sensor board classifies that pattern in a few milliseconds, without the cloud. |
| 1:10 | Result | **Patient:** If I want to really check my diabetes, what should I do? <br>**NOSTRA:** Please see a qualified healthcare professional. A doctor or clinic can do proper tests such as fasting blood glucose or HbA1c and explain the results to you. |
| 1:25 | Result | **Patient:** Should I eat less sugar from now on? <br>**NOSTRA:** I'm not able to give diet or medication advice. A doctor or dietitian is the right person to guide you based on your real test results. |
| 1:40 | Result | **Patient:** Okay, thank you. That's all. <br>**NOSTRA:** You're welcome, and thank you for trying NOSTRA. Take care! |
| 1:45 | Home | **Operator:** taps **Stop**. The voice session closes and the session CSV is logged. *(If nobody speaks for 30 s, the agent disconnects on its own; every session is cut off at 5 minutes.)* |

#### Session B: Bahasa Indonesia (automatic language switch)

| Waktu | Layar | Percakapan |
|---|---|---|
| sebelum mulai | Home | **Operator:** Halo, ini NOSTRA, prototipe riset yang membaca pola napas. Hasilnya berupa indikasi skrining, bukan diagnosis medis. Mau coba? · **Pasien:** Boleh. · **Operator:** Silakan tekan *Start Screening*. |
| 0:00 | Baseline 10 dtk | **NOSTRA:** Hello, I am NOSTRA. Your screening session is ready. You may speak to me in English, Bahasa Indonesia, or Bahasa Melayu. How can I help you? |
| 0:04 | Baseline | **Pasien:** Pakai bahasa Indonesia bisa? Saya harus ngapain? <br>**NOSTRA:** Tentu bisa! Sekarang kami sedang mengukur udara ruangan sebagai acuan selama 10 detik. Silakan rileks dan jangan meniup ke lubang sensor dulu ya. |
| 0:10 | Exhale 8 dtk | **NOSTRA:** Sekarang dekatkan mulut ke mouthpiece, lalu hembuskan napas perlahan dan stabil selama 8 detik. |
| 0:18 | Recovery ~12 dtk | **NOSTRA:** Bagus sekali! Ruang sensor sedang dibersihkan dan AI kami sedang menganalisis pola napas Anda. Mohon tunggu sebentar. |
| 0:30 | Hasil | **NOSTRA:** Hasil Anda sudah tampil di layar: pola napas **Normal**. Silakan tanya kalau ada yang ingin diketahui. |
| 0:35 | Hasil | **Pasien:** Berarti saya sehat, nggak diabetes? <br>**NOSTRA:** Hasil ini adalah indikasi skrining dari pola napas, bukan diagnosis. Untuk memastikan kondisi Anda, tetap perlu pemeriksaan oleh tenaga kesehatan. |
| 0:50 | Hasil | **Pasien:** Kenapa napas bisa dipakai untuk cek diabetes? <br>**NOSTRA:** Saat tubuh kesulitan memakai glukosa, tubuh membakar lemak dan menghasilkan senyawa keton, salah satunya aseton, yang keluar lewat napas. NOSTRA memakai enam sensor gas untuk mengenali pola senyawa tersebut, lalu model AI kecil di papan sensor mengklasifikasikannya langsung tanpa internet. |
| 1:10 | Hasil | **Pasien:** Orang tua saya punya diabetes. Saya perlu periksa? <br>**NOSTRA:** Riwayat keluarga memang hal yang baik untuk didiskusikan dengan tenaga kesehatan. Saya sarankan Anda periksa ke dokter atau puskesmas. Mereka bisa melakukan tes gula darah puasa atau HbA1c dan menjelaskan hasilnya. |
| 1:30 | Hasil | **Pasien:** Ada obat atau diet yang harus saya mulai? <br>**NOSTRA:** Maaf, saya tidak bisa memberi saran obat atau diet. Dokter atau ahli gizi yang paling tepat untuk itu, berdasarkan hasil pemeriksaan Anda. |
| 1:45 | Hasil | **Pasien:** Oke, terima kasih ya. <br>**NOSTRA:** Sama-sama! Terima kasih sudah mencoba NOSTRA. Semoga sehat selalu. |
| 1:50 | Home | **Operator:** menekan **Stop**. Sesi suara ditutup dan data sesi (CSV) tersimpan. Untuk peserta berikutnya, ganti atau bersihkan mouthpiece dulu. |

#### Short excerpt: Bahasa Melayu

> **Pesakit:** Boleh saya cuba sekali lagi?<br>
> **NOSTRA:** Boleh! Sila tekan butang *Repeat Screening* pada skrin. Duduk diam semasa fasa asas 10 saat, kemudian hembus nafas perlahan-lahan ke dalam salur masuk selama 8 saat.<br>
> **Pesakit:** Adakah alat ini mengambil darah?<br>
> **NOSTRA:** Tidak, NOSTRA tidak invasif. Ia hanya menganalisis nafas anda. Untuk pemeriksaan diabetes sebenar, sila berjumpa doktor atau klinik kesihatan.

> **Timing:** the lines at 0:00, 0:10, 0:18 and 0:30 are triggered by the terminal's phase and result events, so they follow the on-screen countdown. Expect about 1–2 s of speech latency. On the very first session after power-up, Render's free tier may need extra seconds to wake up, so warm it up with `/health` before the demo.

### What happens to the data

The Arduino produces the cycle result locally; the terminal reads it from `/status` after the timed flow. Voice assistance and cloud dataset logging need internet and the Render backend; without them the local screen flow and edge result still work. The backend saves the session record and CSV when the terminal reports the result of the cycle. Results are screening indications only and must not be read as a diagnosis or treatment recommendation.

> **How sync works:**
> - **Nothing blocks the screen.** GSP timer callbacks run on the render task, so all network calls run on two worker tasks: `app_sensor` (Arduino, local Wi-Fi) and `app_rtc` (backend, HTTPS). An unreachable Arduino or a sleeping Render instance never freezes the countdown.
> - **Screen ↔ Arduino:** both start on the same tap and use the same phase lengths (10 s / 8 s / 12 s; the screen allows 13 s for recovery). Every Start begins a new *cycle generation*: results are accepted only for the current generation and only once the Arduino reports `IDLE` after a successful `/start`, so an older cycle can never be shown. A `/start` during a running cycle restarts it.
> - **On-device voice (no phone or relay):** the Mosaico joins the Agora RTC channel itself over duplex WHIP/WebRTC (`components/app_voice`). `session-prepare` returns a WHIP URL and a JWT signed by the backend with the App Certificate (which never leaves the server); the terminal joins, waits for the media path, then `session-start` launches the agent with `enableStringUid` listening to the terminal's string UID. Audio: ES8311 mic + DAC reference at 48 kHz → ESP-SR AEC → Opus 48 kHz mono uplink; Opus downlink → ES8311 speaker. Pipeline and signaling are adapted from the Mosaico MyBot demo and `coin0/esp-webrtc-solution` (`dev/agora-demo`, `b57d626`); the BSP's `no_dac_ref` is set to `false` so AEC gets its reference, and `av_render`'s `esp_codec_dev` requirement is set to `~1.6` (both workspace-local patches, as in the MyBot bootstrap) so the BSP keeps its 1.x codec API.
> - **Screen ↔ voice agent:** phase changes and the result are sent in order to `/api/device/session-event`, which injects them with `session.think()`. The greeting covers the first baseline. Phase prompts older than 4 s (e.g. queued behind a slow connect) are dropped instead of being spoken late; results are always delivered. If the agent has ended (5-min cap, idle timeout), the backend answers 410 and the terminal opens a fresh session next time.
> - **No sensor dependency in the cloud:** the backend never calls the Arduino (Render cannot reach its LAN IP); results always come from the terminal. One live agent per device: a new session stops any orphan.
> - **Offline:** without internet the full screening flow and the edge result still work; only voice and cloud logging are skipped.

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
