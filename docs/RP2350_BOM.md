# ProMicroGal RP2350 Revision — Bill of Materials (draft)

Status: draft for ordering prototype parts. Quantities are per board. Design details are in [`RP2350_SPEC.md`](RP2350_SPEC.md).
Order spares of every small part (passives ×10, SOT-23 ICs ×3–5).
Stock, price and exact footprint were not checked when this was written. Confirm them at the
distributor before ordering. Items marked **verify** are from memory and not confirmed.

## Controller and connectors

| Ref | Qty | Part | Notes |
|---|---|---|---|
| U1 | 1 | Waveshare RP2350B-Plus-W | RP2350B **A4** stepping, CYW43439 (RM2). Powered from its own USB-C (device port). |
| J3 | 1 | SparkFun USB C Vertical Breakout – PTH | USB host port. **Remove R1 and R2 (5.1k pull-downs on CC1/CC2).** Leave the SHLD solder jumper as it is. |
| J1, J2 | 2 | PJ-320 3.5 mm TRS socket | MIDI IN / MIDI OUT (TRS). Confirm that the pin count and normals match the KiCad symbol. |
| GB1 | 1 | Game Boy link socket | Same part and footprint as the current `gb-link-socket`. |
| SW1, SW2 | 2 | DPDT slide switch, e.g. C&K JS202011SCQN | TRS Type A/B swap for MIDI IN and MIDI OUT. **verify** that the part number and footprint fit the enclosure. |
| SW3 | 1 | 6×6 mm tactile switch, e.g. C&K PTS645 series | Mode button, to GND. Uses the internal pull-up. **verify** the variant. |

## MIDI IN (H11L1M)

| Ref | Qty | Part | Notes |
|---|---|---|---|
| U2 | 1 | onsemi H11L1M (DIP-6) or H11L1SM (SMD) | VCC from +5V (board pin 40, VBUS). The output is open-collector. |
| D1 | 1 | 1N4148 (or 1N4148W SMD) | Reverse-protection diode across the opto LED. |
| R1 | 1 | 220 Ω | In series with the opto LED (unchanged). |
| R2 | 1 | 1 kΩ | Output pull-up. **Connect to 3V3, not 5V.** This is the change that makes RX 3.3V-safe. |
| C1 | 1 | 100 nF | Opto VCC decoupling. |

## MIDI OUT (5 V current loop, open-drain driver)

| Ref | Qty | Part | Notes |
|---|---|---|---|
| U3 | 1 | TI SN74LVC1G07DBVR (SOT-23-5) | Open-drain buffer. VCC = 3V3. The input and open-drain output accept up to 5.5 V (VO max 5.5 V); IOL 16 mA at 3 V, so the ≈5 mA loop current is well within rating. Pins: 1 NC, 2 A, 3 GND, 4 Y, 5 VCC [SCES296AG]. Input = UART TX. |
| R3 | 1 | 220 Ω | RA: +5V → source pin (Ring for Type A). |
| R4 | 1 | 220 Ω | RC: sink pin (Tip for Type A) → U3 output. |
| R22 | 1 | 10 kΩ | Pull-up from GP0/U3 input to 3V3. Every RP2350 GPIO **resets with its pull-down on** [RP2350 DS Table 1674], which would turn U3 on and send a long "0" (garbage) to the connected MIDI device during boot. 10 kΩ beats the 36–113 kΩ internal pull-down (≥2.58 V, above VIH 2 V). |
| C2 | 1 | 100 nF | U3 decoupling. |

Alternative from the MIDI spec (CA-033) for 3.3V: RA = 33 Ω **0.5 W** to 3V3, RC = 10 Ω, still driven by an
open-drain buffer. Not chosen: some receivers draw power from pin 4 and may fail at 3.3V (CA-033 p.5).

## Game Boy link level shifting

