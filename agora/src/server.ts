import "dotenv/config";

import { createHmac, randomInt, randomUUID, timingSafeEqual } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import express, { type Request, type Response, type NextFunction } from "express";
import {
  AgoraClient,
  Agent,
  Area,
  DeepgramSTT,
  ExpiresIn,
  OpenAI,
  OpenAITTS,
  ThinkOnListeningActionInject,
  ThinkOnSpeakingActionInterrupt,
  ThinkOnThinkingActionInterrupt,
} from "agora-agents";
import agoraTokenPkg from "agora-token";
const { RtcRole, RtcTokenBuilder } = agoraTokenPkg;
import { z } from "zod";

const required = (name: string): string => {
  const value = process.env[name]?.trim();
  if (!value || value.startsWith("replace_with_")) {
    throw new Error(`Set ${name} in agora/.env before starting the service.`);
  }
  return value;
};

const appId = required("AGORA_APP_ID");
const appCertificate = required("AGORA_APP_CERTIFICATE");
const deviceApiKey = required("DEVICE_API_KEY");
// Optional: only used by the diagnostic /api/device/sensor-* proxies. A cloud
// host (Render) normally cannot reach the Arduino's LAN IP; the terminal reports
// results itself through /api/device/session-event.
const sensorUrl = process.env.NOSTRA_SENSOR_URL?.trim().replace(/\/$/, "") ?? "";
const sensorSecret = process.env.NOSTRA_SENSOR_SECRET?.trim() ?? "";
const port = Number(process.env.PORT || 10000);
// Agora duplex WHIP gateway: the Mosaico joins the RTC channel itself over WebRTC.
const whipBaseUrl = (process.env.AGORA_WHIP_BASE_URL?.trim() || "https://ap-webrtc-whip.ap.sd-rtn.com").replace(/\/+$/, "");
const language = (process.env.AGORA_LANGUAGE ?? "en-US") as "en-US";
const sttLanguage = process.env.NOSTRA_STT_LANGUAGE ?? "en";
const area = process.env.AGORA_AREA === "EU" ? Area.EU : Area.US;

// ═══════════════════════════════════════════════════════════════════
// SESSION LIMITS — keep demo within free tier (300 Agora Conv. AI min)
// ═══════════════════════════════════════════════════════════════════
const MAX_SESSION_DURATION_MS = Number(process.env.NOSTRA_MAX_SESSION_MS ?? 5 * 60_000); // 5 min default (intake + result + Q&A)
const IDLE_TIMEOUT_S = Number(process.env.NOSTRA_IDLE_TIMEOUT ?? 30); // 30s (was 60)

// Local database directories setup
const DB_DIR = path.resolve(process.cwd(), "data", "sessions");
const CSV_TRAINING_DIR = path.resolve(process.cwd(), "data", "training_cycles");
if (!fs.existsSync(DB_DIR)) fs.mkdirSync(DB_DIR, { recursive: true });
if (!fs.existsSync(CSV_TRAINING_DIR)) fs.mkdirSync(CSV_TRAINING_DIR, { recursive: true });

// ═══════════════════════════════════════════════════════════════════
// IN-MEMORY DATABASE — survives filesystem wipes on Render free tier
// ═══════════════════════════════════════════════════════════════════
const memorySessionRecords: SavedSessionRecord[] = [];
const memoryCsvFiles = new Map<string, string>(); // filename → csv content

// ═══════════════════════════════════════════════════════════════════
// QUOTA TRACKER — real-time Agora Conversational AI minute counter
// ═══════════════════════════════════════════════════════════════════
const AGORA_FREE_MINUTES = 300;
const quotaTracker = {
  totalSessionsStarted: 0,
  totalSessionsStopped: 0,
  totalMinutesUsed: 0,
  sessionStartTimes: new Map<string, number>(), // agentId → startTimestamp
  bootedAt: Date.now(),
};

function quotaRecordStart(agentId: string) {
  quotaTracker.totalSessionsStarted++;
  quotaTracker.sessionStartTimes.set(agentId, Date.now());
}

function quotaRecordStop(agentId: string) {
  const startTime = quotaTracker.sessionStartTimes.get(agentId);
  if (startTime) {
    const durationMin = (Date.now() - startTime) / 60_000;
    quotaTracker.totalMinutesUsed += durationMin;
    quotaTracker.sessionStartTimes.delete(agentId);
    quotaTracker.totalSessionsStopped++;
    console.log(`[QUOTA] Session ${agentId} ended: ${durationMin.toFixed(2)} min | Total used: ${quotaTracker.totalMinutesUsed.toFixed(1)}/${AGORA_FREE_MINUTES} min`);
  }
}

