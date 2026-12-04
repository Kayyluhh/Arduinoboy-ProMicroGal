# ProMicroGal RP2350 Revision — Design Specification

Status: **draft v0.1**, ready for breadboard prototyping. Parts are in [`RP2350_BOM.md`](RP2350_BOM.md);
reference designators (U1, R3 …) match that file.

How to read this document. Each technical statement is one of:
- **[DS]** checked against a datasheet, schematic or source file named in §9;
- **[CODE]** read from this repository's firmware;
- **[EST]** an estimate or design choice that bring-up has to confirm;
- **verify**: from memory, not yet checked against a primary source (§8 lists them all).

---

## 1. Goals and scope

### 1.1 Goals
1. Port Arduinoboy from the ATmega32U4 (Pro Micro) to the RP2350 on a **Waveshare RP2350B-Plus-W** (prototype #1)
   or a **Waveshare RP2350-Zero** (prototype #2, the current bring-up target). One build flag, `RP_HW`, picks the board (§4.12).
2. Replace DIN MIDI with **3.5 mm TRS MIDI IN and OUT**, each with a **Type A/B switch**.
3. Add a **USB-C MIDI host port**, so a USB MIDI controller can plug straight in.
4. Keep **USB-MIDI device** mode, so a computer still sees the box as a MIDI interface.
5. Replace the six-LED array with **one NeoPixel** plus the onboard LED, and keep **one mode button**.
6. Optional, in a later phase: **BLE-MIDI**, using the onboard radio (Plus-W) or a CME WIDI Core on a UART (Zero, §4.13).
7. Keep all 7 Arduinoboy modes working: LSDJ Slave, LSDJ Master, LSDJ Keyboard, Nanoloop, mGB,
   LSDJ MIDI Map and LSDJ MIDI Out [CODE `Mode.ino:47-72`].

### 1.2 Non-goals
- **Running from the Game Boy's link-port power.** The original Arduinoboy README lists this. This
  revision needs USB power, because the radio and the USB-host port need far more current than
  the link port supplies.
- **DIN jacks**, the six-LED array, and the BOB-12009 level shifter.
- **More than one MIDI device on the host port at a time.** The TinyUSB MIDI host driver supports
  one device [DS TinyUSB `README_midi_host.md`].

---

## 2. System overview

```
             USB-C (device) ─────────────┐
   computer ◄──────────────────────────► │ RP2350B-Plus-W (U1)            │
                                         │  core0: Arduinoboy modes, GB link│
   USB MIDI controller ◄── J3 USB-C ───► │  core1: USB host (PIO-USB)       │
          (host port)   TPS2553 (U7)     │  radio (RM2): BLE-MIDI (phase 3) │
                                         └─┬──────┬──────┬──────┬───────────┘
                                           │UART0 │GPIO  │PIO   │GPIO
                     J1 TRS MIDI IN ─ H11L1M ┘      │      │      └─ mode button
                     J2 TRS MIDI OUT ─ LVC1G07 ┘    │      └─ NeoPixel (via AHCT1G125)
                                     Game Boy link ─ 3× SN74LVC1T45 ┘
```

---

## 3. Functional requirements

| ID | Requirement |
|---|---|
| F1 | All 7 modes behave as on the Pro Micro build, including the timing seen by the Game Boy. |
| F2 | MIDI is accepted from **TRS IN, USB device (computer) and USB host (controller)**, and later BLE. See §6.5 for how inputs are merged. |
| F3 | Modes that send MIDI (LSDJ Master, LSDJ MIDI Out) send to **TRS OUT and USB device**. Sending to the host port and BLE is configurable (§6.5). |
| F4 | The mode button cycles through the modes, and the chosen mode survives power-off (same as now [CODE `Mode.ino:28-40`]). |
| F5 | The Max/MSP editor (sysex programming mode) still works over USB-MIDI device [CODE `Mode_Programmer.ino`]. |
| F6 | The NeoPixel shows the current mode and activity (§6.9). |
| F7 | Plugging or unplugging a USB controller never resets or hangs the device. An over-current on the host port is reported (FAULT) and recovers automatically. |
| F8 | No 5 V ever reaches an RP2350 pin, whether or not the board is powered (§4.6). |

---

## 4. Hardware

§4.1–4.10 describe the RP2350B-Plus-W build. The RP2350-Zero build uses the same circuits around a different
module; its differences are in §4.12, and the planned WIDI Core Bluetooth module is in §4.13.

### 4.1 MCU board (U1: Waveshare RP2350B-Plus-W) [DS Waveshare schematic, arduino-pico variant]
- RP2350B, **A4 stepping** (confirmed by the owner). 16 MB flash, PSRAM footprint left empty.
- Radio: Raspberry Pi RM2 (CYW43439) on **GPIO36–39** (36 WL_ON, 37 WL_D, 38 WL_CS, 39 WL_CLK). Not on the headers.
- Onboard LEDs: **LED2 on GPIO23**, and LED1 on the radio's GPIO0 (works only while the radio driver is running).
- Buttons: BOOT and RESET only. There is no user button.
- Onboard USB-C has 5.1 kΩ pull-downs on CC (R3/R7), so it works as a **device only**.
- Other onboard pin use: GPIO46 = VSYS sense, GPIO47 = PSRAM CS.
- ADC-capable pins are **GPIO40–47**. These are standard pads, **not 5 V-tolerant** (absolute max IOVDD + 0.5 V), so the design uses none of them. GPIO0–39 on the RP2350B are "Digital IO (FT)" [DS RP2350 Table 1674, Table 1680].
- **Every GPIO resets with its pull-down enabled** [DS Table 1674]. GPIO pull-up is 32–86 kΩ and pull-down 36–113 kΩ at IOVDD 3.3 V [DS Table 1683]. Erratum E9 (pull-down/leakage) affects **A2 only** and is fixed from A3 [DS Appendix C.2.1, D.5.1], so it doesn't apply to this A4 board.
- Header pins 31/32/34 are GP40/41/42. On a standard Pico these are GP26/27/28.

### 4.2 Power

| Rail | Source | Feeds |
|---|---|---|
| **+5V** | U1 pin 40 (VBUS, taken **before** U1's MBR230 diode) | H11L1M VCC, MIDI OUT source resistor (R3), shifter VCCB (default), TPS2553 IN, NeoPixel + U9 |
| **3V3** | U1 pin 36 (3V3 OUT, from the ME6217 regulator) | Shifter VCCA, U3, R2 pull-up, R12 |
| **Host VBUS** | TPS2553 OUT (U7) | J3 VBUS only |

Power budget, all from the computer's USB port (the board asks the computer for 500 mA:
`USBD_MAX_POWER_MA=500` in the arduino-pico board definition [DS]):

| Load | Current | Basis |
|---|---|---|
| USB host port | 400–500 mA limit | [DS] TPS2553, R11 = 59 kΩ |
| MIDI OUT loop | ≈5 mA when active | [DS] CA-033 (5 V, 3 × 220 Ω) |
| H11L1M pull-up | ≈3.3 mA | 3.3 V / 1 kΩ |
| NeoPixel | up to ≈60 mA at full white | [EST]; firmware caps the brightness |
| RP2350 + radio + regulator | unknown | **measure in bring-up (T2)** |

**Risk:** if the controller on the host port draws near the limit, the total can go over 500 mA.
Many computer ports supply more than that, but it isn't guaranteed. Mitigations, in order:
1. Cap the NeoPixel brightness.
2. Watch FAULT in firmware.
3. If needed, change R11 to **66.5 kΩ**, which gives 351–449 mA [DS TPS2553 Table 9-2].

### 4.3 MIDI IN (J1, U2 H11L1M)
- J1 Type A: **Ring → R1 220 Ω → U2 pin 1 (anode); Tip → U2 pin 2 (cathode).**
  D1 (1N4148) is reverse-connected across pins 1–2. This is unchanged from the current schematic [DS KiCad].
- U2 pin 6 VCC = +5V, pin 5 = GND, C1 100 nF across them.
- U2 pin 4 (open-collector output [DS H11L1M]) → **R2 1 kΩ to 3V3** → GP1 (UART0 RX).
  Pulling up to 3V3 instead of 5V is the only change, and it is what makes this input 3.3 V-safe.
- The AVR build's opto power pin (`pinMidiInputPower`) is no longer used.

### 4.4 MIDI OUT (J2, U3 SN74LVC1G07)
- Uses the 5 V MIDI current loop with 220 Ω resistors on both legs [DS CA-033 Fig. 1].
- **+5V → R3 220 Ω → J2 Ring** (source, Type A).
- **J2 Tip → R4 220 Ω → U3 output (Y)** (sink, Type A).
- U3: VCC = 3V3, input A = GP0 (UART0 TX). UART idle-high → output off → no current → logic 1. TX low → output pulls low → current flows → logic 0, which is correct MIDI polarity.
- **R22 10 kΩ pull-up on GP0.** Without it, GP0's reset-state pull-down would turn U3 on and drive a long "0" into the connected MIDI device until the UART starts. 10 kΩ against 36–113 kΩ gives ≥2.58 V, above U3's VIH of 2 V [DS].
- Why an open-drain buffer: the TX pin never connects to the 5 V loop, and CA-033 expects an
  open-collector/open-drain buffer for short-circuit protection [DS CA-033 p.5].
- J2 sleeve = GND.

### 4.5 TRS Type A/B switching (SW1, SW2)
- Each DPDT switch swaps the Tip and Ring connections between the jack and the circuit.
  Position **A** gives the wiring in §4.3/§4.4. Position **B** (Arturia/Novation-style) swaps them.
- No GPIO is used. Silkscreen the switch positions "A" and "B".

### 4.6 Game Boy link (GB1, U4–U6 SN74LVC1T45)

Port A of every shifter is on the 3V3/MCU side, with **VCCA = 3V3**. Port B is on the Game Boy
side, with **VCCB = +5V** (default) or link pin 1, chosen by solder jumper JP1.

| Signal | Shifter | A side | B side | DIR | Extras |
|---|---|---|---|---|---|
| SC (clock) | U4 | GP2 | R5 100 Ω → GB1 pin 5 | **GP5**, with R10 10 kΩ pull-down | R8 100 kΩ B-side pull-up to VCCB; R20 **10 kΩ** A-side pull-up to 3V3 (overrides the reset pull-down) |
| SO (data to GB) | U5 | GP3 | R6 100 Ω → GB1 pin 2 | tied to VCCA (A→B) | R21 not fitted (the reset pull-down holds GP3 low) |
| SI (data from GB) | U6 | GP4 | R7 100 Ω ← GB1 pin 3 | tied to GND (B→A) | R9 100 kΩ B-side pull-up to VCCB |

- **Link-socket mapping follows the working Pro Micro build** [CODE `Arduinoboy.ino` + KiCad schematic]: Pro Micro A0 `pinGBClock` (SClock) → GP2 → U4 → GB1 pin 5; A1 `pinGBSerialOut` (SOUT, data to the Game Boy) → GP3 → U5 → GB1 pin 2; A2 `pinGBSerialIn` (SIN, data from the Game Boy) → GP4 → U6 → GB1 pin 3; GB1 pin 6 = GND.
- DIR logic: **high = A→B (MCU drives), low = B→A (GB drives)** [DS SCES515N Table 7-1]. DIR is referenced to VCCA, so it takes 3.3 V logic.
- Each shifter's input pins are always active and "must have a logic HIGH or LOW level applied" [DS]. Hence the pull-ups and pull-downs above. For the direction-changing SC line, the datasheet asks for the same pull on both sides [DS Table 8-2]; both are pull-ups, because the clock idles high.
  The pull-down makes the power-up state "receive", so the shifter can never fight a Game Boy that is driving the line.
- The clock changes direction by mode: it is an output in 6 modes and an **input in LSDJ Master Sync**
  [CODE `Mode_LSDJ_MasterSync.ino:18`]. See §6.4 for the switching sequence.
- If either supply is at 0 V, both ports of the SN74LVC1T45 go high-impedance [DS TI SCES515N].
  So a Game Boy that is on cannot back-power an unpowered board through these lines, which meets F8.
- GB1 pin 1 (Game Boy VCC) goes only to JP1. Pin 4 (SD) is not connected.

### 4.7 USB host port (J3, U7 TPS2553, U8 USBLC6-2SC6)
- **U7 TPS2553DBVR, or the pin-compatible Diodes AP22653W6-7** [DS SLVS841G; DS41186]: 1 IN = +5V (C10 100 nF next to it), 2 GND,
  3 EN = GP10 (**active-high**), 4 FAULT = GP11 (open-drain, R12 10 kΩ to 3V3),
  5 ILIM = R11 59 kΩ 1% to GND, 6 OUT = host VBUS (C11 1 µF, C9 150 µF).
- Both parts current-limit (constant-current) rather than latching off, report faults on FAULT after a deglitch delay (TPS2553 7.5 ms typ, AP22653 6 ms typ), and block reverse current [DS].
- Differences that matter here [DS]:
  - Operating input range: AP22653 **3.0–5.5 V** (absolute max 6 V); TPS2553 2.5–6.5 V (absolute max 7 V). 5 V USB is within both.
  - The AP22653 discharges its output through 600 Ω when disabled.
  - With R11 = 59 kΩ: AP22653 limit 361–464 mA; TPS2553 400–500 mA.
  - The AP22653 datasheet recommends 0.01–0.1 µF plus ≥10 µF on IN (C10 + the C14 10 µF rail cap), and 0.1–4.7 µF ceramic plus 120 µF on OUT (C11 + C9).
- **J3 (breadboard: SparkFun USB-C Vertical Breakout).** Remove its R1/R2 5.1 kΩ CC pull-downs [DS SparkFun schematic]. Then fit:
  - CC1 → R13 56 kΩ → +5V, and CC2 → R14 56 kΩ → +5V;
  - D+ → R15 22 Ω → GP6, and D− → R16 22 Ω → GP7;
  - R17/R18 15 kΩ from D+ and D− to GND (PCB: fitted; breadboard: left off, see below);
  - U8 on D+/D− next to the connector, with its VBUS pin (5) on host VBUS.

  The final PCB uses a board-mount 16-pin USB 2.0 receptacle; see the BOM's Final PCB notes.
- **D− must be D+ + 1**, which is Pico-PIO-USB's default `PIO_USB_PINOUT_DPDM` [DS Pico-PIO-USB source].
- About the D+/D− pull-downs: the library already enables the internal pull-downs
  (`gpio_pull_down()`) [DS]. Those GPIO pull-downs are **36–113 kΩ** [DS RP2350 Table 1683], not the 14.25–15.75 kΩ a USB port uses (the RP2350's own USB PHY pull-down, Table 1684).
  - **Breadboard:** leave R17/R18 off. Pico-PIO-USB lists no pull-down requirement, and a device's 1.5 kΩ pull-up still reads clearly high against 36–113 kΩ.
  - **Final PCB:** fit R17/R18 (15 kΩ, 1%) for a spec-compliant port. In parallel with the internal pulls they would give about 10.6–13.3 kΩ, so the firmware calls `gpio_disable_pulls()` on GP6/GP7 after `configure_pio_usb()` when they are fitted (build flag).
- **VBUS is always on** (EN high) once firmware is running. This is common practice but not strictly
  USB-C compliant, which would require switching VBUS on only after a device is detected. That
  compliance upgrade is a PCB-revision option (e.g. TI TPS25810), not a breadboard requirement.

### 4.8 NeoPixel and status LED
- LED1 (WS2812B) runs from +5V. Data path: GP8 → U9 SN74AHCT1G125 (VCC = +5V, OE tied low) → R19 330 Ω → LED DIN.
  C12/C13 100 nF decouple the LED and U9.
- The onboard LED2 on GPIO23 serves as the "status" LED.

### 4.9 Mode button
- SW3 from GP9 to GND, using the internal pull-up, the same as now [CODE `Arduinoboy.ino:437`].

### 4.10 GPIO map (final)

| GPIO | Function | Direction | Notes |
|---|---|---|---|
| GP0 | UART0 TX → U3 | out | arduino-pico `Serial1` default TX [DS variant] |
| GP1 | UART0 RX ← U2 | in | `Serial1` default RX |
| GP2 | GB SC → U4 A | in/out | must be next to GP3/GP4 (masked write) |
| GP3 | GB SO → U5 A | out | |
| GP4 | GB SI ← U6 A | in | |
| GP5 | U4 DIR | out | R10 pull-down |
| GP6 | USB host D+ | PIO | |
| GP7 | USB host D− | PIO | = D+ + 1 |
| GP8 | NeoPixel data → U9 | out (PIO) | |
| GP9 | Mode button | in, pull-up | |
| GP10 | TPS2553 EN | out | drive low at boot, high once ready |
| GP11 | TPS2553 FAULT | in, pull-up | active-low |
| GP23 | LED2 (onboard) | out | status |
| GP36–39 | radio | — | reserved |
| GP46, GP47 | VSYS sense, PSRAM CS | — | reserved |

**Changing pins / other boards:** every pin above is an `RP_PIN_*` define at the top of `Arduinoboy/Board_RP2350.h`, wrapped in `#ifndef`. Override any of them from a PlatformIO env (`-DRP_PIN_NEOPIXEL=16`); `platformio.ini` has a commented example env. `RP_MIDI_SERIAL` picks the UART (`Serial1`/`Serial2`), and its TX/RX pins are applied with `setTX`/`setRX`. USB host D− is always D+ + 1. A compile-time check fails the build if two functions share a GPIO.

Free for later use: GP12–GP22 on the headers, and GP24–35 and GP43–45 on the bottom pads (GP43–45 are ADC pins).

### 4.11 Pinouts of the small ICs (for breadboard wiring)

| Part | Pin 1 | 2 | 3 | 4 | 5 | 6 | Status |
|---|---|---|---|---|---|---|---|
| TPS2553 (DBV) | IN | GND | EN | FAULT | ILIM | OUT | [DS] |
| SN74LVC1T45 (DBV) | VCCA | GND | A | B | DIR | VCCB | [DS SCES515N] |
| SN74LVC1G07 (DBV) | NC | A | GND | Y | VCC | — | [DS SCES296AG] |
| SN74AHCT1G125 (DBV) | /OE | A | GND | Y | VCC | — | [DS SCLS378P] |
| USBLC6-2SC6 | I/O1 | GND | I/O2 | I/O2 | VBUS | I/O1 | [DS ST USBLC6-2] |
| AP22653 (SOT26) | IN | GND | EN | FAULT | ILIM | OUT | [DS DS41186] |
| H11L1M (DIP-6) | anode | cathode | NC | Vo | GND | VCC | [DS KiCad symbol] |

5-pin parts on the SOT-23-6 breakout: chip pin 5 lands on **header 6**, and header 5 is not connected (see BOM).

### 4.12 RP2350-Zero build (`RP_HW_ZERO`)

**Why:** a smaller module with no unused pins. Bluetooth moves to a separate UART module (§4.13), so the
firmware needs no Bluetooth stack. Bring-up order: get the Zero working **without** Bluetooth first.

**The module** [DS Waveshare RP2350-Zero schematic and wiki]:
- RP2350A (QFN-60), GPIO0–29. 12 MHz crystal. BOOT and RUN buttons only; **no plain LED and no user button**.
- Edge castellations (schematic header P1, 23 pads): P1-1…16 = GP0–GP15, P1-17…20 = GP26–GP29, P1-21 = 3V3, P1-22 = GND,
  P1-23 = 5V. P1 numbering runs round the edge from GP0 (next to the USB-C) to 5V. The arduino-pico variant's comment numbers the
  same pads the other way, starting at 5V, so use GPIO names, not pad numbers, when comparing the two.
- Bottom pads (solder-only): P2 = GND, GP17–GP20; P3 = GP21–GP25.
- **5V pad = the USB-C VBUS directly.** There's an ESD diode (ESD5451N) and no series diode. 3V3 comes from an ME6217C33M5G
  regulator. Its current rating isn't on the schematic (**verify**); this design's 3V3 load is a few mA plus the RP2350.
- Onboard WS2812B on **GP16**, powered from 3V3. Not used: the external NeoPixel (LED1, through U9) is the mode LED.
- USB-C has 5.1 kΩ CC pull-downs (R1/R3), so it's a **device only**, as on the Plus-W.
- **Flash:** the schematic shows a **W25Q16JVUXIQ (16 Mbit = 2 MB)**; the wiki and the arduino-pico board file say 4 MB. The
  `rp2350_zero` env sets `board_upload.maximum_size = 2097152`. Settings (last 4 kB) then sit at 0x101FF000, which exists on either
  chip [CODE platformio.ini; platform `builder/main.py`; checked in the build output].
- **Stepping:** not stated. Erratum E9 (the pull-down/leakage erratum, §4.1) affects **A2 only** [DS RP2350 Appendix C.2.1, D.5.1].
  The debug boot line prints `chip version`, which pico-sdk's `rp2350_chip_version()` returns as 2 for A2 [DS pico-sdk `platform.c`].
  PIO-USB relies on the internal pull-downs on D+/D−, so on the Zero **fit R17/R18 from the start** (§4.7). If the chip is A2, check at
  T6/T11 that unplugging a controller is detected.
- 5 V tolerance of the RP2350A's pads: not checked for the QFN-60 package. The design doesn't rely on it (§5 rule 2); every 5 V
  signal goes through U2–U9, and GP26–29 (ADC) carry none of them.

**GPIO map (Zero)** [CODE `Board_RP2350.h`, profile `RP_HW_ZERO`]:

| GPIO | Pad | Function | Same as Plus-W? |
|---|---|---|---|
| GP0 / GP1 | P1-1 / P1-2 | UART0 TX → U3 / RX ← U2 (TRS MIDI) | yes |
| GP2 / GP3 / GP4 | P1-3…5 | GB clock / data to GB / data from GB (U4–U6 A side) | yes |
| GP5 | P1-6 | U4 DIR | yes |
| GP6 / GP7 | P1-7 / P1-8 | USB host D+ / D− | yes |
| GP8 / GP9 | P1-9 / P1-10 | **reserved:** UART1 TX → WIDI RX / RX ← WIDI TX (phase W) | no (Plus-W: NeoPixel / button) |
| GP10 / GP11 | P1-11 / P1-12 | Host EN / FAULT | yes |
| GP12 | P1-13 | Mode button (SW3 to GND) | moved from GP9 |
| GP13 | P1-14 | NeoPixel data → U9 | moved from GP8 |
| GP14 / GP15 | P1-15 / P1-16 | **reserved:** WIDI S1 (connected) / S2 (role) (phase W) | — |
| GP26–GP29 | P1-17…20 | spare (ADC pins) | — |
| GP16 | onboard | WS2812B (unused) | — |
| GP17–GP25 | bottom pads | unused | — |

- Status LED: none (`RP_PIN_STATUS_LED = -1`); the firmware skips it.
- `Serial2` defaults to GP8/GP9 on this board [DS arduino-pico `variants/waveshare_rp2350_zero/pins_arduino.h`], which is why the WIDI
  goes there. A host test fails if anything else is given GP8, GP9, GP14 or GP15 in this profile.
- Power and every circuit outside U1 are as in §4.2–4.9; +5V comes from P1-23 and 3V3 from P1-21.
- Wire map: [`RP2350_ZERO_WIREMAP.md`](RP2350_ZERO_WIREMAP.md).

**Considered and deferred: Waveshare RP2350-USB-C** (second USB-C wired to PIO-USB on GP12/GP13) [DS Waveshare RP2350-USB-C
schematic and product page]. It would remove J3, U7, U8, C9–C11 and R11–R18, but as drawn its second port is a device: R13 1.5 kΩ D+
pull-up and R18/R19 5.1 kΩ CC pull-downs are fitted, and the CC pull-ups R20/R21 are not. The CC part is confirmed on the board by the
owner: the "0" pads carry the 5.1 kΩ parts and the "1" pads are empty. Host use: move CC to the "1" pads (remove R18/R19, fit R20/R21
with Rp, 56–68 kΩ), and remove R13 if it is fitted (it is drawn fitted; Pico-PIO-USB's device mode needs it [DS repo
`examples/C/01_USB/README.md`], and Waveshare ships a device firmware for this board). That port's **VBUS is wired straight to VSYS** (the main USB-C VBUS): no current limit, no FAULT, and
no way to add U7 without cutting copper (no layout files are published). Revisit after the Zero passes T6 and T11. Its flash is a
W25Q16JV (2 MB) [DS].

### 4.13 Bluetooth via CME WIDI Core (phase W, planned, not built)

Parts ordered; firmware not written. Built behind its own flag once the Zero works without it.
Source: CME WIDI-Core/CoreX breakout datasheet v1.6 [DS, page numbers below].

- **What it is:** a complete BLE-MIDI device with an embedded antenna (CC2642R). MIDI in and out over a 3.3 V UART; it handles all
  BLE-MIDI framing (p.1, p.7). It can be a **peripheral** (a phone or computer connects to it) or a **central** (it connects to BLE-MIDI
  controllers itself) (p.1, p.7). How it picks a role isn't described in the datasheet; find out on the bench.
- **Wiring (proposed):** VI and ON → +5V (typical application, p.9). WIDI TX → GP9 (UART1 RX); GP8 (UART1 TX) → WIDI RX. Inputs take
  4.1 V max (p.5); RP2350 levels are 3.3 V. **SF → GND** for 31.25 kbaud: the datasheet table says SF has a pull-down but its text says
  "left unconnected (internal pull up)" (p.5), so don't leave it floating. S1 (connected) → GP14, S2 (role, 1 = central) → GP15.
  RS, LB/LG/LR, TCK/TMS and V3 not connected. Supply 7–10 mA (p.7).
- **BT button (SW4):** a tactile switch from the WIDI's BT pin straight to GND, using its internal pull-up (p.5). No GPIO. Hold for more than 3 s
  while running to force peripheral mode and drop the connection; hold while powering up for under 7 s to factory-reset and erase bonds,
  or over 7 s for the bootloader (p.10).
- **BLE status LED (LED2):** a second WS2812B chained from LED1's DOUT (its own 100 nF). Firmware shows S1 = 0 as slow blue blink
  (searching; inference from the LED table, p.10), S1 = 1 with S2 = 0 as steady blue (phone/computer), and S1 = 1 with S2 = 1 as steady
  green (controller). The WIDI's bootloader states only show on its LR/LG pins, which aren't used.
- **Firmware (planned):** WIDI input joins the merged stream as another source (same per-source parser and clock-source rule as §6.5);
  generated MIDI also goes to the WIDI. Measured cost of a second UART on this core: 56 bytes of flash, no RAM (`Serial2` already exists).
- **On/off switch (open):** a DPDT could turn the WIDI off in the final design. If its power is cut while GP8 still drives its RX pin, the
  pin could back-power it through its input protection (inference; not in the datasheet). Options: switch the ON pin instead (ON to GND
  turns it off, p.4), or use the second pole to break the GP8 line. Decide before phase W.
- **Enclosure:** a metal box (the 1590B in §8 is aluminium) would block BLE, whichever Bluetooth option is used.

---

## 5. Electrical rules
1. Nothing above 3.3 V connects to an RP2350 pin, including through pull-ups. Every 5 V interface goes through U2, U3, U4–U6, U8 or U9.
2. 5 V tolerance is a **safety margin only**; the design does not rely on it. The datasheet allows up to 5.5 V on FT pins **only while IOVDD is 3.3 V**. With IOVDD at 0 V the limit is 3.63 V [DS RP2350 Table 1680, Table 1673].
3. No ADC pins (GPIO40–47) are used for anything that touches the Game Boy or MIDI.
4. Assume every GPIO starts with its pull-down on (reset state). Any line where that would do harm gets an external pull that overrides it (R20, R22), sized against the 36–113 kΩ internal value.
5. Total current sourced by all GPIOs ≤ 100 mA, and sunk ≤ 100 mA [DS Table 1683]. The design's GPIO loads are a few mA.

---

## 6. Firmware

### 6.1 Toolchain
- **arduino-pico** core (earlephilhower). The board ID is `waveshare_rp2350b_plus_w`, and the core defines `ARDUINO_ARCH_RP2040` and
  `ARDUINO_WAVESHARE_RP2350B_PLUS_W` [DS board JSON].
- PlatformIO environment, to add to `platformio.ini` (exact syntax to confirm at first build):
  ```ini
  [env:rp2350b_plus_w]
  platform = https://github.com/maxgerhardt/platform-raspberrypi.git
  board = waveshare_rp2350b_plus_w
  board_build.core = earlephilhower
  framework = arduino
  board_build.f_cpu = 144000000L      ; must be a multiple of 12 MHz for PIO-USB
  build_flags =
      -DUSE_TINYUSB                    ; Adafruit TinyUSB: device MIDI + host
      ; -DPIO_FRAMEWORK_ARDUINO_ENABLE_BLUETOOTH   ; phase 3 (BLE-MIDI)
  ```
- **The clock setting is required.** The board defaults to 150 MHz [DS JSON], which is not a multiple of 12 MHz.
  PIO-USB needs one [DS Pico-PIO-USB `usb_tx.pio.h`; Adafruit `usbh_helper.h` checks `cpu_hz % 12000000`].
  If anything misbehaves at 144 MHz, use 120 MHz instead.

### 6.2 Core and PIO allocation
- **core0:** `setup()`/`loop()`, which runs the Arduinoboy modes, the Game Boy bit-banging, UART MIDI and USB device.
- **core1:** `setup1()`/`loop1()`, which runs `USBHost.begin(1)` and `USBHost.task()`. This is Adafruit's pattern, so the PIO-USB bit-banging happens on core1 [DS Adafruit TinyUSB `serial_host_bridge.ino`].
- PIO blocks (the RP2350 has 3 identical blocks with 4 state machines each [DS RP2350 §11]):

  | Block | User | Notes |
  |---|---|---|
  | one full block | PIO-USB | 1 PIO, 3 state machines, all 32 instructions [DS Pico-PIO-USB README] |
  | one | CYW43 radio | only when Bluetooth is enabled |
  | one | NeoPixel | |

  Set PIO-USB's block **explicitly** (`pio_tx_num`/`pio_rx_num` in `pio_usb_configuration_t`). Don't rely on the defaults:
  Adafruit's example already moves PIO-USB away from the radio's PIO on the Pico W [DS `usbh_helper.h`], but that code
  path only runs for `ARDUINO_RASPBERRY_PI_PICO_W`, not this board. Which block the radio driver claims is a bring-up check (T6).

### 6.3 New board block in `Arduinoboy.ino`
Add an `#elif defined(ARDUINO_ARCH_RP2040)` branch next to the existing per-board blocks [CODE `Arduinoboy.ino:155-250`]:
- Pins: `pinGBClock=2`, `pinGBSerialOut=3`, `pinGBSerialIn=4`, `pinGBClockDir=5`, `pinButtonMode=9`, `pinStatusLed=23`.
- `HardwareSerial *serial = &Serial1;` (GP0/GP1), at 31250 baud.
- Define `USE_RP2350` to select the RP2350 USB MIDI code path. This replaces the `USE_LEONARDO`/`MIDIUSB` code.
- Replace `pinLeds[]` with a "virtual LED" layer (§6.9).

### 6.4 Game Boy link timing (`GB_SET`)
- Implement `GB_SET(cl,out,in)` as **one masked write** of GP2–GP4 (`gpio_put_masked`), so clock and data change together, as on AVR [CODE `Arduinoboy.ino:183`].
- **Minimum pulse widths.** At 144 MHz, back-to-back `GB_SET(0…)`, `GB_SET(1…)` would make a clock-low pulse of only nanoseconds. The existing
  `F_CPU > 24 MHz` workaround only adds time *after* the rising edge [CODE `Mode_MidiGb.ino:114-117`]. So enforce:
  - **clock low ≥ 1 µs and clock high ≥ 1 µs** [EST]. This is a starting point, already slower than the AVR's ≈0.2 µs low
    pulse, and it can be tuned on hardware.
  - Keep each mode's existing delays (e.g. Keyboard's 50 µs, `GB_MIDI_DELAY` 500 µs) [CODE].
- **Clock-direction switching** (U4 DIR = GP5):
  - Entering LSDJ Master Sync: (1) set GP2 to input with pull-up; (2) set GP5 low.
  - Leaving it: (1) set GP2 to output, driving **high**, which is the idle level, while the line is idle; (2) set GP5 high.

  With this order, the only time both sides drive the line is when they drive the same level, so no current flows.
  R5 limits current if the order is ever wrong.
- Keep the timing-critical bit-banging free of USB and radio interrupts. USB host runs on core1; the radio's
  interrupt cost on core0 is a bring-up check (T7).

### 6.5 MIDI routing
- **Inputs:** TRS (UART), USB device, USB host and (later) BLE are merged into **one byte stream** that the modes read
  where they now read `serial->read()`. Each source keeps its own running-status and sysex parser, so messages from different sources never interleave mid-message.
- **Clock source selection:** MIDI clock and start/stop are taken only from the **first source that sends clock**.
  It stays the clock source until it has sent no clock for 500 ms [EST]. This prevents doubled clock when two sources both send it.
- **Outputs:** messages generated by a mode go to TRS OUT and USB device. A settings flag (new EEPROM byte, see §6.8) can add the host port and BLE.
- **Thru:** the README's "MIDI Out doubles as a MIDI Thru" behaviour stays TRS-only, as now.

- **As implemented (phase 2):** `serial` points at `RpMidiPort` (`MidiRouter_RP2350.ino`), so all 7 modes read the merged stream without changes. The five thru echoes now call `midiThru()`, which goes to the TRS jack only. Two behaviour notes:
  - **Messages from USB are also echoed out of TRS MIDI OUT**, so the box works as a USB-to-TRS interface, e.g. DAW clock reaching a TRS synth. They are never echoed back to USB.
  - **LSDJ MI.MAP forwards received messages to USB**, as the Teensy build does, except messages that came from USB.

### 6.6 USB MIDI device (to the computer)
- Use Adafruit TinyUSB `Adafruit_USBD_MIDI` (required because host mode needs `USE_TINYUSB`). It replaces the AVR `MIDIUSB` code and the
  Leonardo endpoint workaround [CODE `UsbMidi.ino:10-62`].
- Sends must never block. Skip sending when the device isn't mounted, and drop the message when there's no buffer room. This keeps the
  non-blocking behaviour of the current AVR patch.

- **Timing risk:** the Adafruit TinyUSB port runs the USB stack from an interrupt on core0, so USB activity can briefly delay the Game Boy bit-banging. When Arduinoboy drives the clock this only stretches a pulse, which the Game Boy tolerates. In **LSDJ Master Sync** the firmware polls the Game Boy's clock, so a long interrupt could miss an edge. Check at T7 with USB connected and busy.

### 6.7 USB MIDI host (controller port)
- `USBHost.configure_pio_usb(1, &cfg)` with `cfg.pin_dp = 6` and an explicit PIO block (§6.2), then `USBHost.begin(1)` on core1 [DS Adafruit API].
- Use TinyUSB's built-in MIDI host driver (`CFG_TUH_MIDI`, enabled in Adafruit's RP2040/RP2350 config [DS]). It supports one device,
  one IN and one OUT endpoint, and 16 virtual cables [DS `README_midi_host.md`].
