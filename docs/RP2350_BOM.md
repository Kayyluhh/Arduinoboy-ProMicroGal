# ProMicroGal RP2350 Revision — Bill of Materials (draft)

Status: draft for ordering prototype parts. Quantities are per board.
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
| U3 | 1 | TI SN74LVC1G07DBVR (SOT-23-5) | Open-drain buffer. VCC = 3V3; its output tolerates 5V. Input = UART TX. |
| R3 | 1 | 220 Ω | RA: +5V → source pin (Ring for Type A). |
| R4 | 1 | 220 Ω | RC: sink pin (Tip for Type A) → U3 output. |
| C2 | 1 | 100 nF | U3 decoupling. |

Alternative from the MIDI spec (CA-033) for 3.3V: RA = 33 Ω **0.5 W** to 3V3, RC = 10 Ω, still driven by an
open-drain buffer. Not chosen: some receivers draw power from pin 4 and may fail at 3.3V (CA-033 p.5).

## Game Boy link level shifting

| Ref | Qty | Part | Notes |
|---|---|---|---|
| U4, U5, U6 | 3 | TI SN74LVC1T45DBVR (SOT-23-6) | A = 3V3 (MCU side), B = VCCB (GB side). U4 = SC (DIR from GPIO), U5 = SO (DIR tied to VCCA, A→B), U6 = SI (DIR tied to GND, B→A). |
| R5–R7 | 3 | 100 Ω | In series on each B-side line, between the shifter and GB1. Limits contention current and ringing. |
| R8, R9 | 2 | 100 kΩ | B-side pull-ups to VCCB on SC and SI, so these inputs don't float when no cable is connected. |
| R10 | 1 | 10 kΩ | Pull-down on U4 DIR. The default direction is GB→MCU (receive), so a GPIO that isn't configured yet can't cause contention. |
| C3–C8 | 6 | 100 nF | VCCA and VCCB decoupling for each shifter. |
| JP1 | — | 3-pad solder jumper (PCB only) | Selects VCCB from +5V (default) or link pin 1. |

## USB host port (PIO-USB)

| Ref | Qty | Part | Notes |
|---|---|---|---|
| U7 | 1 | TI TPS2553DBVR (SOT-23-6) | Current-limited VBUS switch, input from +5V (pin 40). **verify** that EN is active-high (TPS2552 is the active-low version). |
| R11 | 1 | R_ILIM per TPS2553 datasheet | Set the current limit to about 0.5 A, the USB 2.0 port budget. |
| R12 | 1 | 10 kΩ | Pull-up on the FAULT output to 3V3. Optional; the internal pull-up can do this. |
| R13, R14 | 2 | 56 kΩ | Rp: CC1 and CC2 to +5V. Marks the port as a power source (default USB power). |
| R15, R16 | 2 | 27 Ω | Series D+ / D−, matching the 27 Ω used on the board's own USB (R11/R12 on the Waveshare schematic). |
| R17, R18 | 2 | 15 kΩ | Host pull-downs on D+ / D−. Fit them by default, or leave them unfitted (DNP) if PIO-USB's internal pull-downs prove enough. **verify** in firmware. |
| C9 | 1 | 120–150 µF, 10 V (electrolytic or polymer) | Bulk capacitance on host VBUS. **verify** the USB 2.0 host requirement. |
| C10, C11 | 2 | 100 nF / 1 µF | TPS2553 input and output decoupling, per its datasheet. |
| U8 | 1 | ST USBLC6-2SC6 (SOT-23-6) | ESD protection on D+ / D−. Optional but recommended for an exposed port. |

## Status NeoPixel

| Ref | Qty | Part | Notes |
|---|---|---|---|
| LED1 | 1 | WS2812B (5050), or WS2812B-2020 if space is tight | Powered from +5V. |
| U9 | 1 | TI SN74AHCT1G125DBVR (SOT-23-5) | 3.3V → 5V data buffer. VCC = +5V, OE tied to GND. |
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
| GP7 | USB host D− (PIO-USB, D+ + 1) |
| GP8 | NeoPixel data → U9 |
| GP9 | Mode button (to GND) |
| GP10 | TPS2553 EN |
| GP11 | TPS2553 FAULT |
| GP23 | Onboard LED2 (status) |
| GP36–39 | Reserved: onboard radio (RM2) |
| GP46 / GP47 | Reserved: VSYS sense / PSRAM CS (onboard) |