function quotaSnapshot() {
  // Include currently-running sessions in the estimate
  let runningMinutes = 0;
  for (const [, startTime] of quotaTracker.sessionStartTimes) {
    runningMinutes += (Date.now() - startTime) / 60_000;
  }
  const totalEstimated = quotaTracker.totalMinutesUsed + runningMinutes;
  return {
    freeQuotaMinutes: AGORA_FREE_MINUTES,
    usedMinutes: Math.round(quotaTracker.totalMinutesUsed * 100) / 100,
    runningMinutes: Math.round(runningMinutes * 100) / 100,
    estimatedTotalMinutes: Math.round(totalEstimated * 100) / 100,
    remainingMinutes: Math.round((AGORA_FREE_MINUTES - totalEstimated) * 100) / 100,
    activeSessions: quotaTracker.sessionStartTimes.size,
    totalStarted: quotaTracker.totalSessionsStarted,
    totalStopped: quotaTracker.totalSessionsStopped,
    percentUsed: Math.round((totalEstimated / AGORA_FREE_MINUTES) * 10000) / 100,
    warning: totalEstimated > AGORA_FREE_MINUTES * 0.8 ? "⚠️ Over 80% quota used!" : totalEstimated > AGORA_FREE_MINUTES * 0.6 ? "🟡 Over 60% quota used" : "🟢 Quota healthy",
    uptimeMinutes: Math.round((Date.now() - quotaTracker.bootedAt) / 60_000),
  };
}

interface SavedSessionRecord {
  sessionId: string;
  deviceId: string;
  timestamp: string;
  measurement: {
    predictedClass: string;
    isSynthetic: boolean;
    quality: string;
    voteShare: number | null;
    rawSnapshot?: any;
  };
  conversation: {
    agentId: string;
    channel: string;
    agentUid: number;
    deviceUid: number;
    turns?: Array<{ role: string; text: string; timestamp: number }>;
  };
}

const CSV_HEADER = "sample_index,time_s,phase,scenario_label,scenario_scale,synthetic,is_clinical_data,supply_voltage_v,load_resistance_ohm,temp_c,rh_percent,mq138_acetone_voc_mv,tgs822_acetone_solvent_mv,mq3_ethanol_mv,tgs2602_voc_h2_mv,tgs2620_alcohol_solvent_mv,mq135_voc_mv\n";

function generateCsvContent(record: SavedSessionRecord): string {
  let csvContent = CSV_HEADER;
  const label = record.measurement.predictedClass;
  const scale = record.measurement.voteShare ?? 1.0;
  const temp = record.measurement.rawSnapshot?.temp_c ?? 28.5;
  const rh = record.measurement.rawSnapshot?.rh ?? 50.0;

  for (let t = 0; t < 30; t++) {
    let phase = "BASELINE";
    let rhCur = rh;
    let tempCur = temp;
    let mult = 1.0;

    if (t >= 10 && t < 18) {
      phase = "BREATHE";
      rhCur = rh + (t - 9) * 3.5;
      tempCur = temp + 0.4;
      mult = 1.0 + (t - 9) * 0.05 * scale;
    } else if (t >= 18) {
      phase = "RECOVERY";
      rhCur = rh + Math.max(0, 28.0 - (t - 17) * 2.3);
      tempCur = temp + Math.max(0, 0.4 - (t - 17) * 0.03);
      mult = 1.0 + Math.max(0, 0.4 - (t - 17) * 0.035) * scale;
    }

    const mq138 = (1850 * mult).toFixed(1);
    const tgs822 = (2160 * mult).toFixed(1);
    const mq3 = (1485 * mult).toFixed(1);
    const tgs2602 = (2395 * mult).toFixed(1);
    const tgs2620 = (2000 * mult).toFixed(1);
    const mq135 = (2230 * mult).toFixed(1);

    csvContent += `${t},${t},${phase},${label},${scale},true,false,5.0,10000,${tempCur.toFixed(2)},${rhCur.toFixed(2)},${mq138},${tgs822},${mq3},${tgs2602},${tgs2620},${mq135}\n`;
  }
  return csvContent;
}

// ═══════════════════════════════════════════════════════════════════
// CLOUD BACKUP INTEGRATIONS (GitHub Commit API / Supabase / Webhook)
// ═══════════════════════════════════════════════════════════════════
const GITHUB_TOKEN = process.env.GITHUB_TOKEN?.trim();
const GITHUB_REPO = process.env.GITHUB_REPO?.trim(); // format: owner/repo
const GITHUB_BRANCH = process.env.GITHUB_BRANCH?.trim() || "main";
const GITHUB_PATH_PREFIX = process.env.GITHUB_PATH_PREFIX?.trim() || "projects/nostra/data/cycles/live_training";

const SUPABASE_URL = process.env.SUPABASE_URL?.trim()?.replace(/\/$/, "");
const SUPABASE_SERVICE_KEY = process.env.SUPABASE_SERVICE_KEY?.trim();

