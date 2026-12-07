# Laboratory Activity No. 3: Activity Recognition

**Course:** BCA 182 Embedded Systems Programming  
**Platform:** RT-Thread RT-Spark, STM32F407ZGT6  
**Firmware:** STM32Cube HAL + FreeRTOS + PlatformIO  
**Cloud:** MQTT broker -> ingest bridge -> Vercel API -> Supabase  
**Client:** Kinesis OS PWA (TWA packaging instructions in `APK_PACKAGING.md`)

> This Markdown file is the authoritative report source. The PDF in this
> directory is generated from it; regenerate the PDF after editing this file.

## 1. Objective and architecture

The system classifies walk and run motion from the onboard ICM20608 and exposes
the prediction to a mobile client. The data path is:

```
ICM20608 (soft I2C2, PF1/PF0)
  -> FreeRTOS sensor task
  -> 10-sample / 1 s window
  -> MQTT publish (RW007 SPI2)
  -> MQTT broker
  -> services/mqtt_bridge
  -> POST /api/ingest
  -> 29-feature logistic regression
  -> Supabase activity_records
  -> /api/predictions/latest, /api/history
  -> PWA / Android TWA
```

## 2. Firmware

- **Sensor:** ICM20608 on the RT-Spark's soft I2C2 (`SCL PF1`, `SDA PF0`) at
  address `0x68`. The board reports `WHO_AM_I=0xAF` (datasheet `0xAE`); this is
  the same IMU verified on the Project 1 RT-Spark unit. The lab manual names the
  LSM6DSL, but the physical board and the RT-Spark BSP expose the ICM20608.
  The driver sets 10 Hz output, ±4 g accelerometer, and ±1000 dps gyroscope,
  then converts acceleration to `g` and angular velocity to `rad/s`.
- **Sampling:** the sensor task reads one sample every 100 ms. A window is
  exactly 10 samples (approximately 1 s), matching `cloud/ml/train.py` and
  `lib/features.ts`.
- **Failure behavior:** a failed sensor read drops the window, reinitializes the
  bus, and logs the failure. The firmware does not generate synthetic walk/run
  samples.
- **RTOS:** three FreeRTOS tasks: Sensor, Telemetry, and Health. A one-slot
  queue carries the latest window; the telemetry task keeps the newest unsent
  payload.
- **Stack sizing:** on-target runs found and fixed two stack overflows. The
  Sensor and Telemetry payload buffers are static, and the task stacks are 768,
  4096, and 512 words for Sensor, Telemetry, and Health.
- **Transport:** RW007 over SPI2 (SCK PB13, MISO PC2, MOSI PC3, CS PF10, RST
  PG15, INT PG11), lwIP in `NO_SYS` mode, and a minimal MQTT 3.1.1 client.
  The client sends CONNECT, PUBLISH QoS 0, and PINGREQ, and consumes
  CONNACK/PINGRESP.
- **Topic:** `lab3/rt-spark-01/telemetry`. Payload:
  `{"device_id","seq","samples":[{"ax","ay","az","gx","gy","gz"}]}`.
- **Build:** `pio run -e rt_spark_f407` passes. PlatformIO reports 71,572 bytes
  RAM and 64,832 bytes flash.

## 3. Cloud classifier and API

- **Dataset:** Kaggle `vmalyi/run-or-walk`, 88,588 records, acceleration in
  `g` including gravity, gyroscope in `rad/s`.
- **Features:** 29 values from `lib/features.ts`: 6 axis means, 6 axis
  standard deviations, 4 acceleration-magnitude statistics, 4
  gyroscope-magnitude statistics, 6 peak-to-peak ranges, and 3 axis
  correlations.
- **Model:** standardized logistic regression in `lib/model.json`. The
  training metrics in `cloud/ml/metrics.json` report 0.99978 accuracy on the
  held-out split. These are benchmark metrics, not a live-board accuracy claim.
- **API:** `POST /api/ingest` validates the window, classifies it, and inserts
  the record. `GET /api/predictions/latest`, `GET /api/history`, and
  `GET /api/health` serve the client. `x-ingest-token` is required when
  `INGEST_TOKEN` is configured.
- **Bridge:** `services/mqtt_bridge` subscribes to `lab3/+/telemetry` and
  forwards each payload to `/api/ingest`. A GitHub Actions runner
  (`.github/workflows/mqtt-bridge.yml`) performs the same subscription in the
  cloud for demos; dispatch it with `gh workflow run mqtt-bridge.yml`.

## 4. Client

The PWA polls the latest prediction every 1.5 s and displays the live activity,
confidence, probabilities, and a 20-item history. It includes a phone-motion
test mode that posts a 10-sample window to `/api/ingest`.

The TWA/APK packaging procedure is documented in `docs/APK_PACKAGING.md`.
Signed artifacts are `artifacts/kinesis-bca182-lab3.apk` and
`artifacts/kinesis-bca182-lab3.aab`; the Bubblewrap project is in
`android-twa/`. The package is `tech.joalvergs.kinesis`, version 1, min SDK 24.
The APK signature v2/v3 verification passed; its SHA-256 is
`1c76429c28f01b2a724c2fb319dff4af266eab3040824688f4bf3ee47cd9bcd8`, and
`/.well-known/assetlinks.json` serves the matching certificate fingerprint.
The APK was installed over adb on a Samsung SM-A175F (Galaxy A17), the package
`tech.joalvergs.kinesis` is present, and the TWA launched and displayed
`rt-spark-01` WALK at 100.0% confidence.

## 5. Verification and limitations

- `pio run -e rt_spark_f407` passes at 64,832 bytes flash and 71,572 bytes RAM.
- `python -m py_compile services/mqtt_bridge/bridge.py` passes.
- **Sensor hardware (2026-12-07):** the image was flashed over ST-Link on
  `COM7`. The boot log reports `ICM20608 ready WHO_AM_I=0xAF PWR1=0x01
  ACCEL=0x08 GYRO=0x10`; after one second at rest, `ax=-0.303 ay=-0.461
  az=0.914 gx=0.000 gy=-0.009 gz=-0.004` (|a| ≈ 1.07 g), and
  `[SENSOR] window 9 queued`.
- **Cloud bridge (2026-12-07):** GitHub Actions runs `47765104040` and
  `47825193525` connected to `broker.emqx.io`. A test window was stored as
  `bridge-selftest / walk / 0.9996`; the board path then stored 59
  `rt-spark-01` windows, with the latest prediction `walk` at 0.9989.
- **Board-to-cloud (2026-12-07):** the board joined the configured 2.4 GHz
  network, obtained `192.168.1.7`, and connected to MQTT. The module MAC
  (`FC:58:4A:A6:E5:06`) is now copied into `netif->hwaddr` before DHCP, and the
  768/4096/512-word task stacks ran without overflow.
- **Client hardware (2026-12-07):** the signed APK installed over adb on a
  Samsung SM-A175F and launched as a TWA. The phone displayed Node
  `rt-spark-01`, WALK, 100.0% confidence, and a 20-record Telemetry Feed.
- This report reflects the current source tree; regenerate the PDF after edits.
