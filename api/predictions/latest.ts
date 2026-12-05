import type { IncomingMessage, ServerResponse } from "node:http";
import { supabase, supabaseConfigured } from "../../lib/db.js";
import { sendJson } from "../../lib/http.js";

const LATEST_COLUMNS = "id,device_id,ts,activity,confidence,prob_walk,prob_run,model_version,created_at";

export default async function handler(req: IncomingMessage, res: ServerResponse) {
  if (req.method !== "GET") {
    res.setHeader("Allow", "GET");
    sendJson(res, 405, { error: "Method Not Allowed" });
    return;
  }

  if (!supabaseConfigured || !supabase) {
    sendJson(res, 503, { error: "Database not configured" });
    return;
  }

  const { data, error } = await supabase
    .from("activity_records")
    .select(LATEST_COLUMNS)
    .order("created_at", { ascending: false })
    .limit(1)
    .maybeSingle();

  if (error) {
    console.error("Supabase latest query failed:", error);
    sendJson(res, 502, { error: "Failed to load latest prediction" });
    return;
  }

  if (!data) {
    sendJson(res, 404, { error: "No predictions recorded yet" });
    return;
  }

  sendJson(res, 200, data);
}
