# BCA 182 Laboratory Activity 3: Activity Recognition (IoT + ML + RT-Spark)

Department of Computer Applications, MSU-IIT  
Course: BCA 182 Embedded Systems Programming

## Architecture Overview

1. **Edge Node:** RT-Spark (STM32F407ZGT6) with the ICM20608 over soft I2C2
   (SCL PF1, SDA PF0). FreeRTOS tasks collect a 10-sample, approximately 1 s
   window and publish it as a minimal MQTT 3.1.1 JSON message over the RW007
   SPI2 Wi-Fi transport.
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

- ICM20608: soft I2C2, SCL PF1, SDA PF0, address `0x68` (the board reports
  `WHO_AM_I=0xAF`; the datasheet value is `0xAE`)
- Sample rate/full scale: 10 Hz, ±4 g accelerometer, ±1000 dps gyroscope;
  output in `g` and `rad/s`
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

The firmware does not invent sensor samples. If the ICM20608 read fails, the
window is dropped, the bus is reinitialized, and the failure is logged. The old
synthetic fallback was removed.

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

### Cloud bridge runner

For a board demo without a local process, start the GitHub Actions runner:

```sh
gh workflow run mqtt-bridge.yml
```

The workflow subscribes to `broker.emqx.io:1883` and forwards every
`lab3/+/telemetry` window to `https://kinesis.joalvergs.tech/api/ingest`. It runs
for up to 350 minutes per dispatch; trigger it before the demo. The local
`python bridge.py` path remains the fallback.

## Deliverables Index

- `firmware/`: STM32Cube HAL + FreeRTOS firmware, ICM20608 acquisition, RW007
  transport, and MQTT publisher.
- `services/mqtt_bridge/`: MQTT-to-HTTP ingest bridge.
- `cloud/ml/`: Feature engineering, training script, exported weights
  (`model.json`), and golden validation suite.
- `api/`, `lib/`: Ingestion webhook, prediction, and history REST endpoints plus
  the shared classifier.
- `supabase/migrations/`: Postgres schema for `activity_records`.
- `web/`: Production-grade PWA.
- `docs/`: DNS, architecture, and Android APK packaging instructions.
- `docs/BCA182_Lab3_Activity_Recognition_Report.pdf`: final laboratory
  report.
- `docs/BCA182_Lab3_Submission_and_Demo_Guide.pdf`: submission checklist,
  demo script, and embedded phone evidence.
- `docs/BCA182_Lab3_Complete_Submission.pdf`: report plus guide in one PDF.
- `docs/lab3_twa2.png` and `docs/lab3_history.png`: phone evidence used in the
  guide.

## Current verification boundary

`pio run -e rt_spark_f407` passes at 64,832 bytes flash and 71,572 bytes RAM.
The firmware was flashed over ST-Link and the onboard ICM20608 was verified at
`WHO_AM_I=0xAF` on soft I2C2; 10 Hz windows are queued and the first stationary
sample reads approximately 1.07 g with gyro noise around 0.01 rad/s.

The deployed API is verified: `/api/health` 200, `/api/ingest` 200,
`/api/predictions/latest` 200, and `/api/history` 200. A test window published
to `lab3/bridge-selftest/telemetry` reached the GitHub Actions bridge, was
classified, and was stored as `bridge-selftest / walk / 0.9996`.

The local `firmware/include/secrets.h` is configured for a 2.4 GHz network. The
board joined it, obtained `192.168.1.7`, connected MQTT, and stored live
`rt-spark-01` predictions (latest `walk` 0.9989). The two on-target stack
overflows are fixed, and the module MAC is now copied into `netif->hwaddr`
before DHCP; DHCP succeeded immediately after that fix. The signed APK was
installed over adb on a Samsung SM-A175F (Galaxy A17); the TWA launched and
showed `rt-spark-01` WALK at 100.0% confidence with a 20-record Telemetry Feed. The report is generated from
`docs/BCA182_Lab3_Activity_Recognition_Report.md`; regenerate the PDF after
editing that source.