- Pass received MIDI to core0 through a **lock-free queue**, not by calling mode code from core1.
- Raise GP10 (EN) only after the host stack is running. If GP11 (FAULT) goes low, flash the NeoPixel red and keep running.
- **Latch-off retry (required if U7 is an AP22653A or TPS2553-1):** a latch-off part "will remain latched off until power is cycled or the device enable is toggled" once an overload lasts past its 2–20 ms (6 ms typ) deglitch [DS DS41186].
  - Enabling into C9 at the current limit takes about 150 µF × 5 V ÷ 0.36–0.46 A ≈ 1.6–2.1 ms [EST]. That is close to the 2 ms minimum, so an occasional latch at enable is possible.
  - Rule: if FAULT asserts within 50 ms of enabling, pulse EN low for about 1 ms and re-enable, up to 3 times. Keep the pulse short: the AP22653A discharges OUT through 600 Ω when disabled (τ ≈ 90 ms with C9).
  - After that, retry once a second and show the fault on the NeoPixel.

- **As implemented (phase 3)** in `UsbHost_RP2350.ino`:
  - **PIO block and DMA channel are chosen at start-up**, not hard-coded. On this board the variant's start-up code calls `init_cyw43_wifi()` before `setup()`, so the radio driver always claims a PIO block and two DMA channels, even without Bluetooth.
    - The SDK searches PIO blocks from PIO2 down and shifts the chosen block's pin window to GPIO16–47 to reach the radio pins (36–39), so the radio lands on **PIO2**.
    - NeoPixel claims a PIO0 state machine in its constructor, so PIO-USB takes the first block with nothing claimed (in practice **PIO1**) and resets its pin window to start at GPIO0.
    - PIO-USB claims its DMA channel with `dma_claim_mask()`, which panics on a taken channel, so an unclaimed channel is picked too.
    - Hard-coding PIO2 and DMA 0 (the first version) would have failed at start-up. `RP_PIO_USB_BLOCK` can still force a block.
  - D+ is on GPIO6 and D− on GPIO7.
  - The host stack runs in `setup1()`/`loop1()` on core1, which waits for core0's `boardInit()` before starting.
  - MIDI moves between the cores as USB-MIDI packets through two single-producer/single-consumer rings (`rpHostIn`, `rpHostOut`).
  - Controller MIDI joins the merged stream as `RP_SRC_USB_HOST`, so it is covered by the clock-source rule.
  - Messages the modes generate also go to the controller while one is attached (`RP_SEND_TO_USB_HOST`, default on). Thru and USB-device input are not sent to the controller.