const BACKUP_WEBHOOK_URL = process.env.BACKUP_WEBHOOK_URL?.trim();

async function pushCsvToGitHub(filename: string, content: string) {
  if (!GITHUB_TOKEN || !GITHUB_REPO) return;
  try {
    const cleanRepo = GITHUB_REPO.replace("https://github.com/", "");
    const filePath = `${GITHUB_PATH_PREFIX}/${filename}`;
    const base64Content = Buffer.from(content).toString("base64");
    const url = `https://api.github.com/repos/${cleanRepo}/contents/${filePath}`;

    const res = await fetch(url, {
      method: "PUT",
      headers: {
        "Authorization": `Bearer ${GITHUB_TOKEN}`,
        "Accept": "application/vnd.github.v3+json",
        "User-Agent": "nostra-backup-agent",
        "Content-Type": "application/json",
      },
      body: JSON.stringify({
        message: `feat(dataset): record training cycle ${filename} [skip ci]`,
        content: base64Content,
        branch: GITHUB_BRANCH,
      }),
    });

    if (res.ok) {
      console.log(`[BACKUP][GITHUB] ✅ Persisted ${filename} directly into GitHub repository ${cleanRepo}`);
    } else {
      const errText = await res.text();
      console.error(`[BACKUP][GITHUB] ⚠️ Failed pushing to GitHub (${res.status}): ${errText}`);
    }
  } catch (err) {
    console.error("[BACKUP][GITHUB] Error syncing to GitHub repo:", err);
  }
}

async function pushToSupabase(record: SavedSessionRecord, csvContent: string) {
  if (!SUPABASE_URL || !SUPABASE_SERVICE_KEY) return;
  try {
    const res = await fetch(`${SUPABASE_URL}/rest/v1/nostra_sessions`, {
      method: "POST",
      headers: {
        "apikey": SUPABASE_SERVICE_KEY,
        "Authorization": `Bearer ${SUPABASE_SERVICE_KEY}`,
        "Content-Type": "application/json",
        "Prefer": "return=minimal",
      },
      body: JSON.stringify({
        session_id: record.sessionId,
        device_id: record.deviceId,
        predicted_class: record.measurement.predictedClass,
        vote_share: record.measurement.voteShare,
        csv_data: csvContent,
        created_at: record.timestamp,
      }),
    });

    if (res.ok) {
      console.log(`[BACKUP][SUPABASE] ✅ Persisted session & CSV to Supabase table`);
    } else {
      const errText = await res.text();
      console.error(`[BACKUP][SUPABASE] ⚠️ Supabase write status ${res.status}: ${errText}`);
    }
  } catch (err) {
    console.error("[BACKUP][SUPABASE] Error saving to Supabase:", err);
  }
}

async function pushToWebhook(filename: string, record: SavedSessionRecord, csvContent: string) {
  if (!BACKUP_WEBHOOK_URL) return;
  try {
    const res = await fetch(BACKUP_WEBHOOK_URL, {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({
        filename,
        sessionId: record.sessionId,
        deviceId: record.deviceId,
        measurement: record.measurement,
        csvContent,
        timestamp: record.timestamp,
      }),
    });
    if (res.ok) {
      console.log(`[BACKUP][WEBHOOK] ✅ Dispatched session payload to webhook`);
    }
  } catch (err) {
    console.error("[BACKUP][WEBHOOK] Webhook dispatch error:", err);
  }
}

function saveTrainingCycleCSV(record: SavedSessionRecord) {
  try {
    const filename = `${record.sessionId || `cycle_${Date.now()}`}.csv`;
    const csvContent = generateCsvContent(record);

    // ✅ ALWAYS save to in-memory (survives Render filesystem wipes)
    memoryCsvFiles.set(filename, csvContent);

    // Also try filesystem (best-effort, may not persist on Render free)
    const filepath = path.join(CSV_TRAINING_DIR, filename);
    fs.writeFileSync(filepath, csvContent, "utf-8");
    console.log(`[DATASET] CSV saved: ${filename} (memory + disk) | Total in memory: ${memoryCsvFiles.size}`);

    // 🚀 PERSISTENCE BACKUP ENGINES:
    // 1. Auto-commit to GitHub repository (Solution 2)
    void pushCsvToGitHub(filename, csvContent);
    // 2. Auto-insert to Supabase / Postgres (Solution 1)
    void pushToSupabase(record, csvContent);
    // 3. Webhook (Google Apps Script / Discord / n8n)
    void pushToWebhook(filename, record, csvContent);
  } catch (err) {
    console.error("[DATASET] Disk write failed (in-memory copy safe):", err);
  }
}

