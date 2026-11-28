// NOSTRA laptop fallback terminal.
// The laptop replaces the ESP-Mosaico terminal: this local server serves the
// web UI, talks to the Arduino e-nose on the LAN, and relays the Agora session
// calls to the NOSTRA backend (Render). Voice runs in the browser with the
// Agora Web SDK (laptop mic + speaker).
//
//   node server.mjs          then open http://localhost:8790
//
// Needs Node 20+ (built-in fetch). No npm install required.
import http from "node:http";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));
const PORT = Number(process.env.PORT || 8790);
const SENSOR_URL = (process.env.NOSTRA_SENSOR_URL || "http://10.101.176.49").replace(/\/$/, "");
const SENSOR_SECRET = process.env.NOSTRA_SENSOR_SECRET || "nostra-sensor-secret-demo";
const BACKEND_URL = (process.env.NOSTRA_BACKEND_URL || "https://nostra-backend-4xj1.onrender.com").replace(/\/$/, "");
const DEVICE_KEY = process.env.DEVICE_API_KEY || "device-key-local-demo";
const DEVICE_ID = process.env.NOSTRA_DEVICE_ID || "nostra-laptop-terminal";

async function readBody(req) {
  const chunks = [];
  for await (const c of req) chunks.push(c);
  const text = Buffer.concat(chunks).toString("utf8");
  return text ? JSON.parse(text) : {};
}

function send(res, status, body, type = "application/json") {
  res.writeHead(status, { "Content-Type": type, "Cache-Control": "no-store" });
  res.end(type === "application/json" ? JSON.stringify(body) : body);
}

async function relay(res, url, init) {
  try {
    const r = await fetch(url, { ...init, signal: AbortSignal.timeout(init?.timeout ?? 20000) });
    const text = await r.text();
    res.writeHead(r.status, { "Content-Type": "application/json", "Cache-Control": "no-store" });
    res.end(text || "{}");
  } catch (error) {
    send(res, 502, { error: error instanceof Error ? error.message : String(error) });
  }
}

function backend(pathname, body) {
  return [`${BACKEND_URL}${pathname}`, {
    method: "POST",
    headers: { "Content-Type": "application/json", "x-device-key": DEVICE_KEY },
    body: JSON.stringify({ deviceId: DEVICE_ID, ...body }),
    timeout: 60000, // Render free tier can take ~30-60 s to wake
  }];
}

const server = http.createServer(async (req, res) => {
  const url = new URL(req.url, "http://localhost");
  try {
    if (req.method === "GET" && (url.pathname === "/" || url.pathname === "/index.html")) {
      return send(res, 200, fs.readFileSync(path.join(here, "index.html"), "utf8"), "text/html; charset=utf-8");
    }
    if (req.method === "GET" && url.pathname === "/api/config") {
      return send(res, 200, { sensorUrl: SENSOR_URL, backendUrl: BACKEND_URL, deviceId: DEVICE_ID });
    }
    // ── Arduino e-nose (LAN) ─────────────────────────────────────
    if (req.method === "GET" && url.pathname === "/api/sensor/status") {
      return relay(res, `${SENSOR_URL}/status`, { timeout: 4000 });
    }
    if (req.method === "GET" && url.pathname === "/api/sensor/health") {
      return relay(res, `${SENSOR_URL}/health`, { timeout: 4000 });
    }
    if (req.method === "POST" && url.pathname === "/api/sensor/start") {
      return relay(res, `${SENSOR_URL}/start`, { method: "POST", headers: { "X-Secret": SENSOR_SECRET }, timeout: 4000 });
    }
    // ── NOSTRA backend (Agora agent) ─────────────────────────────
    if (req.method === "GET" && url.pathname === "/api/backend/health") {
      return relay(res, `${BACKEND_URL}/health`, { timeout: 60000 });
    }
    if (req.method === "POST" && url.pathname === "/api/session/prepare") {
      return relay(res, ...backend("/api/device/session-prepare", {}));
    }
    if (req.method === "POST" && url.pathname === "/api/session/start") {
      const body = await readBody(req);
      return relay(res, ...backend("/api/device/session-start", { channel: body.channel }));
    }
    if (req.method === "POST" && url.pathname === "/api/session/event") {
      const body = await readBody(req);
      return relay(res, ...backend("/api/device/session-event", body));
    }
    if (req.method === "POST" && url.pathname === "/api/session/stop") {
      const body = await readBody(req);
      return relay(res, ...backend("/api/device/session-stop", { agentId: body.agentId }));
    }
    send(res, 404, { error: "not found" });
  } catch (error) {
    send(res, 500, { error: error instanceof Error ? error.message : String(error) });
  }
});

server.listen(PORT, () => {
  console.log(`NOSTRA laptop terminal: http://localhost:${PORT}`);
  console.log(`  sensor : ${SENSOR_URL}`);
  console.log(`  backend: ${BACKEND_URL}`);
});
