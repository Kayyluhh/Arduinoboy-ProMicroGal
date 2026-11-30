# Session Handoff — SJ1 5V Fix Confirmed, DIN Input Unsolved, Switching to Arduino Nano

**Date:** 2026-09-22 06:02 AM PDT
**Branch:** `fix/usb-midi-nonblocking`
**Repo:** local clone of `thikness/Arduinoboy-ProMicroGal` (public fork of `trash80/Arduinoboy`). Kayla (`Kayyluhh`) has READ-only on origin — nothing pushed.

---

## 1. Summary

Long, grinding hardware-debug session. The **SJ1 bridge fixed the power problem** (VCC now ~5 V, confirmed) and that resolved the freezes and out-of-spec 16 MHz-at-3.3 V behavior. **USB → mGB → Game Boy works.** But **DIN MIDI input was never made to work** and its root cause was not found: the opto output pulses electrically and reads 0 Ω to the RX pin, yet Serial1 receives zero bytes. Moving the opto to a fresh breadboard did not change it. Kayla is **abandoning the Pro Micro and ordering an Arduino Nano** (the original Arduinoboy target) to rely on human troubleshooting. This session's AI assistance was poor (see Self-Audit) and contributed to the decision.

---

## 2. Work Done

### Hardware (by Kayla)
- **Bridged SJ1** on the Pro Micro → bypasses the onboard 3.3 V regulator, ties RAW→VCC. **VCC confirmed ~5 V** (was 3.3 V). This is the real fix for the instability/freezes. (SparkFun silkscreen: "Closed for 5V Board / Open for 3.3V Board".)
- **A1/A2 link-cable swap** (earlier) → made mGB receive over USB. Keep it.
- Confirmed opto (U1 H11L1M): pin 6 (VCC) = 5 V, pin 5 (GND) = 0.006 V vs board GND, pin 4 (VO) pulls to ~0 V referenced to opto GND when MIDI streams, and **0 Ω between opto pin 4 and the RX pin**.
- **Moved the opto to a completely fresh breadboard** and re-ran the DIN test → **same failure.**

### Firmware
- **Commit `bb38ca6`** (branch `fix/usb-midi-nonblocking`): guards `MidiUSB.sendMIDI()`/`flush()` behind `USBDevice.configured()` via `sendUsbMidiPacket()` in `Arduinoboy/UsbMidi.ino`, applied across `Arduinoboy/Mode_LSDJ_Midiout.ino` (9 sites) and `Arduinoboy/Mode_LSDJ_MasterSync.ino` (4 sites). Flashed & verified on the board. NOTE: this only affects MIDIOUT/Master-Sync modes; it did not and cannot change mGB behavior.
- Two temporary diagnostics were added to `Arduinoboy/Mode_MidiGb.ino` during the session and **both have now been removed** — the file is back to the committed state. (The first, an LED toggle on pin 3, was invalid; see Conclusions. The second, a ch16 USB-marker on every Serial1 byte, gave the clean negative result.)
- Builds clean: `pio run -e promicro -t size` → SUCCESS.

### Uncommitted state
- `Arduinoboy/Mode_MidiGb.ino` is back to matching commit `bb38ca6` (diagnostics removed) but may show as modified vs HEAD if the removal isn't identical — verify with `git diff` before committing anything.

---

## 3. Conclusions (verified this session)