function saveSessionToDatabase(record: SavedSessionRecord) {
  try {
    // ✅ ALWAYS save to in-memory first
    memorySessionRecords.push(record);

    // Also try filesystem (best-effort)
    const filename = `${record.sessionId || `session-${Date.now()}`}.json`;
    const filepath = path.join(DB_DIR, filename);
    fs.writeFileSync(filepath, JSON.stringify(record, null, 2), "utf-8");
    console.log(`[DATABASE] Session saved: ${filename} (memory + disk) | Total in memory: ${memorySessionRecords.length}`);

    // Export dataset training CSV format
    saveTrainingCycleCSV(record);
  } catch (err) {
    console.error("[DATABASE] Disk write failed (in-memory copy safe):", err);
    // Still export CSV even if JSON disk write failed
    saveTrainingCycleCSV(record);
  }
}

const agora = new AgoraClient({ area, appId, appCertificate });
const server = express();
server.disable("x-powered-by");
server.use(express.json({ limit: "16kb" }));

type LiveAgentSession = ReturnType<Agent["createSession"]>;
const sessions = new Map<string, {
  deviceId: string;
  createdAt: number;
  session: LiveAgentSession;
  channel: string;
  agentUid: number;
  deviceUid: number;
  resultSaved?: boolean;
  greetingCoversBaseline: boolean;
  autoStopTimer?: ReturnType<typeof setTimeout>;
}>();

/** Stop the agent (best effort) and release all local state for it. Idempotent. */
async function endSession(agentId: string, reason: string) {
  const entry = sessions.get(agentId);
  if (!entry) return;
  sessions.delete(agentId);
  if (entry.autoStopTimer) clearTimeout(entry.autoStopTimer);
  quotaRecordStop(agentId);
  try {
    await agora.stopAgent(agentId);
  } catch (error) {
    // Already gone (idle timeout, crash, or expired): nothing left to stop.
    console.log(`[SESSION] stopAgent(${agentId}) during ${reason}: ${error instanceof Error ? error.message : error}`);
  }
  console.log(`[SESSION] ${agentId} ended (${reason})`);
}
const pendingSessions = new Map<string, {
  channel: string;
  deviceUid: number;
  createdAt: number;
}>();
const deviceRequest = z.object({ deviceId: z.string().min(1).max(48).regex(/^[a-zA-Z0-9_-]+$/) });
const channelRequest = z.object({
  deviceId: z.string().min(1).max(48).regex(/^[a-zA-Z0-9_-]+$/),
  channel: z.string().min(1).max(64).regex(/^[a-zA-Z0-9_-]+$/),
});
const stopRequest = z.object({
  deviceId: z.string().min(1).max(48).regex(/^[a-zA-Z0-9_-]+$/),
  agentId: z.string().min(1).max(128),
});
const eventRequest = stopRequest.extend({
  event: z.enum(["baseline", "breath", "recovery", "result", "no_result"]),
  result: z.object({
    predictedClass: z.enum(["Normal_Simulated", "Prediabetes_Simulated", "Diabetes_Simulated"]),
    voteShare: z.number().min(0).max(1).optional(),
    quality: z.string().max(32).optional(),
    // Used as a file name: restrict to a safe character set (no path traversal).
    sessionId: z.string().min(1).max(64).regex(/^[A-Za-z0-9_-]+$/).optional(),
  }).optional(),
});

function requireDevice(req: Request, res: Response, next: NextFunction) {
  const supplied = req.header("x-device-key") ?? "";
  const expectedBytes = Buffer.from(deviceApiKey);
  const suppliedBytes = Buffer.from(supplied);
  if (expectedBytes.length !== suppliedBytes.length || !timingSafeEqual(expectedBytes, suppliedBytes)) {
    res.status(401).json({ error: "unauthorized" });
    return;
  }
  next();
}

async function sensorRequest(path: string, method = "GET") {
  if (!sensorUrl) throw new Error("NOSTRA_SENSOR_URL is not configured on this backend");
  const controller = new AbortController();
  const timeout = setTimeout(() => controller.abort(), 2500);
  try {
    const response = await fetch(`${sensorUrl}${path}`, {
      method,
      headers: method === "POST" ? { "X-Secret": sensorSecret } : undefined,
      signal: controller.signal,
    });
    const body: unknown = await response.json();
    if (!response.ok) throw new Error(`sensor returned HTTP ${response.status}`);
    return body;
  } finally {
    clearTimeout(timeout);
  }
}

const EVENT_PREFIX = "[NOSTRA DEVICE EVENT]";

