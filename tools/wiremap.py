#!/usr/bin/env python3
"""Single source of truth for the RP2350 wire maps.

Edit COMPONENTS (shared circuits) or PROFILES (the MCU module and what differs
per board), then run:  python3 tools/wiremap.py
It rewrites one wire map per board profile (net table + per-component pin
table): docs/RP2350_WIREMAP.md (RP2350B-Plus-W) and docs/RP2350_ZERO_WIREMAP.md
(RP2350-Zero). It fails if a net has only one connection (unless in SINGLE_OK).
Reference designators and values follow docs/RP2350_BOM.md; GPIOs follow the
RP_HW profiles in Arduinoboy/Board_RP2350.h.
"""
import collections, os, sys

# ref: (part / value, block, [(pin number, pin name, net or None for NC), ...])
COMPONENTS = collections.OrderedDict([
  # ---- Block A: MCU (U1 comes from the board profile, see PROFILES) -------
  ("C14", ("10 µF 16 V (+ to +5V)", "A MCU", [("+", "+", "+5V"), ("-", "-", "GND")])),

  # ---- Block B: MIDI IN (TRS) ------------------------------------------------
  ("J1", ("PJ-320 TRS socket, MIDI IN", "B MIDI IN", [
    ("T", "Tip", "J1_TIP"), ("R", "Ring", "J1_RING"),
    ("S", "Sleeve (MIDI IN shield: not grounded, CA-033)", None), ("TN", "Tip normal", None), ("RN", "Ring normal", None)])),
  ("SW1", ("DPDT slide, MIDI IN Type A/B (A = 2-1 and 5-4)", "B MIDI IN", [
    ("2", "pole 1 common", "J1_TIP"), ("1", "pole 1, position A", "MIDIIN_SNK"), ("3", "pole 1, position B", "MIDIIN_SRC"),
    ("5", "pole 2 common", "J1_RING"), ("4", "pole 2, position A", "MIDIIN_SRC"), ("6", "pole 2, position B", "MIDIIN_SNK")])),
  ("R1", ("220 Ω", "B MIDI IN", [("1", "", "MIDIIN_SRC"), ("2", "", "MIDIIN_LED")])),
  ("D1", ("1N4148 (reverse protection)", "B MIDI IN", [("K", "cathode", "MIDIIN_LED"), ("A", "anode", "MIDIIN_SNK")])),
  ("U2", ("H11L1M opto-isolator", "B MIDI IN", [
    ("1", "anode", "MIDIIN_LED"), ("2", "cathode", "MIDIIN_SNK"), ("3", "NC", None),
    ("4", "Vo (open collector)", "MIDI.RX"), ("5", "GND", "GND"), ("6", "VCC", "+5V")])),
  ("C1", ("100 nF (U2 VCC)", "B MIDI IN", [("1", "", "+5V"), ("2", "", "GND")])),
  ("R2", ("1 kΩ (pull-up to 3V3, not 5V)", "B MIDI IN", [("1", "", "+3V3"), ("2", "", "MIDI.RX")])),

  # ---- Block C: MIDI OUT (TRS) -----------------------------------------------
  ("U3", ("SN74LVC1G07DBVR open-drain buffer", "C MIDI OUT", [
    ("1", "NC", None), ("2", "A", "MIDI.TX"), ("3", "GND", "GND"), ("4", "Y", "MIDIOUT_DRV"), ("5", "VCC", "+3V3")])),
  ("C2", ("100 nF (U3 VCC)", "C MIDI OUT", [("1", "", "+3V3"), ("2", "", "GND")])),
  ("R22", ("10 kΩ (holds MIDI.TX idle at reset)", "C MIDI OUT", [("1", "", "+3V3"), ("2", "", "MIDI.TX")])),
  ("R3", ("220 Ω (RA, source; 1206)", "C MIDI OUT", [("1", "", "+5V"), ("2", "", "MIDIOUT_SRC")])),
  ("R4", ("220 Ω (RC, sink; 1206)", "C MIDI OUT", [("1", "", "MIDIOUT_DRV"), ("2", "", "MIDIOUT_SNK")])),
  ("SW2", ("DPDT slide, MIDI OUT Type A/B (A = 2-1 and 5-4)", "C MIDI OUT", [
    ("2", "pole 1 common", "J2_TIP"), ("1", "pole 1, position A", "MIDIOUT_SNK"), ("3", "pole 1, position B", "MIDIOUT_SRC"),
    ("5", "pole 2 common", "J2_RING"), ("4", "pole 2, position A", "MIDIOUT_SRC"), ("6", "pole 2, position B", "MIDIOUT_SNK")])),
  ("J2", ("PJ-320 TRS socket, MIDI OUT", "C MIDI OUT", [
    ("T", "Tip", "J2_TIP"), ("R", "Ring", "J2_RING"), ("S", "Sleeve", "GND"), ("TN", "Tip normal", None), ("RN", "Ring normal", None)])),

  # ---- Block D: Game Boy link ------------------------------------------------
  ("U4", ("SN74LVC1T45DBVR, clock (direction from GP5)", "D GB LINK", [
    ("1", "VCCA", "+3V3"), ("2", "GND", "GND"), ("3", "A", "GB.CLK"), ("4", "B", "GB5_CLK"), ("5", "DIR", "GB.DIR"), ("6", "VCCB", "VCCB")])),
  ("U5", ("SN74LVC1T45DBVR, data to Game Boy (A->B)", "D GB LINK", [
    ("1", "VCCA", "+3V3"), ("2", "GND", "GND"), ("3", "A", "GB.SO"), ("4", "B", "GB5_SO"), ("5", "DIR", "+3V3"), ("6", "VCCB", "VCCB")])),
  ("U6", ("SN74LVC1T45DBVR, data from Game Boy (B->A)", "D GB LINK", [
    ("1", "VCCA", "+3V3"), ("2", "GND", "GND"), ("3", "A", "GB.SI"), ("4", "B", "GB5_SI"), ("5", "DIR", "GND"), ("6", "VCCB", "VCCB")])),
  ("C3", ("100 nF (U4 VCCA)", "D GB LINK", [("1", "", "+3V3"), ("2", "", "GND")])),
  ("C4", ("100 nF (U4 VCCB)", "D GB LINK", [("1", "", "VCCB"), ("2", "", "GND")])),
  ("C5", ("100 nF (U5 VCCA)", "D GB LINK", [("1", "", "+3V3"), ("2", "", "GND")])),
  ("C6", ("100 nF (U5 VCCB)", "D GB LINK", [("1", "", "VCCB"), ("2", "", "GND")])),
  ("C7", ("100 nF (U6 VCCA)", "D GB LINK", [("1", "", "+3V3"), ("2", "", "GND")])),
  ("C8", ("100 nF (U6 VCCB)", "D GB LINK", [("1", "", "VCCB"), ("2", "", "GND")])),
  ("R20", ("10 kΩ (A-side pull-up, clock)", "D GB LINK", [("1", "", "+3V3"), ("2", "", "GB.CLK")])),
  ("R21", ("100 kΩ, NOT FITTED (A-side pull-down, SO)", "D GB LINK", [("1", "", "GB.SO"), ("2", "", "GND")])),
  ("R10", ("10 kΩ (DIR pull-down: receive at reset)", "D GB LINK", [("1", "", "GB.DIR"), ("2", "", "GND")])),
  ("R8", ("100 kΩ (B-side pull-up, clock)", "D GB LINK", [("1", "", "VCCB"), ("2", "", "GB5_CLK")])),
  ("R9", ("100 kΩ (B-side pull-up, SI)", "D GB LINK", [("1", "", "VCCB"), ("2", "", "GB5_SI")])),
  ("R5", ("100 Ω (0603+)", "D GB LINK", [("1", "", "GB5_CLK"), ("2", "", "GB1_CLK")])),
  ("R6", ("100 Ω (0603+)", "D GB LINK", [("1", "", "GB5_SO"), ("2", "", "GB1_SO")])),
  ("R7", ("100 Ω (0603+)", "D GB LINK", [("1", "", "GB5_SI"), ("2", "", "GB1_SI")])),
  ("JP1", ("3-pad solder jumper, VCCB source (default 1-2)", "D GB LINK", [
    ("1", "+5V", "+5V"), ("2", "common", "VCCB"), ("3", "link pin 1", "GB1_VCC")])),
  ("GB1", ("Game Boy link socket (gb-link-socket)", "D GB LINK", [
    ("1", "VDD35", "GB1_VCC"), ("2", "SO", "GB1_SO"), ("3", "SI", "GB1_SI"), ("4", "SD", None), ("5", "SC", "GB1_CLK"), ("6", "GND", "GND")])),

  # ---- Block E: USB host port -------------------------------------------------
  ("U7", ("TPS2553DBVR or AP22653W6-7 power switch", "E USB HOST", [
    ("1", "IN", "+5V"), ("2", "GND", "GND"), ("3", "EN", "USBH.EN"), ("4", "FAULT", "USBH.FAULT"), ("5", "ILIM", "USBH_ILIM"), ("6", "OUT", "VBUS_HOST")])),
  ("C10", ("100 nF (U7 IN)", "E USB HOST", [("1", "", "+5V"), ("2", "", "GND")])),
  ("C11", ("1 µF (U7 OUT)", "E USB HOST", [("1", "", "VBUS_HOST"), ("2", "", "GND")])),
  ("C9", ("150 µF 16 V electrolytic (+ to VBUS_HOST)", "E USB HOST", [("+", "+", "VBUS_HOST"), ("-", "-", "GND")])),
  ("R11", ("68 kΩ 1% as built (59 kΩ nominal), current limit", "E USB HOST", [("1", "", "USBH_ILIM"), ("2", "", "GND")])),
  ("R12", ("10 kΩ (FAULT pull-up)", "E USB HOST", [("1", "", "+3V3"), ("2", "", "USBH.FAULT")])),
  ("R13", ("68 kΩ as built (56 kΩ nominal), CC1 Rp", "E USB HOST", [("1", "", "+5V"), ("2", "", "J3_CC1")])),
  ("R14", ("68 kΩ as built (56 kΩ nominal), CC2 Rp", "E USB HOST", [("1", "", "+5V"), ("2", "", "J3_CC2")])),
  ("R15", ("33 Ω as built (22 Ω nominal), D+ series", "E USB HOST", [("1", "", "USBH.DP"), ("2", "", "J3_DP")])),
  ("R16", ("33 Ω as built (22 Ω nominal), D- series", "E USB HOST", [("1", "", "USBH.DM"), ("2", "", "J3_DM")])),
  ("R17", ("15 kΩ (D+ pull-down; breadboard 10k+5.1k)", "E USB HOST", [("1", "", "J3_DP"), ("2", "", "GND")])),
  ("R18", ("15 kΩ (D- pull-down; breadboard 10k+5.1k)", "E USB HOST", [("1", "", "J3_DM"), ("2", "", "GND")])),
  ("U8", ("USBLC6-2SC6 ESD (optional)", "E USB HOST", [
    ("1", "I/O1", "J3_DP"), ("6", "I/O1", "J3_DP"), ("3", "I/O2", "J3_DM"), ("4", "I/O2", "J3_DM"), ("2", "GND", "GND"), ("5", "VBUS", "VBUS_HOST")])),
  ("J3", ("USB-C host port (SparkFun vertical breakout header; R1/R2 removed)", "E USB HOST", [
    ("7", "VBUS", "VBUS_HOST"), ("6", "CC1", "J3_CC1"), ("5", "D-", "J3_DM"), ("4", "D+", "J3_DP"),
    ("3", "CC2", "J3_CC2"), ("2", "SHLD", "GND"), ("1", "GND", "GND")])),

  # ---- Block F: UI -------------------------------------------------------------
  ("U9", ("SN74AHCT1G125DBVR 3.3 V -> 5 V buffer", "F UI", [
    ("1", "/OE", "GND"), ("2", "A", "UI.PIX"), ("3", "GND", "GND"), ("4", "Y", "PIX_5V"), ("5", "VCC", "+5V")])),
  ("C13", ("100 nF (U9 VCC)", "F UI", [("1", "", "+5V"), ("2", "", "GND")])),
  ("R19", ("330 Ω (at the LED end)", "F UI", [("1", "", "PIX_5V"), ("2", "", "PIX_DIN")])),
  ("LED1", ("WS2812B", "F UI", [("VDD", "VDD", "+5V"), ("DIN", "DIN", "PIX_DIN"), ("VSS", "VSS", "GND"), ("DOUT", "DOUT", None)])),
  ("C12", ("100 nF (LED1 VDD)", "F UI", [("1", "", "+5V"), ("2", "", "GND")])),
  ("SW3", ("6x6 mm tactile, mode button", "F UI", [("1", "side A", "UI.BTN"), ("2", "side B", "GND")])),
])

