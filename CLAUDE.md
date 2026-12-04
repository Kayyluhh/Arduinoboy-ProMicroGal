# CLAUDE.md — ProMicroGal, RP2350 branch

Arduinoboy firmware, ported from the ATmega32U4 Pro Micro to the RP2350, with TRS MIDI, USB-MIDI
device, a USB MIDI host port, optional BLE-MIDI and a NeoPixel. Two boards are supported, chosen by
the `RP_HW` build flag: the **Waveshare RP2350-Zero** (`RP_HW_ZERO`, current bring-up target) and the
**Waveshare RP2350B-Plus-W** (`RP_HW_PLUS_W`, prototype #1). The `RP2350` branch holds this port;
`master` is the working Pro Micro build.

## Documents (read these first)
- `docs/RP2350_SPEC.md`: design spec covering hardware blocks, GPIO map, the Zero build (§4.12), the planned WIDI Core Bluetooth (§4.13), firmware design, implementation phases (§6A), bring-up tests (§7) and open items (§8).
- `docs/RP2350_BOM.md`: parts, with a master ordering list and the prototype's as-built values.
- `docs/RP2350_BRINGUP_CHECKLIST.html`: bench procedure for T0–T11, with the firmware to flash for each test.
- `docs/RP2350_ZERO_WIREMAP.md` (Zero) and `docs/RP2350_WIREMAP.md` (Plus-W): every net and every component pin, with the net-label/bus naming scheme for the new schematic. **Generated:** edit `tools/wiremap.py` (shared circuits in `COMPONENTS`, the module and per-board notes in `PROFILES`) and run `python3 tools/wiremap.py`; it fails if a net has only one connection.
- `ProMicroGal_KiCad/`: the existing Pro Micro schematic. The RP2350 PCB isn't drawn yet.

## Build
PlatformIO, arduino-pico core (earlephilhower). Each env sets `-DRP_HW=...` to pick the board's pin
defaults in `Board_RP2350.h`; a new board is a new profile there plus an env.

| Env | What | Command |
|---|---|---|
| `rp2350_zero` | RP2350-Zero: TRS + USB-MIDI device + USB host. No Bluetooth (the WIDI Core comes later, phase W). Flash set to 2 MB. | `pio run -e rp2350_zero` |
| `rp2350_zero_debug` | Same + bring-up diagnostics (`RP_DEBUG=1`) | `pio run -e rp2350_zero_debug`, then `pio device monitor -b 115200` |
| `rp2350b_plus_w` | Normal firmware: TRS + USB-MIDI device + USB host | `pio run -e rp2350b_plus_w` |
| `rp2350b_plus_w_debug` | Same + bring-up diagnostics on USB serial (`RP_DEBUG=1`) | `pio run -e rp2350b_plus_w_debug`, then `pio device monitor -b 115200` |
| `rp2350b_plus_w_ble` | Same + BLE-MIDI (`PIO_FRAMEWORK_ARDUINO_ENABLE_BLUETOOTH`) | `pio run -e rp2350b_plus_w_ble` |

- Flash: add `-t upload`, or copy `.pio/build/<env>/firmware.uf2` to the board's USB drive (hold BOOT while plugging in).
- BLE + diagnostics: `PLATFORMIO_BUILD_FLAGS="-DRP_DEBUG=1" pio run -e rp2350b_plus_w_ble`.
- `promicro` and `teensy31` envs are the old boards. Their platforms come from the PlatformIO registry.
- **Host unit tests** (no hardware): `test_host/run.sh` covers the MIDI router, USB host power logic, PIO/DMA choice, BLE-MIDI codec and the hardware profiles (pin defaults, and configurations that must not compile). Run them after touching any of that code. They must all pass.

### Cloud sessions
The PlatformIO registry (`api.registry.platformio.org`) has been blocked by the network policy here. GitHub and PyPI work. So:
- the RP2350 env avoids registry packages: NeoPixel comes from GitHub at a pinned tag, and Pico-PIO-USB is vendored in `lib/`;
- if PlatformIO asks for `tool-scons`, install SCons from PyPI and register it as `~/.platformio/packages/tool-scons` (a `package.json`, a `.piopm` with version `4.41101.0`, and `scons.py` calling `SCons.Script.main()`);
- `promicro`/`teensy31` can't be built there, so say so rather than claiming they build.

## Source map (`Arduinoboy/`)
- `Arduinoboy.ino`, `Mode*.ino`, `Led_Functions.ino`, `Memory_Functions.ino`, `UsbMidi.ino`: original Arduinoboy, shared by all boards. Keep changes there minimal and `#ifdef`-guarded.
- `Board_RP2350.h`: the hardware profiles (`RP_HW`) and GPIO map (`RP_PIN_*`, all `#ifndef`-overridable from `platformio.ini`; −1 = not fitted, status LED only), the `GB_SET` masked write with a minimum pulse width, the `pinMode`/`digitalWrite` hook macros, shared types, and core0/core1 rings.
- `Board_RP2350.ino`: `boardInit()`, clock-direction (SN74LVC1T45 DIR) switching, and the six virtual LEDs rendered on the NeoPixel.
- `MidiRouter_RP2350.ino`: `RpMidiPort`, which `serial` points to. It merges TRS, USB device, USB host and BLE into complete messages (per-source parsers, one clock source at a time), sends generated MIDI to TRS, USB, the host port and BLE, and provides `midiThru()` (TRS only).
- `UsbHost_RP2350.ino`: core1 (`setup1`/`loop1`). PIO-USB host on a PIO block and DMA channel chosen at start-up, MIDI host callbacks, EN/FAULT power state machine, and the settings commit done on core1.
- `BleMidiCodec.h` + `BleMidi_RP2350.cpp`: BLE-MIDI packet codec and BLE glue.
- `Debug_RP2350.ino`: `RP_DEBUG` diagnostics, printed from core0's idle path only.
- `lib/Pico-PIO-USB/`: vendored 0.7.3 (MIT), without its `depends=` on a second TinyUSB copy.

## Rules that are easy to break
1. **Types in function signatures go in a header.** PlatformIO's `.ino` step declares every function near the top, before types defined later in a sketch file. It also scans `#define`s without honouring `#if`, so the "'GB_SET' redefined" warnings during "Converting Arduinoboy.ino" are harmless.
2. **Anything that includes BTstack (`btstack.h`) goes in a `.cpp`.** BTstack and TinyUSB both define `hid_report_type_t`, and all `.ino` files compile as one unit.
3. **Never hard-code a PIO block or DMA channel.** On the Plus-W the radio starts before `setup()` (variant init). It takes PIO2, with the pin window moved to GPIO16–47, plus two DMA channels. NeoPixel claims PIO0 in its constructor.
4. **Save settings with `EEPROM_COMMIT()`, never `EEPROM.commit()`.** The commit pauses the other core, and core1 can be mid PIO-USB transfer. While the host runs, core1 does the commit.
5. **Keep timing-critical code clean.** No printing, USB calls or NeoPixel updates inside the Game Boy bit-bang paths. Core0 runs the modes and core1 runs the USB host.
6. **Echo received bytes with `midiThru(b)`.** `serial->write()` is for generated MIDI, which also goes to USB, the host port and BLE.
7. **Pins only through `RP_PIN_*`.** A `static_assert` rejects two functions on one GPIO. USB host D− is always D+ + 1. On the Zero, GP8/GP9/GP14/GP15 are reserved for the WIDI Core (a host test checks it).
8. **Keep the other boards compiling.** Guard RP2350 code with `USE_RP2350` / `ARDUINO_ARCH_RP2040`, and give new hooks a no-op default for other boards (as `EEPROM_COMMIT` and `midiThru` have).

## Working agreements
- **Mark where each claim comes from.** The spec tags statements `[DS]` (datasheet/source checked), `[CODE]`, `[EST]` (estimate) or **verify** (not yet checked). Keep doing that, cite the datasheet section or file, and say "I don't know" rather than guess.
- **Nothing has run on hardware until a T-test passes.** Report "compiles / host tests pass" and "works on the board" separately.
- **Update `docs/RP2350_SPEC.md` (phase table, build notes) and the BOM** whenever the hardware assumptions change.
- **When adding logic to the router, host power code or codec, add host tests**, and check they fail when the code is deliberately broken.
