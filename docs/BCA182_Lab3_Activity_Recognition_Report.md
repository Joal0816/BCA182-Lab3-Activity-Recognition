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
- **Build:** `pio run -e rt_spark_f407` passes. PlatformIO reports 69,972 bytes
  RAM and 64,776 bytes flash.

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
Physical-device installation was not performed in this workspace.

## 5. Verification and limitations

- `pio run -e rt_spark_f407` passes at 64,776 bytes flash and 69,972 bytes RAM.
- `python -m py_compile services/mqtt_bridge/bridge.py` passes.
- **Sensor hardware (2026-12-07):** the image was flashed over ST-Link on
  `COM7`. The boot log reports `ICM20608 ready WHO_AM_I=0xAF PWR1=0x01
  ACCEL=0x08 GYRO=0x10`; after one second at rest, `ax=-0.303 ay=-0.461
  az=0.914 gx=0.000 gy=-0.009 gz=-0.004` (|a| ≈ 1.07 g), and
  `[SENSOR] window 9 queued`.
- **Cloud bridge (2026-12-07):** GitHub Actions run `47765104040` connected to
  `broker.emqx.io`; a test window published to
  `lab3/bridge-selftest/telemetry` was stored as `bridge-selftest / walk /
  0.9996` by the live Vercel/Supabase API.
- **Still pending:** the local `secrets.h` is configured for a 2.4 GHz hotspot,
  but that hotspot was not visible during the verification window; the RW007
  join/DHCP did not complete and no `rt-spark-01` row exists yet. The firmware
  now copies the module MAC into `netif->hwaddr` before DHCP and uses the larger
  task stacks above. Physical APK installation on a phone is also unverified.
- This report reflects the current source tree; regenerate the PDF after edits.
