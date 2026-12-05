import type { IncomingMessage, ServerResponse } from "node:http";
import { MODEL_VERSION } from "../lib/model.js";
import { supabaseConfigured } from "../lib/db.js";
import { sendJson } from "../lib/http.js";

export default function handler(req: IncomingMessage, res: ServerResponse) {
  if (req.method !== "GET") {
    res.setHeader("Allow", "GET");
    sendJson(res, 405, { error: "Method Not Allowed" });
    return;
  }

  sendJson(res, 200, {
    status: "ok",
    model_version: MODEL_VERSION,
    database: supabaseConfigured ? "configured" : "unconfigured",
    timestamp: new Date().toISOString()
  });
}