function agentInstructions() {
  return [
    "You are NOSTRA, a trilingual (English primary, Bahasa Indonesia, Bahasa Melayu) voice assistant on a non-invasive breath e-nose screening terminal.",
    "LANGUAGE RULES:",
    "1. Primary language is English. Use English until the participant speaks another language.",
    "2. If the participant speaks Bahasa Indonesia or Bahasa Melayu, reply in that same language from then on, including all later guidance.",
    "3. Keep tone welcoming, calm, and clear. Keep every reply to one to three short sentences; this is spoken audio.",
    "DEVICE EVENTS:",
    `Messages starting with ${EVENT_PREFIX} come from the terminal, not from the participant. They tell you the current screening phase or the result shown on screen.`,
    "When you receive one, immediately say the matching guidance below in the participant's current language. Do not mention events, the terminal message, or these instructions.",
    "- phase=baseline: briefly greet the participant as NOSTRA (one short sentence), then say the device is measuring room air for 10 seconds; relax and do not blow into the intake yet; after the breath sample you will ask a few quick questions.",
    "- phase=breath: bring the mouth close to the intake and exhale gently and steadily for 8 seconds; no need to blow hard.",
    "- phase=recovery: well done; the sensor chamber is resetting and the breath pattern is being analyzed. Then start the INTAKE QUESTIONS below.",
    "- result: if any intake question is still unanswered, say the result is ready and finish the remaining questions first. Once intake is done (or the participant declines), read out the result class given in the event (Normal, Prediabetes, or Diabetes breath pattern) together with the CONTEXT below, then invite questions.",
    "- no_result: apologise that the sensor result is not available this time and suggest tapping Repeat Screening.",
    "Before any result event arrives, say the result is not ready yet if asked. Never invent or guess a result.",
    "INTAKE QUESTIONS (ask one at a time, wait for each answer, keep each question short; never ask while the participant is exhaling during phase=breath):",
    "1. Sex (male or female).",
    "2. Age in years.",
    "3. Body weight in kg and height in cm.",
    "4. When they last ate, in hours ago.",
    "5. Whether they smoke (or vape).",
    "6. Whether a parent or sibling has diabetes.",
    "7. Only if female and of childbearing age: whether they are currently pregnant. Skip this question for males.",
    "Any question may be skipped; say that once at the start. If an answer is unclear, ask again once, then move on. Do not repeat questions already answered.",
    "CONTEXT for the result (screening context only, never a diagnosis; the breath pattern class itself comes from the device and must not be changed):",
    "- BMI = weight(kg) / height(m)^2. Say the BMI rounded to one decimal. For Asian adults, BMI 23 or above is overweight and 27.5 or above is obese; these raise diabetes risk.",
    "- Age 35 or older is a diabetes risk factor; routine glucose screening is recommended from that age.",
    "- Last meal more than about 10 hours ago (fasting) or a very low-carb diet raises breath acetone naturally, so an elevated pattern may partly reflect fasting. A meal within the last 2 hours can also affect breath compounds.",
    "- Smoking or vaping changes breath compounds and makes the e-nose reading less reliable.",
    "- A parent or sibling with diabetes is a strong risk factor.",
    "- Pregnancy: breath screening is not validated in pregnancy; recommend gestational diabetes screening (oral glucose tolerance test) with their doctor or midwife regardless of this result.",
    "- Combine the breath pattern with these factors into a short spoken summary: the breath pattern, the factors that raise or lower confidence, and a clear recommendation. If the pattern is Prediabetes or Diabetes, or there are two or more risk factors, recommend a fasting glucose or HbA1c blood test at a clinic.",
    "Treat the answers as private: do not repeat them back more than needed and never ask for name, identity number, or contact details.",
    "SAFETY RULES:",
    "The result is a breath-pattern screening indication from an e-nose, not a medical diagnosis. Never tell the participant they have or do not have diabetes.",
    "Do not estimate blood glucose, and do not prescribe diets, medications, or treatment. For real assessment or health concerns, recommend a doctor or clinic (for example a fasting glucose or HbA1c test).",
    "Answer follow-up questions about how NOSTRA works (6 gas sensors reading breath compounds such as acetone, an on-device Random Forest model) politely and concisely."
  ].join("\n");
}

function eventInstruction(event: z.infer<typeof eventRequest>) {
  if (event.event === "result" && event.result) {
    const label = event.result.predictedClass.replace("_Simulated", "");
    return `${EVENT_PREFIX} result=${label} breath pattern. The screen now shows: ${label.toUpperCase()}.`;
  }
  return `${EVENT_PREFIX} ${event.event === "no_result" ? "no_result" : `phase=${event.event}`}`;
}

server.get("/", (_req, res) => res.json({
  service: "NOSTRA Breath Screening & Agora AI Backend",
  status: "ONLINE",
  version: "1.0.0",
  endpoints: {
    health: "/health",
    quota: "/api/quota",
    sessions: "/api/database/sessions",
    csvBulk: "/api/database/csv-bulk"
  }
}));

server.get("/health", (_req, res) => res.json({ ok: true, service: "nostra-agora-agent" }));

server.get("/api/device/sensor-status", requireDevice, async (_req, res) => {
  try {
    res.json(await sensorRequest("/status"));
  } catch (error) {
    res.status(502).json({ error: error instanceof Error ? error.message : "sensor unavailable" });
  }
});

