#!/usr/bin/env bash
#
# ============================================================
#        APPLE II Emulator for ESP32-TTGO-VGA
#   (C) 2026 Reinaldo Torres / CoCo Byte Club
#   https://github.com/reyco2000/ESP32-TTGO-VGA_AppleII_Emulator
#   MIT License
# ============================================================
#  File   : flash-parts.sh
#  Module : Flashes a build's parts at their own offsets, so NVS
#           (saved machine, keyboard layout, speed) survives. The
#           merged release image written at 0x0 wipes it.
# ============================================================
#
# Usage:  tools/flash-parts.sh <build dir> [port]
#
set -euo pipefail

DIR="${1:?usage: tools/flash-parts.sh <build dir> [port]}"
PORT="${2:-/dev/ttyACM0}"
. "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/idf-env.sh"

cd "$DIR"
esptool --chip esp32 --port "$PORT" --baud 921600 write-flash @flash_args