- **FAULT handling:** FAULT is deglitched in both directions (AP22653 t_BLANK 2–20 ms; TPS2553 3–11 ms) [DS], so it is ignored for **25 ms after every EN rising edge**. The quick-retry window is 75 ms. Without this blanking, a latch-off part's FAULT, still low from before an EN pulse, would use up all the retries within milliseconds. The host tests caught this.
- Pico-PIO-USB 0.7.3 is **vendored in `lib/Pico-PIO-USB`** without its `depends=Adafruit TinyUSB Library` line, because arduino-pico already bundles Adafruit TinyUSB and a second copy would conflict.

### 6.7A Lessons from wozlol's RP2040 Host Edition
[github.com/wozlol/arduinoboy-RP2040-USB_MIDI_Host](https://github.com/wozlol/arduinoboy-RP2040-USB_MIDI_Host) (GPL-2.0, read for reference; no code copied) is an RP2040 Arduinoboy with a PIO-USB MIDI host, so its notes are field evidence for this design:
- **Saving settings can hang the box.** `EEPROM.commit()` disables interrupts and waits for the other core to pause. If core1 is mid PIO-USB transfer it may never answer; wozlol added a core1 liveness check that skips the commit. **Here:** once the host runs, `EEPROM_COMMIT()` asks core1 to commit between `USBHost.task()` calls, and core0 waits at most 500 ms (`rpEepromCommit()` in `UsbHost_RP2350.ino`). Bench check: the host port's devices are paused during the flash write (tens of ms); confirm a controller survives a mode change.
- **15 kΩ pull-downs.** wozlol lists two 15 kΩ D+/D− pull-downs as **required** for its host port. This supports fitting R17/R18. On the breadboard, fit them (10 kΩ + 5.1 kΩ) as soon as any device misbehaves.
- **Clock speed.** It requires 120 or 240 MHz and recommends 240 MHz "for maximum MIDI controller compatibility" (on RP2040). This build uses 144 MHz. If controllers enumerate unreliably at T6, try 240 MHz (an overclock on RP2350, rated 150 MHz) as a test.

### 6.7B Web editor
The no-install editor at [woz.lol/arduinoboy](https://woz.lol/arduinoboy/) (source: `WebEditor/` in the repository above) speaks the **original Arduinoboy programmer protocol** (`F0 69 <cmd> … <checksum> F7`, the 65-byte memory image), the same one the Max editor uses. This firmware's `Mode_Programmer.ino` is unchanged, so the editor is expected to work over USB-MIDI:
- The ports are picked by hand from dropdowns; the editor doesn't match port names.
- It sends ENTER_PROGRAMMER from any mode. All 7 modes check for programmer sysex on `serial`, which on RP2350 includes USB-MIDI.
- It needs a browser with Web MIDI and sysex: Chrome, Edge or Firefox, not Safari.
- Verify at T9.

### 6.8 Settings storage
- arduino-pico emulates EEPROM in flash. Call `EEPROM.begin(256)` before first use, and call **`EEPROM.commit()` after writes**,
  because nothing is saved until then [DS arduino-pico `eeprom.rst`]. Add `commit()` to:
  - `setMode()` [CODE `Mode.ino:34`];
  - `initMemory()` and `saveMemory()` [CODE `Memory_Functions.ino`].
- Flash wears out faster than real EEPROM [DS]. One commit per button press or editor save is fine.
- New settings bytes (output routing flags, NeoPixel brightness) go after `MEM_MIDIOUT_BYTE_DELAY+1`, and `MEM_MAX` increases [CODE `Arduinoboy.ino:78`].
  Bump `MEM_VERSION_*` so older saved settings are re-initialised.

### 6.9 LEDs
- Swap the 6 physical LEDs for a **virtual-LED layer**. Every existing `digitalWrite(pinLeds[i], x)` [CODE `Led_Functions.ino`, `Mode.ino`]
  sets bit *i*, and a renderer updates the NeoPixel from that state at most every 10 ms [EST].
  The renderer is **never called inside the Game Boy bit-bang loops**.
- Mode colours (proposal):

  | Mode | # | Colour |
  |---|---|---|
  | LSDJ Slave Sync | 0 | red |
  | LSDJ Master Sync | 1 | orange |
  | LSDJ Keyboard | 2 | yellow |
  | Nanoloop | 3 | green |
  | mGB | 4 | cyan |
  | LSDJ MIDI Map | 5 | blue |
  | LSDJ MIDI Out | 6 | magenta |

- Activity (the old LED blinks for sync and notes): a short brightness pulse of the mode colour.
- The status LED (old `pinStatusLed`) maps to onboard LED2 on GP23.
- Host-port FAULT: red flash pattern.
- Keep `startupSequence()` and `showSelectedMode()` as they are, rendered through the virtual layer.
- Brightness is capped by default (e.g. 25 %) [EST], for the power budget.

### 6.10 BLE-MIDI (phase 4, optional)
- **As implemented:** `BleMidiCodec.h` (pure packet codec) and `BleMidi_RP2350.cpp` (BLE glue), built only in **`pio run -e rp2350b_plus_w_ble`**. The main env has no Bluetooth, so bring-up can separate radio problems from everything else.
  - Advertises as "ProMicroGal", with the BLE-MIDI service `03b80e5a-ede8-4b33-a751-6ce34ec4c700` and characteristic `7772e5db-3868-4112-a1a9-f2669d106bf3` (read, write without response, notify; same UUIDs as lathoub/Arduino-BLE-MIDI).
  - BLE input joins the merged stream as `RP_SRC_BLE`, timestamps ignored. Generated MIDI is also sent over BLE (`RP_SEND_TO_BLE`), batched into ≤20-byte packets (default ATT MTU). A sysex that doesn't fit one packet is not sent over BLE.
  - **Why a characteristic subclass:** arduino-pico's `BLECharacteristic::setValue()` notifies later from a pointer to a buffer that the next `setValue()` may `realloc`. `RpBleMidiChar` sends from its own fixed buffer and only once the previous notification has gone out.
  - **Why a `.cpp`, not an `.ino`:** BTstack's `btstack_hid.h` and TinyUSB both define `hid_report_type_t`, and all `.ino` files compile as one unit.
  - No pairing or encryption is requested. Most hosts connect anyway, but some may want pairing; check at T10.
- Enable with `-DPIO_FRAMEWORK_ARDUINO_ENABLE_BLUETOOTH` [DS arduino-pico `platformio.rst`]. Implement a GATT server with the
  arduino-pico `BLEServer` API [DS `ble.rst`], using the standard BLE-MIDI service/characteristic UUIDs (**verify** against the BLE-MIDI spec).
- No ready-made BLE-MIDI library for arduino-pico was found. The closest reference is rppicomidi's Pico-SDK demo.
- Expect timing jitter on the order of the BLE connection interval (7.5–15 ms or longer, chosen by the host). Recommend BLE for notes and mGB,
  **not as the clock source for LSDJ/Nanoloop sync**. The clock-source rule in §6.5 still applies.
- Licensing: BTstack's licence needs checking before any commercial use.

---

## 6A. Implementation phases (firmware)

| Phase | Scope | Status |
|---|---|---|
| 0 | RP2350 board block, PlatformIO env, `GB_SET` masked write with minimum pulse width, clock-direction handling through `pinMode()`, NeoPixel virtual LEDs, EEPROM begin/commit. Feature parity with the Pro Micro build over TRS MIDI. | **Done (compiles)**; untested on hardware |
| 1 | Hardware bring-up T1–T5 and T7 with phase-0 firmware; tune `GB_MIN_PULSE_US` | Waiting on parts |
| 2 | USB-MIDI device via Adafruit TinyUSB; MIDI merge stream behind `serial` (modes read one merged stream); clock-source rule | **Done (compiles, host unit tests pass)**; untested on hardware |
| 3 | USB host on core1 (PIO-USB on an explicit PIO block, TinyUSB MIDI host), EN/FAULT handling, T6/T8 | **Done (compiles, host unit tests pass)**; untested on hardware |
| 4 | BLE-MIDI (optional), T10 | **Done (compiles, host unit tests pass)** in the separate `rp2350b_plus_w_ble` env; untested on hardware |
| Z | RP2350-Zero profile: `RP_HW` build flag with per-board pin defaults, `rp2350_zero` / `rp2350_zero_debug` envs, 2 MB flash setting, no status LED, compile-time profile checks | **Done (compiles, host unit tests pass)**; untested on hardware |
| W | WIDI Core BLE-MIDI on UART1 (§4.13), behind its own flag, plus the BLE status LED | Planned, after the Zero passes T1–T9 |
| 5 | PCB | After phase 3 |

Build notes:
- Envs (Zero, current target): `rp2350_zero` (normal) and `rp2350_zero_debug` (diagnostics). `rp2350_zero`: RAM 37.3 kB (7.1 %), flash 93 kB of 2 MB.
  The Zero build is smaller than the Plus-W's because it has no radio driver (the Plus-W image contains the CYW43 driver even without BLE).
- Envs (Plus-W): `rp2350b_plus_w` (normal), `rp2350b_plus_w_debug` (adds `RP_DEBUG=1` diagnostics on USB serial: boot PIO/DMA, received messages by source, clock-source changes, host and power events, skipped saves), `rp2350b_plus_w_ble` (adds BLE-MIDI). The procedure for each bench test, with its firmware, is in `docs/RP2350_BRINGUP_CHECKLIST.html`.
- `pio run -e rp2350b_plus_w`. Phase 0: RAM 72.7 kB (13.9 %), flash 313 kB. Phase 2: RAM 81.3 kB (15.5 %), flash 346 kB. Phase 3: RAM 99.0 kB (18.9 %), flash 358 kB. Phase 4 (`rp2350b_plus_w_ble`): RAM 118 kB (22.5 %), flash 499 kB.
- `test_host/run.sh` also checks the hardware profiles: each profile's pin defaults, and five configurations that must fail to compile (two functions on one GPIO, profile/board mismatch either way, BLE on the Zero, unknown profile).
- `test_host/run.sh` runs host unit tests of the MIDI router: merging, running status, sysex, real-time, the clock-source rule, USB packets and thru, including BLE as a source (49 checks); the USB host-port power logic against a modelled latch-off switch, plus the PIO/DMA choice (12 checks); and the BLE-MIDI codec (20 checks). They compile the sources against stub Arduino/USB classes, so they test the logic, not the USB hardware.
- The NeoPixel library is pulled from GitHub at a pinned tag, so builds don't depend on the PlatformIO registry.
- The "'GB_SET' redefined" warnings printed while PlatformIO is "Converting Arduinoboy.ino" come from its prototype scan, which ignores `#if`. The real compile has none, and this happens for every board.

## 7. Bring-up and test plan

Work in this order. Each step must pass before the next one starts.

| # | Test | Pass criteria |
|---|---|---|
| T1 | U1 alone: NeoPixel colour cycle, button read; Plus-W: blink GP23; Zero: read the chip version on the debug boot line | Correct pins; NeoPixel works through U9 |
| T2 | Power: measure current at idle, with NeoPixel, with radio on | Record the values; fill in the §4.2 budget |
| T3 | MIDI IN: TRS from a known source, both A/B positions | UART reads correct bytes; RX pin never above 3.3 V (scope) |
| T4 | MIDI OUT: loop back into T3's input, and into a commercial device | Correct bytes; works in both A/B positions |
| T5 | GB link, no Game Boy: scope GP2–GP4 and the B side | B side swings 0–5 V; clock low/high ≥ 1 µs; DIR switching sequence as in §6.4 |
| T6 | USB host: 144 MHz clock, controller enumerates, notes arrive; check PIO block assignment | Notes arrive; FAULT works (short VBUS through a load) and recovers |
| T7 | Each mode against a real Game Boy (DMG and GBC; GBA if available) | Same behaviour as the Pro Micro build; mGB has no dropped notes; LSDJ sync is stable |
| T8 | Merge: TRS + USB device + USB host at once, two clock sources | No corrupted messages; clock taken from one source only |
| T9 | Editor: Max patch connects over USB, settings survive a power cycle | Settings persist |
| T10 | BLE-MIDI from phone/computer. Plus-W: `rp2350b_plus_w_ble`. Zero: WIDI Core, phase W (not built yet) | Notes arrive; measure jitter |
| T11 | Hot-plug: controller in and out 20×; Game Boy plugged into an unpowered board | No resets or hangs; no damage |

---

## 8. Open items

| Item | Owner / how to close |
|---|---|
| Game Boy input-high threshold at 3.3 V vs 5 V drive | No primary source known; test at T7, using VCCB from link pin 1 |
| Which PIO block the radio driver claims (§6.2) | Check at T6 |
| Current draw of the board and radio (§4.2) | T2 |
| BLE-MIDI UUIDs and BTstack licence | Phase 3 |
| Exact switch / jack / USB-C receptacle parts | Once bought (BOM verify items) |
| Enclosure. The old schematic notes a 1590B (106.95 × 52 mm). Aluminium blocks BLE (§4.13) | Decide before PCB layout |
| Zero: chip stepping (E9 on A2) | Debug boot line `chip version` and the package marking, at T1 |
| Zero: ME6217 regulator current rating | Datasheet, before relying on 3V3 for anything more |
| WIDI: how it chooses central or peripheral | Bench, phase W (S1/S2 and the BT button) |
| WIDI: on/off switch without back-powering (§4.13) | Before phase W wiring |

---

## 9. References
Documents supplied by the project owner, or read directly from source:
- Waveshare RP2350B-Plus-W schematic and wiki page.
- Waveshare RP2350-Zero schematic (`RP2350_Zero.pdf`) and wiki page.
- Waveshare RP2350-USB-C schematic (`RP2350-USB-C.pdf`) and product page; github.com/waveshareteam/RP2350-USB-C.
- CME WIDI-Core/CoreX breakout board datasheet, v1.6.
- pico-sdk `src/rp2350/pico_platform/platform.c` (`rp2350_chip_version()`).
- VCC-GND YD-RP2040 2022-V1.1 schematic (the earlier candidate board).
- Raspberry Pi RP2350 datasheet, RP-008373-DS-4 (Tables 1673, 1674, 1680, 1683, 1684; Appendix C.2.1, D.5.1; §11).
- TI TPS2552/TPS2553 datasheet, SLVS841G.
- Diodes AP22652/AP22653/AP22652A/AP22653A datasheet, DS41186 Rev. 5-2.
- TI SN74LVC1T45 datasheet, SCES515N. TI SN74LVC1G07 datasheet, SCES296AG. TI SN74AHCT1G125 datasheet, SCLS378P.
- ST USBLC6-2 datasheet.
- MIDI Manufacturers Association CA-033, *MIDI 1.0 Electrical Specification Update* (2014).
- SparkFun USB C Vertical Breakout schematic, v01.
- Pico-PIO-USB, github.com/sekigon-gonnoc/Pico-PIO-USB (`README.md`, `src/pio_usb_configuration.h`, `src/pio_usb.c`, `src/usb_tx.pio.h`).
- arduino-pico, github.com/earlephilhower/arduino-pico: `variants/waveshare_rp2350b_plus_w/pins_arduino.h`, `variants/waveshare_rp2350_zero/pins_arduino.h`, `tools/json/waveshare_rp2350b_plus_w.json`, `docs/eeprom.rst`, `docs/usb.rst`, `docs/ble.rst`, `docs/platformio.rst`.
- Adafruit_TinyUSB_Arduino: `src/class/midi/README_midi_host.md`, `src/arduino/ports/rp2040/tusb_config_rp2040.h`, `examples/DualRole/CDC/serial_host_bridge/`.
- This repository: `ProMicroGal_KiCad/Arduinoboy.pdf` and the `Arduinoboy/` firmware.

Secondary sources (not primary documents):
- TI E2E / SCEA147 on TXS/TXB oscillation (why those shifters weren't chosen).
