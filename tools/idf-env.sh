#!/usr/bin/env bash
#
# ============================================================
#        APPLE II Emulator for ESP32-TTGO-VGA
#   (C) 2026 Reinaldo Torres / CoCo Byte Club
#   https://github.com/reyco2000/ESP32-TTGO-VGA_AppleII_Emulator
#   MIT License
# ============================================================
#  File   : idf-env.sh
#  Module : Sourced by the other scripts: puts idf.py and esptool on
#           PATH when they are not there yet.
# ============================================================

if ! command -v idf.py >/dev/null || [ -z "${IDF_PATH:-}" ]; then
  idf="${IDF_PATH:-$(ls -d "$HOME"/esp/esp-idf* 2>/dev/null | sort -V | tail -1)}"
  [ -f "$idf/export.sh" ] || { echo "error: ESP-IDF not found; set IDF_PATH" >&2; exit 1; }
  . "$idf/export.sh" >/dev/null || { echo "error: $idf/export.sh failed; run its install.sh" >&2; exit 1; }
fi
