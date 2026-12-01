#!/bin/sh
# Build a release: firmware.bin + manifest.json in dist/, ready to attach to a GitHub release.
# Usage: tools/release.sh 1.0.1 https://github.com/USER/REPO/releases/download/v1.0.1/firmware.bin
set -e
VER="$1"; URL="$2"
[ -n "$VER" ] && [ -n "$URL" ] || { echo "usage: $0 VERSION FIRMWARE_URL"; exit 1; }
cd "$(dirname "$0")/.."
sed -i '' "s/-DFW_VERSION=\\\\\"[^\\\\]*\\\\\"/-DFW_VERSION=\\\\\"$VER\\\\\"/" platformio.ini
grep FW_VERSION platformio.ini
~/.platformio/penv/bin/pio run
mkdir -p dist
cp .pio/build/hotspot/firmware.bin dist/firmware.bin
printf '{"version":"%s","url":"%s"}\n' "$VER" "$URL" > dist/manifest.json
cat dist/manifest.json
echo "Upload dist/firmware.bin and dist/manifest.json as assets of release v$VER."