U1_PLUS_W = ("U1", ("Waveshare RP2350B-Plus-W (header pins)", "A MCU", [
    ("1", "GP0", "MIDI.TX"), ("2", "GP1", "MIDI.RX"), ("3", "GND", "GND"),
    ("4", "GP2", "GB.CLK"), ("5", "GP3", "GB.SO"), ("6", "GP4", "GB.SI"), ("7", "GP5", "GB.DIR"),
    ("8", "GND", "GND"), ("9", "GP6", "USBH.DP"), ("10", "GP7", "USBH.DM"),
    ("11", "GP8", "UI.PIX"), ("12", "GP9", "UI.BTN"), ("13", "GND", "GND"),
    ("14", "GP10", "USBH.EN"), ("15", "GP11", "USBH.FAULT"),
    ("18", "GND", "GND"), ("23", "GND", "GND"), ("28", "GND", "GND"), ("33", "GND", "GND"),
    ("36", "3V3(OUT)", "+3V3"), ("38", "GND", "GND"), ("40", "VBUS", "+5V"),
    ("16,17,19-22,24-27,29", "GP12-GP22", None), ("30", "RUN", None),
    ("31,32,34", "GP40-GP42 (ADC)", None), ("35", "ADC_VREF", None),
    ("37", "3V3_EN", None), ("39", "VSYS", None),
  ]))