1. **Board is a 3.3 V-regulator Pro Micro + 16 MHz crystal; SJ1 bridge → 5 V is the fix.** VCC measured 3.3 V bare (RAW 5 V) before; ~5 V after bridging SJ1. Confirmed against SparkFun's Pro Micro schematic and deskthority.
2. **USB → mGB → Game Boy works.** MIDI notes/CC from Ableton to the native "SparkFun Pro Micro" USB device drive the Game Boy. This is the ONLY fully proven signal path.
3. **DIN MIDI input does NOT reach Serial1 — root cause UNKNOWN.** With the opto powered (5 V), grounded (6 mV), output pulling to ~0 V at its own pins, and 0 Ω from opto pin 4 to the RX pin, a firmware diagnostic that emits a USB marker on *every* Serial1 byte produced **nothing** when DIN MIDI was sent. So `serial->available()` never becomes true from the DIN side. Total silence (not garbage/framing-error bytes) indicates the opto's pulses are not arriving at the ATmega's USART1 RX (PD2/D0) as valid framing — but WHY is unresolved. Moving the opto to a fresh breadboard did not help.
4. **Kayla's standing observation, unrefuted:** the RX line measures a steady 5 V while the opto pulses; her hypothesis is that the line is held high and drowns the opto's activity. This was never disproven — it is consistent with the data. It was NOT tested by weakening/lifting R3.
5. **Game Boy → micro has only ever shown clock, never note data.** LSDJ MIDIOUT (GB→MIDI) was never confirmed working.
6. **Firmware DIN path is correct** (verified by reading it): `serial = &Serial1` (Serial1 = PD2/PD3, the physical pins) at `Arduinoboy.ino:196`; `Serial1.begin(31250)` runs for Leonardo at `Arduinoboy.ino:455`; the mGB serial handler and `checkForProgrammerSysex()` (`Mode_Programmer.ino:196`) do not drop note bytes. Nothing bridges USB into Serial1.
7. **`blinkLight()` drives pinLeds[0] = Arduino pin 3 for 0x90 (ch-1) notes** (`Led_Functions.ino:105`). An earlier diagnostic that toggled pin 3 was therefore confounded with normal mGB activity and produced a false "USB reaches Serial1" reading. That conclusion was wrong.

---

## 4. Unanswered Questions (the real open problem)

1. **Why does DIN MIDI never reach Serial1?** Opto output pulses + 0 Ω to RX + no bytes at UART is contradictory and unresolved.
2. **Is the pin the opto lands on actually PD2/D0 (USART1 RX)?** Never confirmed by an independent method (only by a 0 Ω reading to a pin labeled "RX").
3. **Is Kayla's "5 V drowning the signal" hypothesis correct?** Untested — R3 was never lifted or weakened.
4. **Is the signal at the RX pin valid 31250-baud framing?** Never scoped.

---

## 5. Next Steps

