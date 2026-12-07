# Android APK Generation Guide (Bubblewrap / TWA & Capacitor)

The Kinesis PWA satisfies all Progressive Web App criteria (installable manifest, service worker caching offline shell, responsive viewports, maskable icons, and valid asset links).

## Current status

- Live PWA: `https://kinesis.joalvergs.tech/` returns HTTP 200.
- Live health: `https://kinesis.joalvergs.tech/api/health` returns HTTP 200.
- Live asset links: `https://kinesis.joalvergs.tech/.well-known/assetlinks.json` is served and contains package `tech.joalvergs.kinesis`.
- The live API is verified end-to-end: `/api/health` 200, `/api/ingest` 200,
  `/api/predictions/latest` 200, and `/api/history` 200 with a test record.
- Signed APK and AAB: `artifacts/kinesis-bca182-lab3.apk` and
  `artifacts/kinesis-bca182-lab3.aab`.
- Package `tech.joalvergs.kinesis`, version `1`, min SDK 24.
- Signing certificate SHA-256:
  `A0:BA:18:D6:01:47:54:3F:5D:FC:92:36:F6:77:55:3F:96:B4:3B:E1:EB:9B:62:73:3F:BA:8C:8F:C7:27:8E:28`.
  The matching asset-links value replaces the old fingerprint; deploy it with
  the site.
- APK signature v2 and v3 verification passed. The APK was installed over adb
  on a Samsung SM-A175F (Galaxy A17); the package is present and the TWA
  launched, showing `rt-spark-01` WALK at 100.0% confidence.

## Install the signed APK

1. Copy `artifacts/kinesis-bca182-lab3.apk` to the phone (USB, cloud drive, or
   `adb`).
2. Allow installs from the file manager or browser used to open the APK.
3. Open the installed `Kinesis` app; it loads `https://kinesis.joalvergs.tech`
   and shows the live prediction and history.

With USB debugging enabled, the direct path is:

```sh
adb install -r artifacts/kinesis-bca182-lab3.apk
adb shell pm list packages | grep tech.joalvergs.kinesis
adb shell monkey -p tech.joalvergs.kinesis 1
```

Physical-device installation and launch were verified on the Samsung SM-A175F:
the package is present and the TWA displayed `rt-spark-01` WALK.

## Method 1: Google Bubblewrap CLI (Trusted Web Activity - Recommended)

Bubblewrap compiles the PWA directly into an Android Studio APK / AAB container using Google's official Trusted Web Activity standard:

```bash
# 1. Install Bubblewrap CLI
npm install -g @bubblewrap/cli

# 2. Initialize from the deployed PWA domain
bubblewrap init --manifest https://kinesis.joalvergs.tech/manifest.webmanifest

# 3. Build APK
bubblewrap build
```

This generates `app-release-signed.apk` ready for sideloading on your Android device.

## Method 2: PWABuilder (Zero Toolchain)
1. Navigate to [PWABuilder.com](https://www.pwabuilder.com/)
2. Enter your live domain: `https://kinesis.joalvergs.tech`
3. Click **Package for Android** -> Download Signed APK package.
