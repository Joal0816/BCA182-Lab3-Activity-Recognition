# BCA 182 Laboratory Activity 3: Activity Recognition (IoT + ML + RT-Spark)

Department of Computer Applications, MSU-IIT  
Course: BCA 182 Embedded Systems Programming

## Architecture Overview

1. **Edge Node:** RT-Spark (STM32F407ZGT6) with the LSM6DSL over I2C1. FreeRTOS
   tasks collect a 10-sample, approximately 1 s window and publish it as a
   minimal MQTT 3.1.1 JSON message over the RW007 SPI2 Wi-Fi transport.
2. **MQTT broker:** Mosquitto or a managed broker receives
   `lab3/rt-spark-01/telemetry`.
3. **Cloud ingest bridge:** `services/mqtt_bridge/` subscribes to
   `lab3/+/telemetry` and forwards each window to `/api/ingest`.
4. **Cloud ML:** The serverless API extracts the 29-feature window, runs the
   logistic-regression classifier, and stores the prediction in Supabase.
5. **Cloud API:** `api/predictions/latest.ts`, `api/history.ts`, and
   `api/health.ts` serve the PWA and Android client.
6. **Client PWA:** Kinesis OS Progressive Web App built with React, Tailwind,
   and an offline service worker. The Android TWA packaging instructions are in
   `docs/APK_PACKAGING.md`; signed artifacts are in `artifacts/` and the
   Bubblewrap project is in `android-twa/`.

## Firmware transport

The active firmware uses the verified Project 1 RW007 path:

- LSM6DSL: I2C1, PB8/PB9, address `0x6A`
- RW007: SPI2, SCK PB13, MISO PC2, MOSI PC3, CS PF10, RST PG15, INT PG11
- MQTT: plain TCP port 1883 by default; username/password are optional
- Topic: `lab3/rt-spark-01/telemetry`

Create the local credential header before building:

```sh
cd firmware
cp include/secrets.example.h include/secrets.h
# edit include/secrets.h with the local Wi-Fi and broker values
```

`include/secrets.h` is local-only and ignored by Git. Build with:

```sh
pio run -e rt_spark_f407
```

The firmware does not invent sensor samples. If the LSM6DSL read fails, the
window is dropped and the failure is logged. The old synthetic fallback was
removed.

## MQTT ingest bridge

```sh
cd services/mqtt_bridge
python3 -m venv .venv
. .venv/bin/activate
pip install -r requirements.txt
cp env.example .env
# edit .env: broker, INGEST_URL, INGEST_TOKEN
set -a; . ./.env; set +a
python bridge.py
```

The bridge validates the JSON envelope and calls `/api/ingest` with the
`x-ingest-token` header. It is stateless: broker reconnects are automatic, and
the firmware keeps only the latest unsent window.

## Deliverables Index

- `firmware/`: STM32Cube HAL + FreeRTOS firmware, LSM6DSL acquisition, RW007
  transport, and MQTT publisher.
- `services/mqtt_bridge/`: MQTT-to-HTTP ingest bridge.
- `cloud/ml/`: Feature engineering, training script, exported weights
  (`model.json`), and golden validation suite.
- `api/`, `lib/`: Ingestion webhook, prediction, and history REST endpoints plus
  the shared classifier.
- `supabase/migrations/`: Postgres schema for `activity_records`.
- `web/`: Production-grade PWA.
- `docs/`: DNS, architecture, and Android APK packaging instructions.

## Current verification boundary

`pio run -e rt_spark_f407` builds the firmware. No board upload or live broker
connection has been recorded in this workspace. The deployed API is verified:
`/api/health` 200, `/api/ingest` 200, `/api/predictions/latest` 200, and
`/api/history` 200 with a test record. The report is generated from
`docs/BCA182_Lab3_Activity_Recognition_Report.md`; regenerate the PDF after
editing that source.