# RP2350-Zero: pad names are Waveshare's schematic headers (P1 = the 23 edge pads,
# numbered round the edge from GP0 to 5V; P2/P3 = bottom pads).
U1_ZERO = ("U1", ("Waveshare RP2350-Zero (edge pads P1; bottom pads P2/P3)", "A MCU", [
    ("P1-1", "GP0", "MIDI.TX"), ("P1-2", "GP1", "MIDI.RX"),
    ("P1-3", "GP2", "GB.CLK"), ("P1-4", "GP3", "GB.SO"), ("P1-5", "GP4", "GB.SI"), ("P1-6", "GP5", "GB.DIR"),
    ("P1-7", "GP6", "USBH.DP"), ("P1-8", "GP7", "USBH.DM"),
    ("P1-9", "GP8 (reserved: UART1 TX to WIDI RX, phase W)", None),
    ("P1-10", "GP9 (reserved: UART1 RX from WIDI TX, phase W)", None),
    ("P1-11", "GP10", "USBH.EN"), ("P1-12", "GP11", "USBH.FAULT"),
    ("P1-13", "GP12", "UI.BTN"), ("P1-14", "GP13", "UI.PIX"),
    ("P1-15", "GP14 (reserved: WIDI S1, phase W)", None), ("P1-16", "GP15 (reserved: WIDI S2, phase W)", None),
    ("P1-17..20", "GP26-GP29 (ADC, spare)", None),
    ("P1-21", "3V3", "+3V3"), ("P1-22", "GND", "GND"), ("P1-23", "5V (USB VBUS)", "+5V"),
    ("P2-1", "GND (bottom pad)", "GND"), ("P2-2..5", "GP17-GP20 (bottom pads)", None),
    ("P3-1..5", "GP21-GP25 (bottom pads)", None),
  ]))