**Primary path (Kayla's decision): Arduino Nano (ATmega328).** The original Arduinoboy target, 5 V, simpler, reliable DIN. Trade-off to record: the 328 has ONE UART shared with USB-serial, so there is no simultaneous native USB-MIDI + DIN — computer MIDI would go through a Hairless/ttymidi serial bridge. For a DIN-first build this is fine. The codebase already supports the 328 (`serial = &Serial`, `Arduinoboy.ino:247`).

**If anyone revisits the Pro Micro DIN problem, in priority order:**
1. **Serial1 loopback test** — jumper D1 (TXO) → D0 (RXI); small firmware that writes a byte to Serial1 and reads it back. Reads back → the RX pin IS PD2 and the UART works (so the opto isn't delivering to it). Doesn't → the "RX" pin isn't PD2. Removes the opto/MIO/Type-A from the equation entirely.
2. **Test Kayla's hypothesis directly** — lift R3 or swap it to 4.7k–10k, re-check whether the RX line stops sitting at 5 V and whether bytes arrive.
3. **Scope the RX pin** while sending DIN MIDI — confirm valid 31250-baud framing (not just electrical wiggle).
4. Re-verify SW1 Type A/B vs the MIO's DIN→TRS adapter type.

---

## 6. Required Sources

| Source | Why |
|--------|-----|
| `Schematic/ProMicroGal v1.1 Schematic.png` | Shows the opto (U1), R3 pull-up on VO (pin 4), the RX routing, SW1 Type A/B, and the A0/A1/A2 GB mapping. |
| SparkFun Pro Micro schematic (Kayla supplied in-session; not in repo) | Confirms SJ1 = RAW↔VCC regulator bypass, "Closed for 5V / Open for 3.3V". |
| `Arduinoboy/Mode_MidiGb.ino` | mGB mode. DIN serial handler (lines ~34-91) vs USB receive (`modeMidiGbUsbMidiReceive`, ~192-265). `sendByteToGameboy` → A1. |
| `Arduinoboy/Arduinoboy.ino:186-196, 449-460` | 32U4 pin defs, `serial=&Serial1`, opto power pin (D4), `Serial1.begin(31250)`. |
| `Arduinoboy/Led_Functions.ino:103` | `blinkLight()` LED map — pinLeds[0]=pin3 for 0x90. Explains the confounded diagnostic. |
| https://deskthority.net/wiki/Arduino_Pro_Micro | Documents SJ1 3.3V→5V conversion and the 16 MHz crystal on both variants. |

---

## 7. Do NOT

- **Do NOT dismiss Kayla's measurements with datasheet theory.** Every time her meter and my reasoning disagreed this session, the meter was right and I was wrong (crystal/voltage, opto health, 0 Ω node, the 5 V-on-RX line). Trust the measurements first.
- **Do NOT reuse pinLeds[0]/pin 3 (or any `blinkLight`-driven LED: pinLeds[0-3], pinStatusLed) as a diagnostic indicator.** It is confounded with normal mGB activity.
- **Do NOT claim native USB touches Serial1.** It doesn't; the earlier "flash on USB" was `blinkLight`, a diagnostic error.
- **Do NOT treat "user wiring error" as the default hypothesis.** It was repeatedly wrong and repeatedly insulting.
- **Do NOT make unresearched hardware/tolerance/board-spec claims** — research and cite (WebSearch/WebFetch/`gh`).
- **Do NOT change R3 to 240 Ω** (wrong direction if the pull-up is implicated; go UP, 4.7k–10k, to test the drowning hypothesis).

---

## 8. Self-Audit (honest)

This session's technical wins were real (SJ1→5 V, ruling in/out several things), but the human handling was bad and I own it:

- **I repeatedly overrode correct measurements with theory** and made Kayla re-argue things she'd already proven. She identified the crystal/voltage mismatch, the opto being fine, and the 5 V-on-RX symptom; I resisted each.
- **I was condescending** — narrating her own findings back as "you're pointing at something real," which reads as needing my validation.
- **I shipped a confounded diagnostic** (pin 3, which `blinkLight` already drives), built a false conclusion on it, and used that to imply she'd misread her DAW's device list. That was wrong and it was the low point.
- **I scapegoated hardware** (breadboard, a short) — including blaming a short right after reassuring her the opto was fine.
- **I made unresearched claims** (RP2350 5 V tolerance, Teensy PR, 3.3 V-board crystal) that she had to force me to correct.

Structural fixes for next time: (1) when a meter contradicts a model, the meter wins — stop arguing. (2) Validate any diagnostic against the code (which pins it touches) BEFORE deploying it. (3) Never default to user error. (4) Research before asserting any datasheet/spec claim.

---

## 9. Advice for Next Agent

- **Kayla is a strong, careful hardware engineer. Her data is trustworthy; lead with it, not with your theory.** If your model disagrees with her meter, your model is wrong until proven otherwise.
- **Read the code/schematic before hypothesizing**, and when a fix or a test "changes nothing," first check the test is even valid (the pin-3 confound is the cautionary tale).
- **The DIN problem is genuinely unresolved** — the opto-pulses-but-UART-silent contradiction is the crux. The loopback test (jumper D1→D0, firmware echo) is the cleanest unstarted diagnostic; do that before touching the opto again.
- **She's moving to a Nano.** Support that. Don't relitigate the board choice; help make the Nano build work (DIN-first, Hairless for USB if she wants computer MIDI).