| Ref | Qty | Part | Notes |
|---|---|---|---|
| U4, U5, U6 | 3 | TI SN74LVC1T45DBVR (SOT-23-6) | A = 3V3 (MCU side), B = VCCB (GB side). **DIR H = A→B, L = B→A** [SCES515N Table 7-1]. U4 = SC (DIR from GPIO), U5 = SO (DIR tied to VCCA), U6 = SI (DIR tied to GND). Pins: 1 VCCA, 2 GND, 3 A, 4 B, 5 DIR, 6 VCCB. |
| R5–R7 | 3 | 100 Ω | In series on each B-side line, between the shifter and GB1. Limits contention current and ringing. |
| R8, R9 | 2 | 100 kΩ | B-side pull-ups to VCCB on SC and SI, so these inputs don't float when no cable is connected. The datasheet says data inputs "must have a logic HIGH or LOW level applied". |
| R20 | 1 | **10 kΩ** | **A-side** pull-up to 3V3 on SC (GP2). For a pin that changes direction, the datasheet asks for the **same** pull on both sides ("both pullup or both pulldown", SCES515N Table 8-2), and the clock idles high. 10 kΩ, not 100 kΩ, so it overrides the RP2350's reset-state pull-down (36–113 kΩ). |
| R21 | — | 100 kΩ (**not fitted**) | A-side pull-down on SO (GP3). Not needed: the RP2350's reset-state pull-down already holds GP3 low [RP2350 DS Table 1674]. Leave the footprint on the PCB. |
| R10 | 1 | 10 kΩ | Pull-down on U4 DIR. The default direction is GB→MCU (receive), so a GPIO that isn't configured yet can't cause contention. |
| C3–C8 | 6 | 100 nF | VCCA and VCCB decoupling for each shifter. |
| JP1 | — | 3-pad solder jumper (PCB only) | Selects VCCB from +5V (default) or link pin 1. |

## USB host port (PIO-USB)

