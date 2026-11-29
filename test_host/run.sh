#!/bin/sh
# Host unit tests for the RP2350 MIDI router and USB host-port power logic.
# Needs a C++17 compiler. These test the logic, not the USB hardware.
set -e
cd "$(dirname "$0")"
OUT="${TMPDIR:-/tmp}/arduinoboy_host_tests"
mkdir -p "$OUT"
status=0
for t in test_midi_router test_power test_ble_midi; do
  echo "== $t"
  c++ -std=c++17 -Wall -Wno-unused-function -Wno-unused-variable -I stubs -o "$OUT/$t" "$t.cpp"
  "$OUT/$t" || status=1
done
exit $status
