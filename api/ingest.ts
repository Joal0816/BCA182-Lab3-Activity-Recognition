import type { IncomingMessage, ServerResponse } from "node:http";
import { classifyWindow } from "../lib/model.js";
import { supabase, supabaseConfigured } from "../lib/db.js";
import { HttpError, readJsonBody, sendJson } from "../lib/http.js";
import type { Sample } from "../lib/features.js";

const MAX_SAMPLES = 600;
const SAMPLE_KEYS = ["ax", "ay", "az", "gx", "gy", "gz"] as const;

function parseSample(value: unknown, index: number): Sample {
  if (typeof value !== "object" || value === null || Array.isArray(value)) {
    throw new HttpError(400, `samples[${index}] must be an object`);
  }

  const source = value as Record<string, unknown>;
  const sample = {} as Sample;

  for (const key of SAMPLE_KEYS) {
    const reading = source[key];
    if (typeof reading !== "number" || !Number.isFinite(reading)) {
      throw new HttpError(400, `samples[${index}].${key} must be a finite number`);
    }
    sample[key] = reading;
  }

  return sample;
}

export default async function handler(req: IncomingMessage, res: ServerResponse) {
  if (req.method !== "POST") {
    res.setHeader("Allow", "POST");
    sendJson(res, 405, { error: "Method Not Allowed" });
    return;
  }

  const ingestToken = process.env.INGEST_TOKEN;
  if (ingestToken && req.headers["x-ingest-token"] !== ingestToken) {
    sendJson(res, 401, { error: "Unauthorized" });
    return;
  }

  if (!supabaseConfigured || !supabase) {
    sendJson(res, 503, { error: "Database not configured" });
    return;
  }

  try {
    const raw = await readJsonBody(req);
    if (typeof raw !== "object" || raw === null || Array.isArray(raw)) {
      throw new HttpError(400, "Request body must be a JSON object");
    }

    const payload = raw as Record<string, unknown>;
    const { device_id: deviceId, ts, samples } = payload;

    if (!Array.isArray(samples) || samples.length < 2 || samples.length > MAX_SAMPLES) {
      throw new HttpError(400, `samples must be an array of 2-${MAX_SAMPLES} items`);
    }

    if (deviceId !== undefined && (typeof deviceId !== "string" || deviceId.length === 0 || deviceId.length > 64)) {
      throw new HttpError(400, "device_id must be a non-empty string of at most 64 characters");
    }

    let timestamp = new Date().toISOString();
    if (ts !== undefined) {
      if (typeof ts !== "string" || Number.isNaN(Date.parse(ts))) {
        throw new HttpError(400, "ts must be an ISO-8601 timestamp");
      }
      timestamp = new Date(ts).toISOString();
    }

    const window = samples.map(parseSample);
    const prediction = classifyWindow(window);

    const { data, error } = await supabase
      .from("activity_records")
      .insert({
        device_id: deviceId ?? "rt-spark-01",
        ts: timestamp,
        activity: prediction.activity,
        confidence: prediction.confidence,
        prob_walk: prediction.prob_walk,
        prob_run: prediction.prob_run,
        window,
        model_version: prediction.model_version
      })
      .select("id,device_id,ts,activity,confidence,prob_walk,prob_run,model_version,created_at")
      .single();

    if (error) {
      console.error("Supabase insert failed:", error);
      sendJson(res, 502, { error: "Failed to store prediction" });
      return;
    }

    sendJson(res, 200, { success: true, prediction, record: data });
  } catch (err) {
    if (err instanceof HttpError) {
      sendJson(res, err.status, { error: err.message });
      return;
    }

    console.error("Ingest failed:", err);
    sendJson(res, 500, { error: "Internal server error" });
  }
}