PROFILES = [
  { "name": "RP2350B-Plus-W", "flag": "RP_HW_PLUS_W", "file": "RP2350_WIREMAP.md", "u1": U1_PLUS_W,
    "pinword": "U1 is the RP2350B-Plus-W **header** pin number",
    "notes": {
              "UI.PIX": "NeoPixel data, 3.3 V (GP8).", "UI.BTN": "Mode button to GND (internal pull-up, GP9)."},
    "extra": [
      "- **R21** is a not-fitted footprint. U1's onboard LED2 (GP23), BOOT and RESET are on the module and not drawn.",
      "- **R17/R18:** leave off on the breadboard at first; fit if a controller doesn't enumerate (BOM)."]},
  { "name": "RP2350-Zero", "flag": "RP_HW_ZERO", "file": "RP2350_ZERO_WIREMAP.md", "u1": U1_ZERO,
    "pinword": "U1 is the RP2350-Zero pad, named as on Waveshare's schematic (P1-n = edge pad n, round the edge from GP0 to 5V)",
    "notes": {
      "+5V": "U1 P1-23 (5V pad = USB VBUS, no diode). Feeds MIDI loop, opto, host switch, NeoPixel, VCCB (via JP1).",
      "+3V3": "U1 P1-21 (3V3 from the module's ME6217). Logic supply for U3 and the shifters' A side; pull-ups.",
      "UI.PIX": "NeoPixel data, 3.3 V (GP13).", "UI.BTN": "Mode button to GND (internal pull-up, GP12)."},
    "extra": [
      "- **R21** is a not-fitted footprint. The Zero's onboard WS2812B (GP16), BOOT and RUN are on the module and not drawn.",
      "- **R17/R18: fit from the start** on the Zero (chip stepping unknown; spec §4.12).",
      "- **Phase W (not drawn yet):** U10 WIDI Core on GP8/GP9 (UART1) and GP14/GP15 (S1/S2), SW4 from its BT pin to GND, and LED2 chained from LED1 DOUT. Spec §4.13; the on/off switch arrangement is still open.",
      "- The arduino-pico variant numbers the Zero's pads from 5V the other way round; compare by GPIO name."]},
]

