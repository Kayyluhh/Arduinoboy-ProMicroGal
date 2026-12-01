#!/bin/sh
# Host unit tests for the RP2350 MIDI router, USB host-port power logic,
# BLE-MIDI codec and hardware profiles.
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

# Hardware profiles (Board_RP2350.h): each profile's pin defaults...
CXX="c++ -std=c++17 -Wall -Wno-unused-function -Wno-unused-variable -I stubs"
for hw in RP_HW_PLUS_W RP_HW_ZERO; do
  echo "== test_profiles ($hw)"
  $CXX -DRP_HW=$hw -o "$OUT/test_profiles_$hw" test_profiles.cpp
  "$OUT/test_profiles_$hw" || status=1
done
# ...and configurations the compile-time checks must reject.
echo "== test_profiles (must not compile)"
bad=0
for flags in "-DRP_HW=RP_HW_ZERO -DRP_PIN_BUTTON=6" \
             "-DRP_HW=RP_HW_ZERO -DARDUINO_WAVESHARE_RP2350B_PLUS_W" \
             "-DRP_HW=RP_HW_PLUS_W -DARDUINO_WAVESHARE_RP2350_ZERO" \
             "-DRP_HW=RP_HW_ZERO -DENABLE_BLE" \
             "-DRP_HW=3"; do
  if $CXX $flags -fsyntax-only test_profiles.cpp 2>/dev/null; then
    echo "FAIL: compiled with $flags"; bad=$((bad + 1)); status=1
  fi
done
echo "5 checks, $bad failures"
exit $status