| Ref | Qty | Part | Notes |
|---|---|---|---|
| U7 | 1 | TI TPS2553DBVR (SOT-23-6), **or** Diodes AP22653W6-7 (SOT26) | Current-limited VBUS switch, input from +5V (pin 40). Both parts have the **same pinout**: 1 IN, 2 GND, 3 EN (**active-high**), 4 FAULT, 5 ILIM, 6 OUT [SLVS841G; DS41186]. Avoid the active-low versions (TPS2552, AP22652). The latch-off versions (TPS2553-1, **AP22653AW6-7**) are usable **only** with the firmware retry rule in spec §6.7, because they can latch off while charging C9 at enable. Prefer the non-latching parts. |
| R11 | 1 | 59 kΩ 1% | The same value works for either U7 part. TPS2553: 400–500 mA. AP22653: 361–464 mA, from Diodes' best-fit equations (min 28955/R^1.075, typ 30321/R^1.055, max 31033/R^1.031). TPS2553 figure: This is TI's own worked example for keeping the limit under 500 mA to protect an upstream supply (SLVS841G §9.2.1.2.2). The upstream supply here is the computer's USB port. |
| R12 | 1 | 10 kΩ | Pull-up on the open-drain FAULT output to 3V3. The datasheet test conditions use 10 kΩ; its typical application uses 100 kΩ. Optional if the GPIO's internal pull-up is enabled. |
| R13, R14 | 2 | 56 kΩ | Rp: CC1 and CC2 to +5V. Marks the port as a power source (default USB power). |
| R15, R16 | 2 | 22 Ω | Series D+ / D−. The Pico-PIO-USB README says "Series 22ohm resitors are better". |
| R17, R18 | 2 | 15 kΩ | Host pull-downs on D+ / D−. **Breadboard:** leave off (Pico-PIO-USB turns on the internal pull-downs). **Final PCB: fit them.** The RP2350's GPIO pull-downs are **36–113 kΩ** [RP2350 DS Table 1683], not the 14.25–15.75 kΩ a USB port uses (the RP2350's own USB PHY pull-down spec, Table 1684). Firmware turns the internal pulls off when these are fitted (spec §4.7). |
| C9 | 1 | 150 µF, 16 V aluminium electrolytic (radial; low-ESR preferred). An aluminium-polymer electrolytic also works. **Not a film capacitor.** Polarised: + to host VBUS. | Bulk capacitance on host VBUS. 120 µF is the **minimum** (TI's typical application shows 120 µF on OUT, labelled "USB requirement"). 150 µF or 220 µF are standard values that are easier to find. Don't go below 120 µF. |
| C10 | 1 | 100 nF ceramic | TPS2553 IN to GND, as close to the IC as possible (datasheet: "0.1µF or greater"). |
| C11 | 1 | 1 µF ceramic | Optional local OUT capacitor next to the switch (the datasheet characterises switching with C_L = 1 µF). C9 is the bulk cap at the port. |
| U8 | 1 | ST USBLC6-2SC6 (SOT-23-6) | ESD protection on D+ / D−. Pins: 1 & 6 = I/O1, 3 & 4 = I/O2, 2 = GND, 5 = VBUS (to host VBUS) [ST USBLC6-2 datasheet]. Optional but recommended for an exposed port. |

## Status NeoPixel

| Ref | Qty | Part | Notes |
|---|---|---|---|
| LED1 | 1 | WS2812B (5050), or WS2812B-2020 if space is tight | Powered from +5V. |
| U9 | 1 | TI SN74AHCT1G125DBVR (SOT-23-5) | 3.3V → 5V data buffer. VCC = +5V (operating range 4.5–5.5 V); TTL inputs, VIH 2 V, so it accepts 3.3 V logic. /OE tied to GND (enabled). Pins: 1 /OE, 2 A, 3 GND, 4 Y, 5 VCC [SCLS378P]. |
| R19 | 1 | 330 Ω | In series on the data line, at the LED end. |
| C12, C13 | 2 | 100 nF | LED and U9 decoupling. |

## Power

| Ref | Qty | Part | Notes |
|---|---|---|---|
| C14 | 1 | 10 µF | Bulk on the +5V rail (pin 40). |

The whole design runs from the computer's USB port through the RP2350B-Plus-W's pin 40 (VBUS).
The MIDI device on the host port shares that budget, which is typically 500 mA from a USB 2.0 port.

## Removed from the Pro Micro design

Pro Micro, the six mode LEDs and their 2.2 kΩ resistors, the DIN jacks, and the BOB-12009 (it's
not needed with the SN74LVC1T45).

## Proposed GPIO map (RP2350B-Plus-W, header pins only, no ADC pins)

| GPIO | Function |
|---|---|
| GP0 | UART0 TX → U3 (MIDI OUT) |
| GP1 | UART0 RX ← U2 (MIDI IN) |
| GP2 | GB SC (via U4) |
| GP3 | GB SO (via U5) |
| GP4 | GB SI (via U6) |
| GP5 | U4 DIR (high = MCU drives the clock) |
| GP6 | USB host D+ (PIO-USB) |
| GP7 | USB host D− (PIO-USB default pinout `PIO_USB_PINOUT_DPDM`: D− = D+ + 1) |
| GP8 | NeoPixel data → U9 |
| GP9 | Mode button (to GND) |
| GP10 | TPS2553 EN |
| GP11 | TPS2553 FAULT |
| GP23 | Onboard LED2 (status) |
| GP36–39 | Reserved: onboard radio (RM2) |
| GP46 / GP47 | Reserved: VSYS sense / PSRAM CS (onboard) |

---

## RP2350-Zero build (prototype #2, current bring-up target)

Same circuits as above around a different module (spec §4.12). Phase W parts are for the WIDI Core
Bluetooth module (spec §4.13); leave them off until the Zero works without Bluetooth.

| Ref | Qty | Part | Notes |
|---|---|---|---|
| U1 | 1 | Waveshare RP2350-Zero | Replaces the RP2350B-Plus-W. Its 5V pad (P1-23) is the USB VBUS; 3V3 pad is P1-21. Pin map: spec §4.12. |
| R17, R18 | 2 | 15 kΩ (breadboard: 10 kΩ + 5.1 kΩ in series) | **Fit from the start** on the Zero: its chip stepping is unknown, and erratum E9 (A2 only) involves the pull-downs PIO-USB relies on. |
| U10 | 1 | CME WIDI Core (embedded antenna; **not** the CoreX, which needs an external antenna) | Phase W. VI and ON → +5V, SF → GND, TX → GP9, RX ← GP8, S1 → GP14, S2 → GP15. |
| SW4 | 1 | 6×6 mm tactile switch (same as SW3) | Phase W. WIDI BT pin to GND. Pairing / reset button; no GPIO. |
| LED2 | 1 | WS2812B (or a second NeoPixel module) | Phase W. BLE status. DIN ← LED1 DOUT; +5V and GND. |
| C15 | 1 | 100 nF | Phase W. LED2 decoupling. |

Everything else in the sections above is unchanged, including U9 (the NeoPixels still run from 5 V).
The Plus-W's onboard LED2 (GP23) has no equivalent; the Zero build has no status LED.

---

## Master ordering list (all sections combined)

This is the single list to order from. "Per board" is the count for one finished unit. "Suggested
order" adds spares for prototyping and for parts lost while soldering. Resistors are listed as
values; for breadboard prototyping use through-hole (1/4 W) parts. For the PCB, 0402 is fine for
most passives, but a few parts need a larger package. See "Final PCB notes" below.

### ICs and semiconductors

| Part number | Description | Package | Per board | Refs | Suggested order |
|---|---|---|---|---|---|
| SN74LVC1T45DBVR (TI) | 1-bit dual-supply level translator | SOT-23-6 | 3 | U4, U5, U6 | 8 |
| SN74LVC1G07DBVR (TI) | Open-drain buffer (MIDI OUT) | SOT-23-5 | 1 | U3 | 3 |
| SN74AHCT1G125DBVR (TI) | 3.3V→5V buffer (NeoPixel data) | SOT-23-5 | 1 | U9 | 3 |
| TPS2553DBVR (TI) **or** AP22653W6-7 (Diodes) | Current-limited USB power switch (active-high EN, constant-current/auto-recovery). The two are pin-compatible | SOT-23-6 / SOT26 | 1 | U7 | 3 |
| USBLC6-2SC6 (ST) | USB D+/D− ESD protection | SOT-23-6 | 1 | U8 | 3 |
| H11L1M (onsemi) | Schmitt-trigger opto (MIDI IN) | DIP-6 (or H11L1SM SMD) | 1 | U2 | 2 |
| 1N4148 | Small-signal diode | DO-35 (or 1N4148W SOD-123) | 1 | D1 | 5 |
| WS2812B | Addressable RGB LED | 5050 (or 2020) | 1 | LED1 | 3 |

### Modules, connectors and switches

| Part | Description | Per board | Refs | Suggested order |
|---|---|---|---|---|
| Waveshare RP2350B-Plus-W | MCU board (A4 stepping), prototype #1 | 1 | U1 | 1 (already have) |
| Waveshare RP2350-Zero | MCU board, prototype #2 (replaces the Plus-W) | 1 | U1 | 1 (ordered) |
| CME WIDI Core | BLE-MIDI module, phase W | 1 | U10 | 1 (ordered) |
| SparkFun USB C Vertical Breakout – PTH | USB host port (remove R1, R2) | 1 | J3 | 1–2 |
| PJ-320 3.5 mm TRS socket | MIDI IN / OUT | 2 | J1, J2 | 4 |
| Game Boy link socket | Same as current `gb-link-socket` | 1 | GB1 | 2 |
| DPDT slide switch (e.g. C&K JS202011SCQN, **verify**) | TRS A/B select | 2 | SW1, SW2 | 4 |
| 6×6 mm tactile switch (e.g. C&K PTS645, **verify**) | Mode button; WIDI BT button (Zero build) | 1 (2 with the WIDI) | SW3, SW4 | 3 |

### Resistors

| Value | Per board | Refs | Suggested order |
|---|---|---|---|
| 22 Ω | 2 | R15, R16 | 10 |
| 100 Ω | 3 | R5, R6, R7 | 10 |
| 220 Ω | 3 | R1, R3, R4 | 10 |
| 330 Ω | 1 | R19 | 10 |
| 1 kΩ | 1 | R2 | 10 |
| 10 kΩ | 4 | R10, R12, R20, R22 | 10 |
| 15 kΩ | 2 (PCB only) | R17, R18 | order with PCB parts |
| 56 kΩ | 2 | R13, R14 | 10 |
| 100 kΩ | 2 (+R21 not fitted) | R8, R9 | 10 |
| 59 kΩ **1%** | 1 | R11 | 5 |

**Using resistors you already have.** None of these values is critical to the exact ohm:

| Ref | Listed | Also fine | Why |
|---|---|---|---|
| R11 | 59 kΩ 1% | 56, 62 or 68 kΩ | Sets the U7 current limit. From the datasheet equations: 56 kΩ gives TPS2553 422–522 mA, AP22653 382–489 mA; 68 kΩ gives 347–435 / 310–400 mA. Don't go below 56 kΩ, or the maximum climbs past ≈500 mA. |
| R13, R14 | 56 kΩ | 47 or 68 kΩ | USB-C Rp pull-ups. With a device's 5.1 kΩ, the CC pin sits at 0.49 V (47 kΩ) or 0.35 V (68 kΩ), still the "default USB power" level. That threshold (about 0.66 V) is from memory of the USB Type-C spec, so treat it as not yet checked. |
| R17, R18 | 15 kΩ | leave off on the breadboard | Fit on the PCB (see the R17/R18 row above). |
| R15, R16 | 22 Ω | 27–33 Ω | USB series resistors. |
| R19 | 330 Ω | 220–470 Ω | NeoPixel data series resistor. |
| R8, R9 | 100 kΩ | 47–100 kΩ | Weak B-side pull-ups. |
| R20, R22 | 10 kΩ | 4.7–10 kΩ | Must override the internal 36–113 kΩ pull-down. |
| R1, R3, R4 | 220 Ω | keep 220 Ω | Set by the MIDI spec (CA-033). |

**Prototype #1, as built** (on-hand substitutes chosen by the owner):

| Ref | Value used | Effect |
|---|---|---|
| R15, R16 | 33 Ω | None of note (USB series resistors). |
| R13, R14 | 68 kΩ (same value on both CC pins) | CC still reads "default USB power" (≈0.35 V on a 5.1 kΩ Rd). |
| R11 | 68 kΩ | Host-port limit 347–435 mA (TPS2553) or 310–400 mA (AP22653). If a controller trips it, change to 56 kΩ. |
| C14 | 10 µF 16 V, ceramic or electrolytic | Electrolytic: + to +5V. |
| R17, R18 | 15 kΩ ordered with the PCB parts; breadboard: 10 kΩ + 5.1 kΩ | wozlol's RP2040 host port lists these as **required**, so fit **10 kΩ + 5.1 kΩ in series = 15.1 kΩ** at the first sign of an enumeration problem (or from the start). All resistors used are 1%. |

### Capacitors

| Value | Per board | Refs | Suggested order |
|---|---|---|---|
| 100 nF ceramic | 11 (12 with the WIDI) | C1, C2, C3–C8, C10, C12, C13, C15 | 30 |
| 1 µF ceramic | 1 | C11 | 10 |
| 10 µF ceramic or electrolytic | 1 | C14 | 5 |
| 150 µF (≥120 µF), 16 V aluminium electrolytic, radial (polymer electrolytic OK; not film) | 1 | C9 | 3 |

### Breadboard prototyping only (not on the final PCB)

| Part | Qty | For |
|---|---|---|
| SOT-23-6 to DIP breakout board (the common double-sided SOT23-6 / SC70-6 kind is fine) | 7 (a 20-pack covers spares) | U3–U9, i.e. all the SOT-23 ICs |
| WS2812B on a breakout, or a single "NeoPixel" module | 1 (2 with the WIDI) | LED1, LED2 (5050 parts are hard to hand-wire) |

**Separate SOT-23-5 breakouts aren't needed.** A SOT-23-5 part has the same body and 0.95 mm pitch
as a SOT-23-6, but no middle pin on the top side. Fit it on the **SOT-23-6 side** of the breakout,
which is the 0.95 mm side; the SC70 side is 0.65 mm and too small. Line up pin 1 with the dot, then map the pins:

| SOT-23-5 chip pin | Breakout pad / header |
|---|---|
| 1, 2, 3 | 1, 2, 3 |
| 4 | 4 |
| 5 | **6** |
| — | 5 = no connection; leave its header pin unwired |

For U3 (SN74LVC1G07) and U9 (SN74AHCT1G125), chip pin 5 is VCC, so VCC comes out on **header 6**.
This is confirmed in both datasheets (SCES296AG, SCLS378P). The order
part numbers are the DBV (SOT-23) versions. Don't confuse them with the DCK (SC70) versions, although
those would fit the SC70 side of the same breakout.

---

## Final PCB notes

### USB host port: use a board-mount USB-C receptacle

On the PCB, replace the SparkFun breakout (J3) with a USB-C receptacle soldered straight onto the
board. It's lower-profile, mechanically stronger, and the CC resistors, ESD part and VBUS switch
can sit right at the connector. A USB 2.0-only, 16-pin receptacle is enough, because PIO-USB is full-speed only.

| Candidate | Type | Notes |
|---|---|---|
| GCT USB4105-GF-A | 16-pin USB 2.0, horizontal, SMT with through-hole shell legs | Widely used. **verify** the footprint and how far it overhangs the board edge. |
| HRO TYPE-C-31-M-12 | 16-pin USB 2.0, horizontal, SMT | Common at JLCPCB/LCSC. **verify** the footprint. |
| Vertical USB-C receptacle | 16-pin, vertical | Only if the enclosure needs the port facing up, like the current breakout. Choose once the enclosure is fixed. |

Wiring for a host receptacle:
- Join A6 to B6 (D+) and A7 to B7 (D−).
- Give CC1 and CC2 **separate** 56 kΩ pull-ups to +5V (R13, R14).
- Fit **no** 5.1 kΩ pull-downs.
- Take VBUS from the TPS2553 output.
- Connect the shield to GND.
- Place the USBLC6-2SC6 next to the connector.

### Passive packages if you use 0402

0402 is fine for almost everything. These are the exceptions:

| Ref | Value | Use at least | Why |
|---|---|---|---|
| R3, R4 | 220 Ω (MIDI OUT) | **1206** | The MIDI spec (CA-033) calls for 0.25 W. If the cable is shorted, RA dissipates about 5 V² / 220 Ω ≈ 114 mW. A typical 0402 is rated about 1/16 W (62.5 mW). |
| R5–R7 | 100 Ω (GB link series) | **0603** or larger | During bus contention up to about 50 mA can flow briefly, which is more than an 0402 should take. |
| C9 | 150 µF | Aluminium electrolytic (radial or SMD can) | Not available as 0402. |
| C14, C11 | 10 µF, 1 µF on the 5V rail | **0603** or larger (0805 for 10 µF) | Small ceramic capacitors lose a lot of their capacitance under DC voltage (DC-bias derating). This is worst in 0402 at 5 V. |
| C1–C8, C10, C12, C13 and the rest of the resistors | — | 0402 OK | Low power and low voltage. |

Hand-soldering 0402 is much harder than 0603. If you'll assemble the board by hand rather than with a
stencil and reflow, 0603 is a reasonable middle ground. All of the power and derating points above still apply.
