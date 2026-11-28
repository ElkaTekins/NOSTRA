# NOSTRA laptop fallback terminal

Runs the NOSTRA screening flow on a laptop instead of the ESP-Mosaico terminal:
the browser shows the screen, the Arduino e-nose does the edge ML, and the
NOSTRA Agora agent talks through the laptop mic and speaker (Agora Web SDK).

1. Connect the laptop to the same Wi-Fi as the Arduino (`itswifi`).
2. `node server.mjs` (Node 20+, no npm install), then open http://localhost:8790
   (use localhost: browsers only allow the microphone on secure origins).
3. Tap **Start Screening**. Headphones help avoid echo.

Defaults (override with env vars): `NOSTRA_SENSOR_URL=http://10.101.176.49`,
`NOSTRA_BACKEND_URL=https://nostra-backend-4xj1.onrender.com`,
`DEVICE_API_KEY=device-key-local-demo`. The backend must include `rtcToken` in
`/api/device/session-prepare` (commit after a38925a).
