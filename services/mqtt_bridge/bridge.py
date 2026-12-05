"""Subscribe to Lab 3 MQTT telemetry and forward it to /api/ingest."""

import json
import os
import sys

import paho.mqtt.client as mqtt
import requests


MQTT_HOST = os.getenv("MQTT_HOST", "127.0.0.1")
MQTT_PORT = int(os.getenv("MQTT_PORT", "1883"))
MQTT_TOPIC = os.getenv("MQTT_TOPIC", "lab3/+/telemetry")
MQTT_CLIENT_ID = os.getenv("MQTT_CLIENT_ID", "lab3-ingest-bridge")
MQTT_USERNAME = os.getenv("MQTT_USERNAME", "")
MQTT_PASSWORD = os.getenv("MQTT_PASSWORD", "")
INGEST_URL = os.getenv("INGEST_URL", "http://127.0.0.1:3000/api/ingest")
INGEST_TOKEN = os.getenv("INGEST_TOKEN", "")


def on_connect(client, userdata, flags, reason_code, properties):
    del userdata, flags, properties
    if reason_code == 0:
        print(f"[bridge] connected to {MQTT_HOST}:{MQTT_PORT}", flush=True)
        client.subscribe(MQTT_TOPIC, qos=0)
    else:
        print(f"[bridge] CONNACK refused: {reason_code}", flush=True)


def on_disconnect(client, userdata, disconnect_flags, reason_code, properties):
    del client, userdata, disconnect_flags, properties
    print(f"[bridge] disconnected: {reason_code}", flush=True)


def on_message(client, userdata, message):
    del client, userdata
    try:
        payload = json.loads(message.payload)
    except (ValueError, UnicodeDecodeError) as exc:
        print(f"[bridge] invalid JSON on {message.topic}: {exc}", flush=True)
        return

    if not isinstance(payload, dict):
        print(f"[bridge] payload is not an object on {message.topic}", flush=True)
        return
    samples = payload.get("samples")
    if not isinstance(samples, list) or not (2 <= len(samples) <= 600):
        print(f"[bridge] invalid samples on {message.topic}", flush=True)
        return

    headers = {"Content-Type": "application/json"}
    if INGEST_TOKEN:
        headers["x-ingest-token"] = INGEST_TOKEN
    try:
        response = requests.post(
            INGEST_URL, json=payload, headers=headers, timeout=10
        )
    except requests.RequestException as exc:
        print(f"[bridge] ingest request failed: {exc}", flush=True)
        return

    if response.status_code == 200:
        prediction = response.json().get("prediction", {})
        print(
            f"[bridge] {payload.get('device_id', 'unknown')} "
            f"{prediction.get('activity', '?')} "
            f"confidence={prediction.get('confidence', '?')}",
            flush=True,
        )
    else:
        print(
            f"[bridge] ingest HTTP {response.status_code}: {response.text[:200]}",
            flush=True,
        )


def main():
    client = mqtt.Client(
        mqtt.CallbackAPIVersion.VERSION2, client_id=MQTT_CLIENT_ID
    )
    if MQTT_USERNAME:
        client.username_pw_set(MQTT_USERNAME, MQTT_PASSWORD)
    client.on_connect = on_connect
    client.on_disconnect = on_disconnect
    client.on_message = on_message
    client.reconnect_delay_set(min_delay=1, max_delay=30)
    try:
        client.connect(MQTT_HOST, MQTT_PORT, keepalive=60)
        client.loop_forever()
    except KeyboardInterrupt:
        client.disconnect()
    except OSError as exc:
        print(f"[bridge] cannot connect: {exc}", file=sys.stderr, flush=True)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
