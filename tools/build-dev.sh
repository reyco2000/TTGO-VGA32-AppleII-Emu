#!/usr/bin/env bash
#
# ============================================================
#        APPLE II Emulator for ESP32-TTGO-VGA
#   (C) 2026 Reinaldo Torres / CoCo Byte Club
#   https://github.com/reyco2000/ESP32-TTGO-VGA_AppleII_Emulator
#   MIT License
# ============================================================
#  File   : build-dev.sh
#  Module : Development build into a folder of its own, so several
#           variants can sit side by side. Not for releases.
# ============================================================
#
# Usage:  tools/build-dev.sh <out dir> [-DNAME=VALUE ...]
#   the options are listed at the top of CMakeLists.txt, e.g.
#   tools/build-dev.sh build/perf -DPERF_TRACE=1
#
set -euo pipefail

OUT="${1:?usage: tools/build-dev.sh <out dir> [-DNAME=VALUE ...]}"
shift
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"
. "$ROOT/tools/idf-env.sh"

# sdkconfig goes into the build folder too: always sdkconfig.defaults, never
# what some earlier menuconfig left in the repository
idf.py -C "$ROOT" -B "$OUT" -DSDKCONFIG="$OUT/sdkconfig" "$@" build