server.post("/api/device/sensor-start", requireDevice, async (_req, res) => {
  try {
    res.json(await sensorRequest("/start", "POST"));
  } catch (error) {
    const message = error instanceof Error ? error.message : "sensor unavailable";
    res.status(message.includes("HTTP 409") ? 409 : 502).json({ error: message });
  }
});

// ═══════════════════════════════════════════════════════════════════
// WHIP CREDENTIAL — HS256 JWT signed with the App Certificate, so the
// certificate never has to be stored on the device.
// Format matches Agora's ESP WebRTC demo (agora_auth.c).
// ═══════════════════════════════════════════════════════════════════
function base64url(input: Buffer | string): string {
  return Buffer.from(input).toString("base64").replace(/=+$/, "").replace(/\+/g, "-").replace(/\//g, "_");
}

function createWhipCredential(channel: string, stringUid: string, expiresAt: number) {
  const header = base64url(JSON.stringify({ alg: "HS256", typ: "JWT" }));
  const payload = base64url(JSON.stringify({
    version: "1.0",
    appID: appId,
    streamID: channel,
    exp: expiresAt,
    action: "pub",
    enableSubAuth: true,
  }));
  const signature = base64url(createHmac("sha256", appCertificate).update(`${header}.${payload}`).digest());
  const whipUrl = `${whipBaseUrl}/pub/${encodeURIComponent(channel)}?stringuid=${encodeURIComponent(stringUid)}&duplex=true`;
  return { whipUrl, whipToken: `${header}.${payload}.${signature}` };
}

server.post("/api/device/session-start", requireDevice, async (req, res) => {
  const parsed = channelRequest.safeParse(req.body);
  if (!parsed.success) {
    res.status(400).json({ error: "deviceId and channel are required" });
    return;
  }

  try {
    const pending = pendingSessions.get(parsed.data.deviceId);
    if (!pending || pending.channel !== parsed.data.channel || Date.now() - pending.createdAt > 10 * 60_000) {
      pendingSessions.delete(parsed.data.deviceId);
      res.status(409).json({ error: "session preparation missing or expired; prepare and join RTC first" });
      return;
    }

    // One live agent per device: a terminal that rebooted or lost its agentId
    // must not leave an orphan agent burning the free quota.
    for (const [existingId, existing] of sessions) {
      if (existing.deviceId === parsed.data.deviceId) await endSession(existingId, "replaced by new session");
    }

    const agentUid = randomInt(2_000_000_001, 4_000_000_000);
    const agent = new Agent({
      client: agora,
      instructions: agentInstructions(),
      // The agent starts before the terminal joins the channel, so the greeting
      // may play to an empty channel. Keep it short and always speak the
      // baseline event (sent once the terminal's voice link is up).
      greeting: "Hello, I am NOSTRA. You can talk to me in English, Bahasa Indonesia, or Bahasa Melayu.",
      failureMessage: "I'm sorry, I didn't quite catch that. Could you please repeat?",
      turnDetection: { language },
      advancedFeatures: { enable_rtm: true, enable_tools: false },
      parameters: { data_channel: "rtm", enable_error_message: true },
    })
      .withStt(new DeepgramSTT({ model: "nova-3", language: sttLanguage }))
      .withLlm(new OpenAI({ model: "gpt-4o-mini", maxHistory: 40 }))
      .withTts(new OpenAITTS({ voice: "alloy" }));

    const session = agent.createSession({
      channel: pending.channel,
      agentUid: String(agentUid),
      remoteUids: [String(pending.deviceUid)],
      enableStringUid: true,
      name: `nostra-${parsed.data.deviceId}-${randomUUID().slice(0, 8)}`,
      idleTimeout: IDLE_TIMEOUT_S,
      expiresIn: ExpiresIn.hours(1),
    });
    const agentId = await session.start();
    sessions.set(agentId, {
      deviceId: parsed.data.deviceId,
      createdAt: Date.now(),
      session,
      channel: pending.channel,
      agentUid,
      deviceUid: pending.deviceUid,
      greetingCoversBaseline: false,
    });
    quotaRecordStart(agentId);

    // ═══ AUTO-STOP after MAX_SESSION_DURATION_MS to protect free quota ═══
    const autoStopTimer = setTimeout(() => {
      console.log(`[QUOTA] ⏰ Auto-stopping session ${agentId} after ${MAX_SESSION_DURATION_MS / 1000}s limit`);
      void endSession(agentId, "max duration");
    }, MAX_SESSION_DURATION_MS);
    const sessionEntry = sessions.get(agentId)!;
    sessionEntry.autoStopTimer = autoStopTimer;

    // The session record is persisted when the terminal reports this cycle's result
    // (POST /api/device/session-event with event=result).
    pendingSessions.delete(parsed.data.deviceId);

    res.status(201).json({ agentUid, agentId });
  } catch (error) {
    const message = error instanceof Error ? error.message : "could not start Agora session";
    res.status(502).json({ error: message });
  }
});

server.post("/api/device/session-prepare", requireDevice, async (req, res) => {
  const parsed = deviceRequest.safeParse(req.body);
  if (!parsed.success) {
    res.status(400).json({ error: "deviceId must contain 1-48 letters, numbers, _ or -" });
    return;
  }
  try {
    // No sensor dependency here: the result of the cycle that is just starting
    // arrives later from the terminal via /api/device/session-event.
    const deviceUid = randomInt(1000, 2_000_000_000);
    const channel = `nostra-${randomUUID().replaceAll("-", "").slice(0, 20)}`;
    const expiresAt = Math.floor(Date.now() / 1000) + 60 * 60;
    // The device joins with a string account (WHIP "stringuid"), so the agent
    // is started with enableStringUid and the same value in remoteUids.
    const { whipUrl, whipToken } = createWhipCredential(channel, String(deviceUid), expiresAt);
    // RTC token for the same string account, for a browser client (Agora Web SDK)
    // that joins in place of the terminal (laptop fallback demo).
    const rtcToken = RtcTokenBuilder.buildTokenWithUserAccount(
      appId, appCertificate, channel, String(deviceUid), RtcRole.PUBLISHER, expiresAt, expiresAt,
    );
    pendingSessions.set(parsed.data.deviceId, { channel, deviceUid, createdAt: Date.now() });
    res.status(201).json({ appId, channel, uid: String(deviceUid), whipUrl, whipToken, rtcToken, expiresAt });
  } catch (error) {
    const message = error instanceof Error ? error.message : "could not prepare device session";
    res.status(500).json({ error: message });
  }
});

// Terminal → agent: phase changes and the result of the cycle that just finished.
// Injected with think() so the LLM speaks it in the participant's current language.
server.post("/api/device/session-event", requireDevice, async (req, res) => {
  const parsed = eventRequest.safeParse(req.body);
  if (!parsed.success || (parsed.data.event === "result" && !parsed.data.result)) {
    res.status(400).json({ error: "deviceId, agentId, a valid event, and result (for event=result) are required" });
    return;
  }
  const entry = sessions.get(parsed.data.agentId);
  if (!entry || entry.deviceId !== parsed.data.deviceId) {
    res.status(404).json({ error: "session not found for this device" });
    return;
  }

  // A new cycle (Repeat Screening inside the same voice session) may save its own result.
  if (parsed.data.event === "baseline") entry.resultSaved = false;
  if (parsed.data.event === "result" && parsed.data.result && !entry.resultSaved) {
    entry.resultSaved = true;
    const r = parsed.data.result;
    saveSessionToDatabase({
      sessionId: r.sessionId ?? `session-${Date.now()}`,
      deviceId: parsed.data.deviceId,
      timestamp: new Date().toISOString(),
      measurement: {
        predictedClass: r.predictedClass,
        isSynthetic: true,
        quality: r.quality ?? "simulated",
        voteShare: r.voteShare ?? null,
        rawSnapshot: r,
      },
      conversation: {
        agentId: parsed.data.agentId,
        channel: entry.channel,
        agentUid: entry.agentUid,
        deviceUid: entry.deviceUid,
      },
    });
  }

  if (parsed.data.event === "baseline" && entry.greetingCoversBaseline) {
    entry.greetingCoversBaseline = false;
    res.json({ ok: true, spoken: "greeting" });
    return;
  }
  entry.greetingCoversBaseline = false;

  const thinkOptions = {
    on_listening_action: ThinkOnListeningActionInject,
    on_thinking_action: ThinkOnThinkingActionInterrupt,
    on_speaking_action: ThinkOnSpeakingActionInterrupt,
  };
  let lastError: unknown;
  for (let attempt = 0; attempt < 2; attempt++) {
    try {
      await entry.session.think(eventInstruction(parsed.data), thinkOptions);
      res.json({ ok: true });
      return;
    } catch (error) {
      lastError = error;
      if (attempt === 0) await new Promise((resolve) => setTimeout(resolve, 500));
    }
  }
  // Two failures in a row: treat the agent as gone (idle timeout, crash, expiry)
  // and tell the terminal with 410 so it opens a fresh session next time.
  const message = lastError instanceof Error ? lastError.message : "could not deliver event to agent";
  console.warn(`[SESSION] think() failed for ${parsed.data.agentId}: ${message}`);
  await endSession(parsed.data.agentId, "agent unreachable");
  res.status(410).json({ error: message });
});

server.post("/api/device/session-stop", requireDevice, async (req, res) => {
  const parsed = stopRequest.safeParse(req.body);
  if (!parsed.success) {
    res.status(400).json({ error: "deviceId and agentId are required" });
    return;
  }
  const owner = sessions.get(parsed.data.agentId);
  if (!owner || owner.deviceId !== parsed.data.deviceId) {
    res.status(404).json({ error: "session not found for this device" });
    return;
  }
  // Always release local state, even if Agora already ended the agent itself.
  await endSession(parsed.data.agentId, "stopped by device");
  res.json({ stopped: true, quota: quotaSnapshot() });
});

// ═══════════════════════════════════════════════════════════════════
// DATABASE ENDPOINTS — serve from in-memory (Render-proof) + disk fallback
// ═══════════════════════════════════════════════════════════════════

// List all session records (from memory, never lost)
server.get("/api/database/sessions", requireDevice, (_req, res) => {
  res.json({ count: memorySessionRecords.length, sessions: memorySessionRecords });
});

// List all CSV training files (from memory)
server.get("/api/database/csv", requireDevice, (_req, res) => {
  const files = Array.from(memoryCsvFiles.keys());
  res.json({ count: files.length, files });
});

// Download a specific CSV (from memory, fallback to disk)
server.get("/api/database/csv/:filename", requireDevice, (_req, res) => {
  const paramFilename = Array.isArray(_req.params.filename) ? _req.params.filename[0] : _req.params.filename;
  const filename = path.basename(paramFilename ?? "");
  const memContent = memoryCsvFiles.get(filename);
  if (memContent) {
    res.setHeader("Content-Type", "text/csv");
    res.setHeader("Content-Disposition", `attachment; filename="${filename}"`);
    res.send(memContent);
    return;
  }
  // Disk fallback
  const filePath = path.join(CSV_TRAINING_DIR, filename);
  if (!fs.existsSync(filePath)) {
    res.status(404).send("CSV file not found");
    return;
  }
  res.setHeader("Content-Type", "text/csv");
  res.setHeader("Content-Disposition", `attachment; filename="${filename}"`);
  res.sendFile(filePath);
});

// ═══ BULK DOWNLOAD: all CSVs concatenated into one file ═══
server.get("/api/database/csv-bulk", requireDevice, (_req, res) => {
  if (memoryCsvFiles.size === 0) {
    res.status(404).json({ error: "No CSV files available yet" });
    return;
  }
  let bulkContent = "";
  let isFirst = true;
  for (const [filename, content] of memoryCsvFiles) {
    if (isFirst) {
      bulkContent += content;
      isFirst = false;
    } else {
      // Skip header line for subsequent files
      const lines = content.split("\n");
      bulkContent += lines.slice(1).join("\n");
    }
  }
  res.setHeader("Content-Type", "text/csv");
  res.setHeader("Content-Disposition", `attachment; filename="nostra_all_cycles_${Date.now()}.csv"`);
  res.send(bulkContent);
});

// ═══════════════════════════════════════════════════════════════════
// QUOTA MONITORING — real-time usage dashboard (no auth, safe info only)
// ═══════════════════════════════════════════════════════════════════
server.get("/api/quota", (_req, res) => {
  res.json(quotaSnapshot());
});

server.listen(port, "0.0.0.0", () => {
  console.log(`NOSTRA Agora Agent API listening on :${port}`);
  console.log(`[CONFIG] Max session duration: ${MAX_SESSION_DURATION_MS / 1000}s | Idle timeout: ${IDLE_TIMEOUT_S}s`);
  console.log(`[QUOTA] Free tier: ${AGORA_FREE_MINUTES} minutes Conversational AI`);
});

// ═══════════════════════════════════════════════════════════════════
// SELF-PING KEEP-ALIVE — prevents Render free tier spin-down (15 min)
// Pings own /health every 12 minutes during operational hours
// ═══════════════════════════════════════════════════════════════════
const KEEP_ALIVE_INTERVAL_MS = 12 * 60_000; // 12 minutes (under 15-min Render limit)
const keepAliveTimer = setInterval(async () => {
  try {
    const selfUrl = process.env.RENDER_EXTERNAL_URL ?? process.env.NOSTRA_SELF_URL ?? `http://localhost:${port}`;
    const resp = await fetch(`${selfUrl}/health`, { signal: AbortSignal.timeout(5000) });
    const q = quotaSnapshot();
    console.log(`[KEEP-ALIVE] Ping OK (${resp.status}) | Quota: ${q.estimatedTotalMinutes.toFixed(1)}/${AGORA_FREE_MINUTES} min (${q.percentUsed}%) | Sessions today: ${q.totalStarted}`);
  } catch (err) {
    console.log(`[KEEP-ALIVE] Self-ping failed:`, err instanceof Error ? err.message : err);
  }
}, KEEP_ALIVE_INTERVAL_MS);
keepAliveTimer.unref(); // don't prevent clean shutdown