POWER = ["+5V", "+3V3", "VCCB", "VBUS_HOST", "GND"]
BUSES = collections.OrderedDict([
  ("MIDI", "MIDI{TX RX}"), ("GB", "GB{CLK SO SI DIR}"),
  ("USBH", "USBH{DP DM EN FAULT}"), ("UI", "UI{PIX BTN}")])
NET_NOTES = {
  "+5V": "U1 pin 40 (VBUS from the computer). Feeds MIDI loop, opto, host switch, NeoPixel, VCCB (via JP1).",
  "+3V3": "U1 pin 36 (3V3 OUT). Logic supply for U3 and the shifters' A side; pull-ups.",
  "VCCB": "Game Boy side of U4-U6. From +5V or the link's pin 1, chosen by JP1.",
  "VBUS_HOST": "Switched, current-limited 5 V for the USB host port (U7 OUT).",
  "GND": "Common ground. Not connected to J1 sleeve (MIDI IN shield).",
  "MIDI.TX": "UART TX (GP0) -> U3 input. R22 holds it high at reset.",
  "MIDI.RX": "U2 open-collector output -> UART RX (GP1). Pulled to 3V3 by R2.",
  "GB.CLK": "Game Boy clock, MCU side. Output in 6 modes, input in LSDJ Master Sync.",
  "GB.SO": "Data MCU -> Game Boy, MCU side.", "GB.SI": "Data Game Boy -> MCU, MCU side.",
  "GB.DIR": "U4 direction: high = MCU drives clock, low = Game Boy drives.",
  "USBH.DP": "PIO-USB D+ (GP6). D- must be the next GPIO.", "USBH.DM": "PIO-USB D- (GP7).",
  "USBH.EN": "U7 enable (active high).", "USBH.FAULT": "U7 fault flag (active low, open drain).",
}
SINGLE_OK = set()

