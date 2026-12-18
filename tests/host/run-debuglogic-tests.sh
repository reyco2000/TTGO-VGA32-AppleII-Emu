#!/usr/bin/env bash
#
# ============================================================
#        APPLE II Emulator for ESP32-TTGO-VGA
#   (C) 2026 Reinaldo Torres / CoCo Byte Club
#   https://github.com/reyco2000/ESP32-TTGO-VGA_AppleII_Emulator
#   MIT License
# ============================================================
#  File   : run-debuglogic-tests.sh
#  Module : Builds and runs the host-side test of the HTTP API
#           logic (tests/host/debuglogic_test.cpp against
#           src/Net/DebugLogic.h and WifiLogic.h, no board).
# ============================================================
#
# Usage:  tests/host/run-debuglogic-tests.sh
#
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
BUILD="$HERE/build"

mkdir -p "$BUILD"

echo "==> Building debuglogic_test"
g++ -std=gnu++17 -O1 -Wall -I "$ROOT/src/Net" \
  -o "$BUILD/debuglogic_test" "$HERE/debuglogic_test.cpp"

"$BUILD/debuglogic_test"
