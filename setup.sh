#!/bin/bash
set -e

echo "========================================"
echo "  Flappy Bird Android Build Setup"
echo "========================================"

# ── 1. Install Java 17 ────────────────────────────────────────────────────────
echo "[1/5] Installing Java 17..."
sudo apt-get update -qq
sudo apt-get install -y -qq openjdk-17-jdk unzip wget

# ── 2. Install Android command-line tools ─────────────────────────────────────
echo "[2/5] Installing Android SDK command-line tools..."
ANDROID_SDK=/usr/local/lib/android/sdk
sudo mkdir -p $ANDROID_SDK/cmdline-tools

CMDLINE_URL="https://dl.google.com/android/repository/commandlinetools-linux-11076708_latest.zip"
wget -q $CMDLINE_URL -O /tmp/cmdtools.zip
sudo unzip -q /tmp/cmdtools.zip -d /tmp/cmdtools_extracted
sudo mv /tmp/cmdtools_extracted/cmdline-tools $ANDROID_SDK/cmdline-tools/latest

export ANDROID_HOME=$ANDROID_SDK
export PATH=$PATH:$ANDROID_SDK/cmdline-tools/latest/bin:$ANDROID_SDK/platform-tools

# ── 3. Accept licences & install NDK ─────────────────────────────────────────
echo "[3/5] Installing NDK and build tools (this takes ~2 min)..."
yes | sdkmanager --licenses > /dev/null 2>&1
sdkmanager "platform-tools" "platforms;android-34" "build-tools;34.0.0" \
           "ndk;25.2.9519653" "cmake;3.22.1" --sdk_root=$ANDROID_SDK

# ── 4. Write local.properties ─────────────────────────────────────────────────
echo "[4/5] Writing local.properties..."
NDK_VER="25.2.9519653"
cat > local.properties <<EOF
sdk.dir=$ANDROID_SDK
ndk.dir=$ANDROID_SDK/ndk/$NDK_VER
EOF

# ── 5. Build APK ─────────────────────────────────────────────────────────────
echo "[5/5] Building APK..."
chmod +x gradlew
./gradlew assembleRelease

APK=$(find . -name "*.apk" | head -1)
echo ""
echo "========================================"
echo "  BUILD COMPLETE!"
echo "  APK: $APK"
echo "========================================"
echo ""
echo "Download it from the Codespaces file explorer,"
echo "transfer to your phone, and install!"
