#!/usr/bin/env bash
#
# ============================================================
#        APPLE II Emulator for ESP32-TTGO-VGA
#   (C) 2026 Reinaldo Torres / CoCo Byte Club
#   https://github.com/reyco2000/ESP32-TTGO-VGA_AppleII_Emulator
#   MIT License
# ============================================================
#  File   : run-netcfg-tests.sh
#  Module : Builds and runs the host-side test of the network
#           settings file (tests/host/netcfg_test.cpp against
#           src/Net/NetConfig.h, which needs no board).
# ============================================================
#
# Usage:  tests/host/run-netcfg-tests.sh
#
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
BUILD="$HERE/build"

mkdir -p "$BUILD"

echo "==> Building netcfg_test"
g++ -std=gnu++17 -O1 -Wall -I "$ROOT/src/Net" \
  -o "$BUILD/netcfg_test" "$HERE/netcfg_test.cpp"

"$BUILD/netcfg_test"
