#!/usr/bin/env bash
#
# ============================================================
#        APPLE II Emulator for ESP32-TTGO-VGA
#   (C) 2026 Reinaldo Torres / CoCo Byte Club
#   https://github.com/reyco2000/ESP32-TTGO-VGA_AppleII_Emulator
#   MIT License
# ============================================================
#  File   : build-firmware.sh
#  Module : Builds release firmware with ESP-IDF, merges the
#           bootloader / partition table / otadata / app images
#           into one flashable file at offset 0x0, and writes
#           SHA256 checksums. Output lands in build/, with the
#           final image named ESP32-AppleII-v<version>.bin. Then
#           builds the ESP32_Bootloader flavour too, via
#           tools/package-bootloader.sh, into build/sdcard/AppleII/.
# ============================================================
#
# Usage:  tools/build-firmware.sh [output-dir]
#
# src/Version.h is the single source of truth for the released firmware
# version; bump FW_VERSION_STR there for a new release, and the ABOUT page in
# the supervisor menu and this script stay in step. Override for a one-off
# build with:
#   FW_VERSION=0.3.0-rc1 tools/build-firmware.sh
#
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT_DIR="${1:-$ROOT/build}"
VERSION_H="$ROOT/src/Version.h"
FW_VERSION="${FW_VERSION:-$(sed -n 's/.*FW_VERSION_STR[[:space:]]*"\([^"]*\)".*/\1/p' "$VERSION_H")}"
[ -n "$FW_VERSION" ] || { echo "error: could not read FW_VERSION_STR from $VERSION_H"; exit 1; }
RELEASE_NAME="ESP32-AppleII-v$FW_VERSION"

echo "==> Cleaning $OUT_DIR"
rm -rf "$OUT_DIR"
mkdir -p "$OUT_DIR"
OUT_DIR="$(cd "$OUT_DIR" && pwd)"       # later steps cd elsewhere

echo "==> Building ESP32-AppleII v$FW_VERSION"
# always from scratch, in a folder the cleanup above emptied
WORK="$OUT_DIR/standalone"
"$ROOT/tools/build-dev.sh" "$WORK"

. "$ROOT/tools/idf-env.sh"
echo "==> Merging into single-file image: $RELEASE_NAME.bin"
( cd "$WORK" && esptool --chip esp32 merge-bin -o "$OUT_DIR/$RELEASE_NAME.bin" @flash_args )

# The application on its own carries the version too; the remaining pieces
# are version-neutral.
cp "$WORK/apple2.bin" "$OUT_DIR/$RELEASE_NAME-app.bin"
cp "$WORK/bootloader/bootloader.bin" "$WORK/partition_table/partition-table.bin" \
   "$WORK/ota_data_initial.bin" "$OUT_DIR/"
rm -rf "$WORK"                          # build intermediates

# The SD-card flavour for ESP32_Bootloader: the same sources built with
# -DBUILD_TARGET=1. Its version.txt comes from git describe, so tag a release
# before running this.
echo "==> ESP32_Bootloader build"
OUT_DIR="$OUT_DIR" "$ROOT/tools/package-bootloader.sh"
rm -rf "$OUT_DIR/bootloader"            # build intermediates; the package is in sdcard/

echo "==> Checksums"
# firmware.bin and version.txt are listed without their folder: they are
# release assets too, and get downloaded side by side with the rest.
( cd "$OUT_DIR" && sha256sum ./*.bin > SHA256SUMS )
( cd "$OUT_DIR/sdcard/AppleII" && sha256sum firmware.bin version.txt >> "$OUT_DIR/SHA256SUMS" )
cat "$OUT_DIR/SHA256SUMS"

echo
echo "Firmware v$FW_VERSION ready in $OUT_DIR"
echo "  flash $RELEASE_NAME.bin at offset 0x0"
echo "  or copy $OUT_DIR/sdcard/AppleII/ to the SD card root for ESP32_Bootloader"
ls -la "$OUT_DIR" "$OUT_DIR"/sdcard/*
