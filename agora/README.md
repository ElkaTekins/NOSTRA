# NOSTRA Agora agent service

Node.js service for starting an Agora voice agent in the RTC channel used by
the NOSTRA ESP-Mosaico client. The ESP-Mosaico device is the audio RTC client;
this service is only the trusted control plane. It does not stream audio.

## What it does

- Proxies `POST /start` and `GET /status` to the local Arduino UNO R4 WiFi
  sensor node.
- Requires the latest completed result to carry `is_synthetic: true`.
- Starts an Agora Agents SDK session in a fresh RTC channel with the simulated
  result in the agent instructions.
- Issues a short-lived RTC publisher token for the device UID. The App
  Certificate stays on this Node.js server.
- Exposes `/health`, sensor control, and start/stop session API routes for the
  ESP-Mosaico client to call over Wi-Fi.

The agent only explains the synthetic class label. It must not describe a
participant as having Normal, Prediabetes, or Diabetes. The random forest
vote share is not a calibrated probability.

## Configure and run

1. Install Node.js 20 or later.
2. Copy `.env.example` to `.env` and fill in the Agora App ID, matching App
   Certificate, long random `DEVICE_API_KEY`, Arduino URL, and Arduino HTTP
   secret. Keep `.env` private.
3. Install and start:

   ```powershell
   npm install
   npm run dev
   ```

The service listens on port `8787` on the host's LAN. The Node host must be
able to reach the Arduino over the same network. In Agora Console, enable the
Conversational AI service for the Agora project. The SDK uses Agora-managed
Deepgram Nova-3, GPT-4o-mini, and OpenAI TTS; availability depends on the
project's Agora service configuration.

## Device API

All `/api/device/*` requests require `X-Device-Key: <DEVICE_API_KEY>`.

| Method and path | Purpose |
| --- | --- |
| `GET /health` | Service health check |
| `GET /api/device/sensor-status` | Read Arduino phase and last result |
| `POST /api/device/sensor-start` | Start the 30-second virtual sensor cycle |
| `POST /api/device/session-prepare` | Get a channel and RTC token for the device |
| `POST /api/device/session-start` | Start the agent after the device has joined RTC |
| `POST /api/device/session-stop` | Stop this device's active agent session |

The sequence is: start the sensor cycle, poll status until it completes, call
session prepare, join Agora RTC from ESP-Mosaico, then call session start. The
service reads the sensor result itself; the device cannot submit or alter a
class label in the agent context.

`POST /api/device/session-prepare` request:

```json
{ "deviceId": "nostra-mosaico-01" }
```

Example session-prepare response:

```json
{
  "appId": "...",
  "channel": "nostra-...",
  "uid": 123456,
  "rtcToken": "...",
  "measurement": {
    "predictedClass": "Prediabetes",
    "isSynthetic": true,
    "quality": "simulated",
    "voteShare": 1,
    "sessionId": "..."
  }
}
```

The ESP-Mosaico RTC client must join `channel` with `appId`, `uid`, and
`rtcToken`, then publish microphone audio and play remote audio. Once the
device reports that RTC join succeeded, call `POST /api/device/session-start`
with `{ "deviceId": "nostra-mosaico-01", "channel": "nostra-..." }` and
start listening for the agent's audio. The response supplies `agentUid` and
`agentId`. On stop, send `{ "deviceId": "nostra-mosaico-01", "agentId": "..." }` to
`POST /api/device/session-stop`, then leave the RTC channel.

## Hardware integration status

This folder supplies the Node.js Agora Agents SDK control plane and a device
API contract. It does not add the embedded RTC media client or calls to this
service to the current NOSTRA ESP-IDF application. The device side must use
Espressif's Agora `agora_demo`/`esp-webrtc-solution` integration for
ESP-Mosaico's microphone, speaker, and full-duplex audio. The normal Agora
Agents Node SDK cannot capture or play audio on the ESP32 itself.

The `rtcToken` returned by this service is a standard Agora RTC token. If the
selected embedded demo uses WHIP-specific authorization, adapt the device
session response to that demo's documented handshake; an RTC token is not a
WHIP JWT.

Do not flash the standalone BotStation MyBot binary as though it were this
NOSTRA application: that sample has its own device-pairing and conversation
flow. Use its audio/RTC implementation only as a hardware reference, or use
the current Espressif Agora demo if its SDK revision matches this workspace.
