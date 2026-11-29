#!/bin/sh
# Host unit tests for the RP2350 MIDI router. Needs a C++17 compiler.
set -e
cd "$(dirname "$0")"
OUT="${TMPDIR:-/tmp}/arduinoboy_test_midi_router"
c++ -std=c++17 -Wall -Wno-unused-function -I stubs -o "$OUT" test_midi_router.cpp
"$OUT"
