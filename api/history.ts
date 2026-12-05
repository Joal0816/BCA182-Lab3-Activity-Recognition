import type { IncomingMessage, ServerResponse } from "node:http";
import { supabase, supabaseConfigured } from "../lib/db.js";
import { sendJson } from "../lib/http.js";

const DEFAULT_LIMIT = 50;
const MAX_LIMIT = 100;
const HISTORY_COLUMNS = "id,device_id,ts,activity,confidence,prob_walk,prob_run,model_version,created_at";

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

  const url = new URL(req.url ?? "/", "http://localhost");
  const limitParam = url.searchParams.get("limit");
  const cursorParam = url.searchParams.get("cursor");

  const limit = limitParam === null ? DEFAULT_LIMIT : Number(limitParam);
  if (!Number.isInteger(limit) || limit < 1 || limit > MAX_LIMIT) {
    sendJson(res, 400, { error: `limit must be an integer between 1 and ${MAX_LIMIT}` });
    return;
  }

  let cursor: string | null = null;
  if (cursorParam !== null) {
    const parsed = Date.parse(cursorParam);
    if (Number.isNaN(parsed)) {
      sendJson(res, 400, { error: "cursor must be an ISO-8601 timestamp" });
      return;
    }
    cursor = new Date(parsed).toISOString();
  }

  let query = supabase
    .from("activity_records")
    .select(HISTORY_COLUMNS)
    .order("created_at", { ascending: false })
    .limit(limit);

  if (cursor) {
    query = query.lt("created_at", cursor);
  }

  const { data, error } = await query;

  if (error) {
    console.error("Supabase history query failed:", error);
    sendJson(res, 502, { error: "Failed to load history" });
    return;
  }

  const items = data ?? [];
  const nextCursor = items.length === limit ? items[items.length - 1].created_at : null;

  sendJson(res, 200, { items, next_cursor: nextCursor });
}