def generate(prof):
    comps = collections.OrderedDict([prof["u1"]])
    comps.update(COMPONENTS)
    notes = dict(NET_NOTES); notes.update(prof["notes"])
    nets = collections.OrderedDict()
    pins_seen = set()
    for ref, (part, block, pins) in comps.items():
        for num, name, net in pins:
            key = (ref, num)
            if key in pins_seen: sys.exit("duplicate pin %s.%s" % key)
            pins_seen.add(key)
            if net: nets.setdefault(net, []).append((ref, num, name))
    problems = [n for n, c in nets.items() if len(c) < 2 and n not in SINGLE_OK]
    if problems: sys.exit("nets with a single connection: " + ", ".join(problems))

    def kind(n):
        if n in POWER: return 0
        if "." in n: return 1
        return 2
    def conn(c): return ", ".join("%s:%s%s" % (r, p, (" (" + nm + ")") if nm and nm not in (p,) else "") for r, p, nm in c)

    out = []
    w = out.append
    w("# RP2350 wire map: %s (`-DRP_HW=%s`)\n" % (prof["name"], prof["flag"]))
    w("Generated by `tools/wiremap.py` from one component list; edit that file, not this one, and re-run it.")
    w("Reference designators and values match `docs/RP2350_BOM.md`. Pin numbers for U2-U9 are from their datasheets")
    w("(spec §4.11); " + prof["pinword"] + ". A connection is written `REF:PIN (pin name)`;")
    w("a dot only ever appears in a net name, where it means a bus member.\n")
    w("## Naming rules\n")
    w("| Pattern | Meaning | Examples |\n|---|---|---|")
    w("| `+5V` `+3V3` `VCCB` `VBUS_HOST` `GND` | Power nets: use power symbols | |")
    w("| `BUS.SIGNAL` | Member of a KiCad group bus on the 3.3 V MCU side; the dot means it is on a bus | `GB.CLK`, `MIDI.TX` |")
    w("| `REF_SIGNAL` | Net that ends at a connector, named after that connector's reference | `J1_TIP`, `GB1_CLK`, `J3_DP` |")
    w("| `BLOCK_SIGNAL` | Net inside one circuit block | `MIDIIN_SRC`, `GB5_CLK` (5 V side), `PIX_DIN` |\n")
    w("Group buses (KiCad bus label syntax): " + ", ".join("`%s`" % v for v in BUSES.values()) + ".")
    w("Each starts at U1 and fans out to one block, so a bus label only appears at U1 and at its block.\n")
    w("Blocks: **A** MCU, **B** MIDI IN, **C** MIDI OUT, **D** Game Boy link, **E** USB host port, **F** UI (NeoPixel, button).\n")

    w("## Nets\n")
    w("| Net | Connections | Notes |\n|---|---|---|")
    for n in sorted(nets, key=lambda n: (kind(n), n)):
        w("| `%s` | %s | %s |" % (n, conn(nets[n]), notes.get(n, "")))
    w("")

    w("## Pins by component\n")
    block = None
    for ref, (part, blk, pins) in comps.items():
        if blk != block:
            block = blk
            w("### Block %s\n" % blk)
        w("**%s**: %s\n" % (ref, part))
        w("| Pin | Name | Net |\n|---|---|---|")
        for num, name, net in pins:
            w("| %s | %s | %s |" % (num, name or "", "`%s`" % net if net else "not connected"))
        w("")

    w("## Notes for drawing it\n")
    w("- **J3 on the PCB:** with a board-mount USB-C receptacle instead of the breakout, connect A4/A9/B4/B9 → `VBUS_HOST`, A5 → `J3_CC1`, B5 → `J3_CC2`, A6 and B6 → `J3_DP`, A7 and B7 → `J3_DM`, A1/A12/B1/B12 and shell → `GND`; A8/B8 (SBU) not connected.")
    w("- **SW1/SW2 pin numbers** follow your old schematic's convention (Type A = 2-1 and 5-4). Check them against the switch you buy.")
    w("- **LED1 pins are by name:** WS2812B 5050 and 2020 packages number their pins differently; take numbers from the part's datasheet (**verify**).")
    w("- **GB1** follows the working Pro Micro build: clock (Pro Micro A0) → GB1 pin 5, data to the Game Boy (A1, `pinGBSerialOut`) → GB1 pin 2, data from the Game Boy (A2, `pinGBSerialIn`) → GB1 pin 3.")
    for line in prof["extra"]: w(line)
    w("- Decoupling caps (C1-C8, C10-C13) go next to the pin they list.")

    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "docs", prof["file"])
    open(path, "w", encoding="utf-8").write("\n".join(out) + "\n")
    print("wrote %s: %d components, %d nets" % (os.path.normpath(path), len(comps), len(nets)))

def main():
    for prof in PROFILES: generate(prof)

if __name__ == "__main__":
    main()
