# Lab 3 — Activity Recognition: Architecture Contract

**All lanes MUST build against this contract. Do not deviate without updating this file.**

## 0. Source of truth (graded unit hint)

Dataset: Kaggle `vmalyi/run-or-walk` (88,588 samples, iPhone 5c on wrist, ~50 Hz collected / 10 s sessions).

- **acceleration_x/y/z → `g` units, RAW, gravity INCLUDED** (magnitude centres on ~1.0 g).
  Author (vmalyi.com "Run or Walk Part 2"): *"raw accelerometer data leaves it up to you how you process it… This kind of data is the perfect candidate to be used in my future machine learning model."*
- **gyro_x/y/z → radians per second** (measured magnitudes up to ~11.8 rad/s ≈ 675 °/s; deg/s would be implausibly small).
- `activity`: **0 = walk, 1 = run** (verified: class 1 has accel std 0.95 vs 0.23, gyro mag 2.73 vs 1.91).
- `wrist`: 0 / 1 (left/right). Single user `viktor`.

**Firmware MUST convert ICM20608 raw LSB to these exact units** so the model transfers:
- accel ±4 g FS → 8192 LSB/g → `g = raw / 8192`
- gyro ±1000 dps FS → 32.8 LSB/(deg/s) → `rad/s = raw / 32.8 * (π/180)`
- ICM20608 raw also includes gravity — matches the dataset. Do **not** apply gravity removal.
- The physical RT-Spark exposes the ICM20608 at `0x68` on soft I2C2 (`SCL PF1`, `SDA PF0`, `WHO_AM_I=0xAF`). The lab manual's LSM6DSL name does not match the board.

## 1. System topology

```
RT-Spark (STM32F407ZGT6)
  ICM20608 accel+gyro  ──► 10-sample buffer ──► MQTT publish (1 msg/sec)
                                                │ topic: lab3/<device_id>/telemetry
                                                ▼
                                    MQTT broker (Mosquitto or managed)
                                                │
                                                ▼
                              services/mqtt_bridge  ──► Vercel POST /api/ingest
                                                │        (classifier runs here)
                                                ▼
                                    Supabase Postgres  (activity_records)
                                                │
                     Vercel GET /api/predictions/latest, /api/history
                                                │
                                                ▼
                                    PWA (Vercel)  ──► APK (TWA/PWABuilder)
```

## 2. MQTT telemetry payload (device → broker)

Topic: `lab3/rt-spark-01/telemetry`
QoS 0, JSON (compact), UTF-8.

```json
{
  "device_id": "rt-spark-01",
  "seq": 1234,
  "samples": [
    {"ax": 0.2650, "ay": -0.7814, "az": -0.0076, "gx": -0.0590, "gy": 0.0325, "gz": -2.9296}
  ]
}
```

- `samples` = one **1-second window** at **10 Hz** → 10 samples (honours the spec's *"take a sensor reading every second and send an MQTT message"* while still supplying temporal data for the model). The firmware's ICM20608 task samples every 100 ms.
- Units per §0. `hz` = actual sample rate of the window (10).
- The deployed model was trained on 10-sample windows (`cloud/ml/train.py`), so the firmware sends exactly that window. Do not send a 50-sample window to this model without retraining and re-exporting `lib/model.json`.

## 3. Classifier contract

Input: window of N samples (≥ 15 usable). Output:

```json
{ "activity": "walk" | "run", "confidence": 0.0-1.0, "prob_walk": 0.0, "prob_run": 0.0, "model_version": "..." }
```

Design constraints (graded):
- **Temporal**: the deployed 29-feature vector is: 6 axis means, 6 axis standard deviations, 4 accelerometer-magnitude statistics (mean/std/max/energy), 4 gyroscope-magnitude statistics, 6 axis peak-to-peak ranges, and 3 axis correlations (ax-ay, ax-az, ay-az). See `lib/features.ts`.
- **Lightweight**: few parameters, trains in one batch, low memory.
- **Probabilistic**: must output calibrated class probabilities.

Chosen: windowed statistical features → **Logistic Regression** (probabilistic, interpretable, tiny). Gradient-boosted trees as a secondary comparator.

The deployed model is **binary**: `walk` or `run`. There is no `idle` class; stationary windows are outside the training distribution and must not be presented as an `idle` prediction.

## 4. Database (Supabase Postgres)

Authoritative schema: `supabase/migrations/20261124000000_activity_records.sql`. Table `activity_records` stores `id`, `device_id`, `ts`,
binary `activity` (`walk`/`run`), `confidence`, `prob_walk`, `prob_run`, the submitted `window` jsonb,
`model_version`, and `created_at`. Indexes cover `ts` and `(device_id, ts)`. There is no `idle` value.

## 5. Web API (Vercel)

| Method | Path | Purpose |
|---|---|---|
| `POST` | `/api/ingest` | Broker/device webhook. Validate, classify, insert, return the stored record. |
| `GET` | `/api/predictions/latest` | Most recent stored record; `404` when none exist. |
| `GET` | `/api/history?limit=50&cursor=…` | Newest-first history. `limit` 1–100; `cursor` is the last item's `created_at`; response `{ items, next_cursor }`. |
| `GET` | `/api/health` | Liveness, model version, and whether the database is configured. |

Errors: JSON `{ "error": "..." }` with the correct status. `503` when the database is unconfigured,
`502` when a database operation fails, `400` for invalid input, `401` for a bad ingest token.
Endpoints **must not** return generated or fallback telemetry. No secrets in responses.

## 6. PWA

- Real-time prediction + history, smooth, bug-free, attractive (must follow **impeccable** design discipline — no generic AI-slop UI).
- Installable (manifest + service worker), responsive across phone/desktop.
- Packaged into an **APK** via TWA/PWABuilder for the Android deliverable.

## 7. Credentials / config (never commit)

`LAB3_*` env vars on Vercel; firmware `secrets.h` (git-ignored):
- `WIFI_SSID`, `WIFI_PASSWORD`
- `MQTT_BROKER_HOST`, `MQTT_BROKER_PORT`, `MQTT_CLIENT_ID`
- `MQTT_TOPIC_TELEMETRY`, optional `MQTT_USERNAME` / `MQTT_PASSWORD`
- `SUPABASE_URL`, `SUPABASE_SERVICE_ROLE_KEY` (or `SUPABASE_ANON_KEY`)
- `INGEST_TOKEN` (when set, `/api/ingest` requires `x-ingest-token`)

The bridge uses `MQTT_HOST`, `MQTT_PORT`, `MQTT_TOPIC`, `MQTT_USERNAME`,
`MQTT_PASSWORD`, `INGEST_URL`, and `INGEST_TOKEN`; see
`services/mqtt_bridge/env.example`.

The classifier loads the bundled `lib/model.json`; there is no runtime `MODEL_PATH`.

## 8. Review gate

GitHub repo `Joal0816/BCA182-Lab3-Activity-Recognition`. PR reviewed by the **hermes** agent. Fix every caveat it raises; repeat until it returns **LGTM**. Then deploy and publish DNS.
