# Session Handoff — Pro Micro 3.3 V Rail Root Cause + USB-MIDI Non-Blocking Guard

**Date:** 2026-09-22 03:57 AM PDT
**Branch:** `fix/usb-midi-nonblocking`
**Repo:** local clone of `thikness/Arduinoboy-ProMicroGal` (public fork of `trash80/Arduinoboy`). Kayla (`Kayyluhh`) has **READ-only** on origin — nothing pushed, all work is local + on the feature branch.

---

## 1. Summary

Chased a "DIN MIDI doesn't work / board freezes without an active USB host" problem on the ProMicroGal Arduinoboy build. Two independent things surfaced: (a) a firmware issue where unguarded `MidiUSB.flush()` calls block without a USB host — fixed on a branch; and (b) the **actual root cause of the instability: the Pro Micro is running its 16 MHz crystal at only 3.3 V** (it's a 3.3 V-regulator board), which is out of spec. The fix is to **bridge solder-jumper SJ1** to bypass the 3.3 V regulator and run VCC at 5 V. Kayla is going to bridge SJ1 and expects it to resolve most/all of the saga; she'll likely open a fresh session with results.

---

## 2. Work Done

### Firmware change (committed, NOT yet hardware-verified)
- **Branch:** `fix/usb-midi-nonblocking`
- **Commit:** `bb38ca6` — "Guard USB-MIDI sends so DIN/battery use never blocks"
- **Files:**
  - `Arduinoboy/UsbMidi.ino` — added `sendUsbMidiPacket(midiEventPacket_t)` helper (under `#ifdef USE_LEONARDO`) that only calls `MidiUSB.sendMIDI()` + `MidiUSB.flush()` when `USBDevice.configured()` is true.
  - `Arduinoboy/Mode_LSDJ_Midiout.ino` — 9 send+flush pairs routed through the helper.
  - `Arduinoboy/Mode_LSDJ_MasterSync.ino` — 4 send+flush pairs routed through the helper.
- **Build:** `pio run -e promicro` → **SUCCESS**, 15758 bytes / 55% flash, 42% RAM.
- **Flash:** Kayla flashed it successfully — avrdude verified 15758 bytes on the CATERINA bootloader (device sig 0x1e9587 = m32u4). So the new firmware IS on the board.
- **Observed result of the flash:** *no behavior change* — because (see Conclusions) the guarded code only runs in MIDIOUT / Master-Sync modes, and the modes Kayla tests (mGB, etc.) never call those functions. The guard is still a valid improvement for standalone/battery use once the board runs at 5 V, but it was NOT the cause of the freeze.

### Hardware changes made this session
- **A1/A2 link-cable swap** (done by Kayla earlier this session): swapping the Game Boy serial-in/serial-out wires at A1/A2 made **mGB receive notes/CC over USB**. This confirms the schematic's pin-table labels (SIN→A1, SOUT→A2) were effectively reversed for this wiring. **Keep this swap.**

### Diagnostics performed (no change, but conclusive)
- Measured opto (H11L1M, U1) pin 6 (VCC) = **3.18 V**.
- Measured board **VCC rail = 3.3 V** while **RAW = 5 V**, bare board, USB only, nothing else connected.
- Read the crystal marking: **16.000 MHz**.

### No commits pushed. No PR opened. Sessions/ dir created by this handoff.

---

## 3. Conclusions (verified)

1. **The board is a 3.3 V-regulator Pro Micro running a 16 MHz crystal — out of spec, and this is the root cause of the freezes/instability.** Evidence: bare-board measurement RAW = 5 V, VCC = 3.3 V (Kayla's meter); crystal marked 16.000 MHz (Kayla read it). ATmega32U4 needs ~4.5 V+ for 16 MHz. The board already clocks at 16 MHz (the `promicro16`/16 MHz firmware enumerates USB and mGB-over-USB works — 16 MHz firmware would not enumerate USB on an 8 MHz-clocked part).
2. **The fix is to bridge SJ1.** Per SparkFun's own Pro Micro schematic (image Kayla provided) SJ1 is silkscreened **"Closed for 5V Board / Open for 3.3V Board"** and it **bridges RAW → VCC, shorting across the MIC5219 regulator**. deskthority confirms: "On the 3.3 V version, shorting a solder bridge (J1)… bypasses the 3.3 V voltage regulator… enables operation at 5V and 16 MHz," and "Both 5V and 3.3V SparkFun Pro Micros have a 16MHz clock crystal." Kayla confirmed her board has the SJ1/J1 pad present with two unbridged solder blobs.
3. **With SJ1 closed, RAW and VCC are the same node** (SJ1 directly bridges them; regulator is in parallel). So VCC will follow RAW (~5 V on USB, minus small F1 fuse + D2 diode drop). No reflash needed — board already runs 16 MHz firmware.
4. **The USB-flush guard fix does NOT affect mGB / slave-sync / keyboard / map / nanoloop modes** — only MIDIOUT and Master-Sync call `MidiUSB.sendMIDI()`+`flush()`. Verified by grep across `Arduinoboy/` (the other modes only use non-blocking `MidiUSB.read()`). This is why flashing it changed nothing for Kayla's mGB testing.
5. **The opto's 3.18 V was not a local fault** — it was simply following the sick 3.3 V rail. Fixing the rail fixes it. R3 (270 Ω) is the *output* pull-up on the H11L1M (pin 4 VO), NOT the supply — changing it to 240 Ω was the wrong lever (confirmed against the ProMicroGal schematic: R3 sits between VCC and VO/RX).
6. **Arduinoboy routes MIDI to/from the Game Boy; it is not a DIN↔USB passthrough.** On the Leonardo build the DIN→USB forwarding funcs (`usbMidiSend*` in `UsbMidi.ino:3-5`) are empty stubs, so DIN-in never appears in a DAW over USB. Test DIN-in by whether the Game Boy responds, not by watching Ableton.

### Corrections I got wrong this session (Kayla was right)
- **RP2350 / Pico 2 IS 5 V-tolerant** on GPIO 0–25 (fault-tolerant pins) while IOVDD is powered — I wrongly claimed 3.3 V. Caveats: NOT ADC pins (26–29); 5 V while unpowered can damage; outputs still 3.3 V; erratum E9 + 5 V-tolerance wording issues fixed in A3/A4 stepping (July 2025). Source: RP2350 datasheet / RPi forums / Wikipedia.
- **A real RP2040 Arduinoboy fork exists:** `wozlol/arduinoboy-RP2040-USB_MIDI_Host` (USB device + USB host + serial MIDI, all 7 modes, GB on GPIO 6/7/8). Targets RP2040, not RP2350, but arduino-pico supports both.
- **Teensy 4.1 Arduinoboy PR exists:** trash80/Arduinoboy **PR #21** (davidvondle), OPEN/unmerged since 2020; adds `__IMXRT1062__` pin macros + USB host; author only tested with a USB keyboard. But **Teensy 4.1 is NOT 5 V-tolerant** (PJRC), so it needs level shifting for the 5 V Game Boy — my 3.2-vs-4.1 tolerance claim was correct, the PR-doesn't-exist implication was not.
- **Pro Micro 3.3 V→5 V is basically one solder bridge (SJ1)** — I over-dismissed it as "fiddly."

---

## 4. Unanswered Questions

1. **Does bridging SJ1 actually fix it?** Not yet tested. Kayla will bridge SJ1, measure VCC (expect ~5 V), and retest. This is THE open item.
2. **Does DIN MIDI in/out work once the board is at 5 V?** Untested. DIN was never fairly tested because the board was undervolted/marginal. After SJ1, retest with SW1 set to the correct TRS **Type A** and sender on **channel 1**.
3. **Battery operation:** with SJ1 closed, VCC = RAW **unregulated**. USB gives ~5 V. A bare LiPo (3.7–4.2 V) into RAW would under-volt 16 MHz again — battery use needs a regulated ~5 V into RAW. Not yet designed/tested.
4. **The "detects Start/Stop but not notes" over DIN symptom** — hypothesized to be either MIDI-channel filtering (transport is channel-less, notes are channel-filtered) OR marginal 3.3 V logic levels. Not definitively isolated; retest after SJ1.
5. **Is SW1 (Type A/B) set correctly, and is Kayla's Mac USB-DIN adapter Type A?** Not confirmed.

---

## 5. Next Steps (concrete)

1. **Bridge SJ1** on the Pro Micro. Power via USB. **Measure VCC — expect ~4.7–5.0 V** (was 3.3 V).
2. Retest, in order: (a) does it stop freezing? (b) does mGB stay stable? (c) does DIN pass notes now?
3. For DIN retest: set **SW1 to Type A**, confirm the Mac's USB-DIN adapter is Type A, send notes on **MIDI channel 1** (mGB default channels are 1–5 per `Arduinoboy/Arduinoboy.ino:135`). Verify by whether the **Game Boy sounds**, not by watching Ableton.
4. If freezes/DIN are fixed, decide what to do with branch `fix/usb-midi-nonblocking`: it's a genuine improvement (lets MIDIOUT/Master-Sync run without a USB host) — consider merging to `master` and/or opening a PR. Note: origin is thikness's repo (READ-only); to push, Kayla must fork to `Kayyluhh` (`gh repo fork`) or make a new repo.
5. Only if SJ1 does NOT fix it: revisit the opto supply and the Type-A/channel checks with the board now at a known-good 5 V.

---

## 6. Required Sources

| Source | Why |
|--------|-----|
| `Schematic/ProMicroGal v1.1 Schematic.png` | The project schematic. Shows H11L1M (U1) with R3 270 Ω as the VO pull-up, SW1/SW2 Type A/B switches on the TRS jacks, JP1 "GB 5v to ProMicro", and the A0/A1/A2 GB link mapping. |
| Kayla's SparkFun Pro Micro schematic image (shared in-session; not saved to repo) | Confirms SJ1 = "Closed for 5V / Open for 3.3V", bridges RAW↔VCC across the MIC5219. If needed again, re-request it or see deskthority. |
| `Arduinoboy/Arduinoboy.ino:154-249` | Board-conditional config. 32U4 branch (`__AVR_ATmega32U4__`) sets `serial=&Serial1`, `pinMidiInputPower=4`; mGB default channels at line 135. |
| `Arduinoboy/Mode_MidiGb.ino` | mGB mode. Serial(DIN) input path lines 34-91 (channel-filtered notes, transport is not); USB receive `modeMidiGbUsbMidiReceive()` lines 192-265. sendByteToGameboy → A1. |
| `Arduinoboy/UsbMidi.ino` | Where the guard helper lives; also shows the Leonardo DIN→USB send funcs are empty stubs (lines 3-5). |
| https://deskthority.net/wiki/Arduino_Pro_Micro | Primary source that corrected the crystal/regulator assumption and documents the SJ1 3.3 V→5 V conversion. |

---

## 7. Do NOT

- **Do NOT change R3 (270 Ω) to 240 Ω** to "fix" the opto voltage. R3 is the output pull-up, not the supply; the 3.18 V was the whole rail being at 3.3 V. Wrong lever, and a smaller pull-up slightly worsens any sag.
- **Do NOT expect the `fix/usb-midi-nonblocking` flash to change mGB / slave-sync / keyboard / map / nanoloop behavior.** It only touches MIDIOUT and Master-Sync.
- **Do NOT test DIN-in by watching Ableton over USB** — DIN→USB passthrough doesn't exist on this build. Watch the Game Boy.
- **Do NOT feed a bare LiPo into RAW with SJ1 closed** and expect stable 16 MHz — it's unregulated and would under-volt. Use a regulated ~5 V for battery.
- **Do NOT assume the board can be pushed to origin** — it's READ-only (thikness's repo). Fork first.
- **Do NOT make unresearched hardware/electrical claims.** Kayla explicitly called this out; use WebSearch/WebFetch/gh and cite sources for datasheet/tolerance/board-spec claims.

---

## 8. Self-Audit

- **Did I ignore or skip anything the user said?** No skips, but I made multiple **unresearched claims** (RP2350 voltage, Teensy 4.1 PR non-existence, 3.3 V board = 8 MHz crystal, "fiddly" regulator mod) that Kayla had to push back on. Only after she demanded sources did I research and correct them. That should have been the default.
- **Did I fail to acknowledge a correction or interruption?** I acknowledged them, but late. Kayla also corrected an early mis-framing (I assumed she wanted USB MIDI; she wanted DIN/standalone) — I adjusted after she flagged it.
- **Did any passive rule fail to prevent a mistake?** Yes. Nothing stopped me from asserting electrical/board facts from memory. The structural fix: **for any datasheet, chip-tolerance, or board-spec claim, research + cite BEFORE stating it** — treat these like the memory rule to verify file/flag existence before recommending.

---

## 9. Advice for Next Agent

- **Kayla is a sharp hardware person with a meter and will out-diagnose you on electronics.** She read the crystal marking, measured RAW vs VCC, spotted the SJ1 pad, and found the deskthority page. When she asserts a hardware fact, assume it's likely right and verify with sources rather than reflexively countering.
- **The whole multi-session saga collapsed to one root cause: the 3.3 V rail.** Earlier "fixes" (USB-flush guard) were chasing symptoms. When a fix changes nothing, first verify it's even in the executed path (the guard only touched 2 of 7 modes) — that was the tell that pointed away from firmware and toward hardware. **Measure the power rail early** next time a board "freezes / only works tethered."
- **Research before asserting.** For any MCU voltage/tolerance/board-variant/datasheet claim, run WebSearch/WebFetch or `gh` and cite it in the reply. Do not answer from memory. Kayla will (rightly) call it out.
- **The `fix/usb-midi-nonblocking` branch is real work, not throwaway** — it correctly prevents `MidiUSB.flush()` from hanging the loop without a host. Keep it; just don't overstate what it fixes.
- **If SJ1 works, the next real work is validating DIN** (SW1 Type A + channel 1 + opto now at 5 V) and deciding the push/fork story for the branch. Start there.
