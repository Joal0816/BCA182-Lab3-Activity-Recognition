# MQTT to ingest bridge

The firmware publishes one JSON window to `lab3/rt-spark-01/telemetry` over
MQTT. This bridge subscribes to `lab3/+/telemetry` and forwards each payload to
the existing `/api/ingest` endpoint, which classifies the window and writes the
Supabase row.

## Run locally

```sh
cd services/mqtt_bridge
python3 -m venv .venv
. .venv/bin/activate
pip install -r requirements.txt
cp env.example .env
# edit .env
set -a; . ./.env; set +a
python bridge.py
```

`INGEST_URL` must point at the deployed API or a local Vercel dev server. The
`INGEST_TOKEN` must match the API's `INGEST_TOKEN` environment variable.

## Docker

```sh
docker build -t lab3-mqtt-bridge .
docker run --rm --env-file .env lab3-mqtt-bridge
```

The bridge is stateless. If the broker or API is down, it reconnects to the
broker; the firmware keeps only the latest unsent window and does not claim
delivery.
