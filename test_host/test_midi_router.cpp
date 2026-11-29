// Host unit tests for Arduinoboy/MidiRouter_RP2350.ino (merged MIDI input,
// clock-source rule, USB-MIDI packets, thru). Run: test_host/run.sh
#include <cstdio>
#include <vector>
#include <array>
#include <deque>
#include "Arduino.h"
#include "EEPROM.h"
#include "Adafruit_TinyUSB.h"

uint32_t g_millis = 0;
FakeUart Serial1;
FakeEeprom EEPROM;
FakeUsbDevice TinyUSBDevice;
std::deque<std::array<uint8_t, 4>> Adafruit_USBD_MIDI::rx;
std::vector<std::array<uint8_t, 4>> Adafruit_USBD_MIDI::tx;
size_t Adafruit_USBD_MIDI::txCapacity = 1000;

#include "../Arduinoboy/Board_RP2350.h"
#include "../Arduinoboy/MidiRouter_RP2350.ino"

// BLE-MIDI hooks (BleMidi_RP2350.cpp on the device): stand-ins that let the
// test feed decoded BLE bytes in and capture complete messages sent out.
static std::deque<uint8_t> g_bleIn;
static std::vector<std::vector<uint8_t>> g_bleOut;
void rpBleInit() {}
bool rpBlePopByte(uint8_t &b) { if (g_bleIn.empty()) return false; b = g_bleIn.front(); g_bleIn.pop_front(); return true; }
void rpBleSend(const uint8_t *m, uint16_t n) { g_bleOut.push_back(std::vector<uint8_t>(m, m + n)); }
void rpBleService() {}

// Defined in UsbHost_RP2350.ino on the device (core1 side).
RpPacketRing rpHostIn;
RpPacketRing rpHostOut;
volatile bool rpHostMidiMounted = false;
volatile bool rpHostFault = false;

static int failures = 0, checks = 0;
#define CHECK(cond, what) do { checks++; if (!(cond)) { failures++; printf("FAIL: %s (line %d)\n", what, __LINE__); } } while (0)

typedef std::vector<uint8_t> Bytes;
typedef std::array<uint8_t, 4> Pkt;

static void reset()
{
  Serial1.rx.clear(); Serial1.tx.clear();
  Adafruit_USBD_MIDI::rx.clear(); Adafruit_USBD_MIDI::tx.clear();
  Adafruit_USBD_MIDI::txCapacity = 1000;
  TinyUSBDevice.isMounted = true;
  while (rpMidi.available()) rpMidi.read();
  rpTrsParser = RpParser(); rpUsbDevParser = RpParser(); rpUsbHostParser = RpParser(); rpBleParser = RpParser(); rpOutParser = RpParser();
  g_bleIn.clear(); g_bleOut.clear();
  { uint8_t p[4]; while (rpHostIn.pop(p)) {} while (rpHostOut.pop(p)) {} }
  rpHostMidiMounted = false;
  rpClockSource = RP_SRC_NONE; rpClockLastMs = 0; rpLastSource = RP_SRC_NONE;
  g_millis += 10000;
}
static void trs(Bytes b) { for (auto x : b) Serial1.rx.push_back(x); }
static void usb(Pkt p) { Adafruit_USBD_MIDI::rx.push_back(p); }
static void host(Pkt p) { rpHostIn.push(p.data()); }
static std::vector<Pkt> hostSent() { std::vector<Pkt> v; uint8_t p[4]; while (rpHostOut.pop(p)) v.push_back(Pkt{p[0], p[1], p[2], p[3]}); return v; }
struct Got { Bytes bytes; std::vector<RpMidiSource> src; };
static Got readAll()
{
  Got g;
  while (rpMidi.available()) { g.bytes.push_back((uint8_t)rpMidi.read()); g.src.push_back(rpMidi.lastSource()); }
  return g;
}

int main()
{
  // 1. TRS note-on arrives intact and is tagged as TRS.
  reset(); trs({0x90, 0x40, 0x7F});
  { Got g = readAll(); CHECK((g.bytes == Bytes{0x90, 0x40, 0x7F}), "TRS note-on intact");
    CHECK(g.src.size() == 3 && g.src[2] == RP_SRC_TRS, "TRS source tag"); }

  // 2. Running status is expanded into full messages.
  reset(); trs({0x90, 0x40, 0x7F, 0x41, 0x7F});
  CHECK((readAll().bytes == Bytes{0x90, 0x40, 0x7F, 0x90, 0x41, 0x7F}), "running status expanded");

  // 3. Two-byte running status (program change).
  reset(); trs({0xC0, 0x05, 0x06});
  CHECK((readAll().bytes == Bytes{0xC0, 0x05, 0xC0, 0x06}), "program change running status");

  // 4. A real-time byte inside a message is passed straight through.
  reset(); trs({0x90, 0xF8, 0x40, 0x7F});
  CHECK((readAll().bytes == Bytes{0xF8, 0x90, 0x40, 0x7F}), "real-time inside message");

  // 5. Sysex passes through unchanged.
  reset(); trs({0xF0, 0x69, 0x01, 0x02, 0xF7});
  CHECK((readAll().bytes == Bytes{0xF0, 0x69, 0x01, 0x02, 0xF7}), "sysex intact");

  // 6. Sources never interleave: a half-received TRS message waits while a
  //    complete USB message goes ahead, then completes intact.
  reset(); trs({0x90, 0x40});
  usb({0x09, 0x91, 0x3C, 0x64});
  { Got g = readAll(); CHECK((g.bytes == Bytes{0x91, 0x3C, 0x64}), "USB message not interleaved with partial TRS");
    CHECK(!g.src.empty() && g.src[0] == RP_SRC_USB_DEVICE, "USB source tag"); }
  trs({0x7F});
  CHECK((readAll().bytes == Bytes{0x90, 0x40, 0x7F}), "partial TRS message completes intact");

  // 7. USB sysex split over several packets is reassembled.
  reset(); usb({0x04, 0xF0, 0x69, 0x01}); usb({0x04, 0x02, 0x03, 0x04}); usb({0x06, 0x05, 0xF7, 0x00});
  CHECK((readAll().bytes == Bytes{0xF0, 0x69, 0x01, 0x02, 0x03, 0x04, 0x05, 0xF7}), "USB sysex reassembled");

  // 8. Clock-source rule: first source owns clock; others are ignored until
  //    it has been silent for RP_CLOCK_RELEASE_MS.
  reset(); trs({0xF8});
  CHECK((readAll().bytes == Bytes{0xF8}), "first clock source accepted");
  g_millis += 10; usb({0x0F, 0xF8, 0, 0}); usb({0x0F, 0xFA, 0, 0});
  CHECK(readAll().bytes.empty(), "second source's clock/start ignored while first is active");
  usb({0x09, 0x90, 0x30, 0x40});
  CHECK((readAll().bytes == Bytes{0x90, 0x30, 0x40}), "second source's notes still pass");
  g_millis += RP_CLOCK_RELEASE_MS + 1; usb({0x0F, 0xF8, 0, 0});
  CHECK((readAll().bytes == Bytes{0xF8}), "clock source released after silence");
  g_millis += 10; trs({0xF8});
  CHECK(readAll().bytes.empty(), "old source now ignored");

  // 9. Generated output goes to TRS immediately and to USB as packets.
  reset(); rpMidi.write(0x90); rpMidi.write(0x40);
  CHECK((Serial1.tx == Bytes{0x90, 0x40}), "TRS output is immediate, byte by byte");
  CHECK(Adafruit_USBD_MIDI::tx.empty(), "USB waits for a complete message");
  rpMidi.write(0x7F);
  CHECK(Adafruit_USBD_MIDI::tx.size() == 1 && (Adafruit_USBD_MIDI::tx[0] == Pkt{0x09, 0x90, 0x40, 0x7F}), "note-on packet");
  reset(); rpMidi.write(0xF8);
  CHECK(Adafruit_USBD_MIDI::tx.size() == 1 && (Adafruit_USBD_MIDI::tx[0] == Pkt{0x0F, 0xF8, 0, 0}), "clock packet");
  reset(); rpMidi.write(0xC3); rpMidi.write(0x10);
  CHECK(Adafruit_USBD_MIDI::tx.size() == 1 && (Adafruit_USBD_MIDI::tx[0] == Pkt{0x0C, 0xC3, 0x10, 0}), "program change packet");
  reset(); rpMidi.write(0xF2); rpMidi.write(0x01); rpMidi.write(0x02);
  CHECK(Adafruit_USBD_MIDI::tx.size() == 1 && (Adafruit_USBD_MIDI::tx[0] == Pkt{0x03, 0xF2, 0x01, 0x02}), "song position packet");

  // 10. Sysex output (the editor's replies) becomes correct USB packets.
  reset();
  { const uint8_t sx[] = {0xF0, 0x69, 1, 2, 3, 4, 5, 6, 7, 0xF7};   // 10 bytes
    rpMidi.write(sx, sizeof(sx));
    auto &t = Adafruit_USBD_MIDI::tx;
    CHECK(t.size() == 4, "10-byte sysex -> 4 packets");
    if (t.size() == 4) {
      CHECK((t[0] == Pkt{0x04, 0xF0, 0x69, 1}), "sysex packet 1");
      CHECK((t[2] == Pkt{0x04, 5, 6, 7}), "sysex packet 3");
      CHECK((t[3] == Pkt{0x05, 0xF7, 0, 0}), "sysex end packet (1 byte)");
    }
    CHECK(Serial1.tx.size() == sizeof(sx), "sysex also sent to TRS"); }
  reset();
  { const uint8_t sx[] = {0xF0, 1, 2, 3, 0xF7};                      // 5 bytes -> 4 + 6
    rpMidi.write(sx, sizeof(sx));
    auto &t = Adafruit_USBD_MIDI::tx;
    CHECK(t.size() == 2 && (t[1] == Pkt{0x06, 3, 0xF7, 0}), "sysex end packet (2 bytes)"); }

  // 11. A full USB buffer never blocks; the message is dropped.
  reset(); Adafruit_USBD_MIDI::txCapacity = 0;
  rpMidi.write(0x90); rpMidi.write(0x40); rpMidi.write(0x7F);
  CHECK(Adafruit_USBD_MIDI::tx.empty() && Serial1.tx.size() == 3, "full USB buffer: dropped, TRS still sent");
  reset(); TinyUSBDevice.isMounted = false;
  rpMidi.write(0xF8);
  CHECK(Adafruit_USBD_MIDI::tx.empty(), "no USB host: nothing sent");

  // 12. Thru goes to TRS only, never back to USB.
  reset(); midiThru(0x90); midiThru(0x40); midiThru(0x7F);
  CHECK((Serial1.tx == Bytes{0x90, 0x40, 0x7F}) && Adafruit_USBD_MIDI::tx.empty(), "thru is TRS-only");

  // 13. MI.MAP forwarding helpers skip messages that came from USB.
  reset(); usb({0x09, 0x90, 0x40, 0x7F}); readAll();
  usbMidiSendThreeByteMessage(0x90, 0x40, 0x7F);
  CHECK(Adafruit_USBD_MIDI::tx.empty(), "USB-sourced message not echoed back to USB");
  reset(); trs({0x90, 0x40, 0x7F}); readAll();
  usbMidiSendThreeByteMessage(0x90, 0x40, 0x7F);
  CHECK(Adafruit_USBD_MIDI::tx.size() == 1, "TRS-sourced message forwarded to USB");
  reset(); trs({0x90, 0x40, 0x7F}); readAll();
  usbMidiSendTwoByteMessage(0x90, 0x40);
  CHECK(Adafruit_USBD_MIDI::tx.empty(), "two-byte helper ignores note-on, like the Teensy version");

  // 14. Data bytes with no status are ignored.
  reset(); trs({0x40, 0x7F, 0x90, 0x40, 0x7F});
  CHECK((readAll().bytes == Bytes{0x90, 0x40, 0x7F}), "orphan data bytes ignored");

  // 15. USB host (controller) input joins the merged stream, tagged as host.
  reset(); host({0x09, 0x92, 0x24, 0x50});
  { Got g = readAll(); CHECK((g.bytes == Bytes{0x92, 0x24, 0x50}), "host note-on intact");
    CHECK(!g.src.empty() && g.src[0] == RP_SRC_USB_HOST, "host source tag"); }

  // 16. Host input never interleaves with a half-received TRS message.
  reset(); trs({0xB0, 0x07}); host({0x0B, 0xB1, 0x0A, 0x40});
  CHECK((readAll().bytes == Bytes{0xB1, 0x0A, 0x40}), "host message passes a half-received TRS message");
  trs({0x64});
  CHECK((readAll().bytes == Bytes{0xB0, 0x07, 0x64}), "TRS message then completes intact");

  // 17. Clock rule covers the host port too.
  reset(); host({0x0F, 0xF8, 0, 0}); readAll();
  g_millis += 5; trs({0xF8});
  CHECK(readAll().bytes.empty(), "TRS clock ignored while host owns the clock");

  // 18. Generated output reaches the controller only while one is attached.
  reset(); rpMidi.write(0x90); rpMidi.write(0x40); rpMidi.write(0x7F);
  CHECK(hostSent().empty(), "no controller attached: nothing queued for host");
  reset(); rpHostMidiMounted = true;
  rpMidi.write(0x90); rpMidi.write(0x40); rpMidi.write(0x7F);
  { auto v = hostSent(); CHECK(v.size() == 1 && (v[0] == Pkt{0x09, 0x90, 0x40, 0x7F}), "note-on queued for host");
    CHECK(Adafruit_USBD_MIDI::tx.size() == 1, "and still sent to the computer"); }

  // 19. Thru never goes to the host port.
  reset(); rpHostMidiMounted = true; midiThru(0xF8);
  CHECK(hostSent().empty(), "thru is not sent to the host port");

  // 20. The core-to-core ring holds RP_PKT_RING_SIZE-1 packets and refuses more.
  reset();
  { RpPacketRing r; uint8_t p[4] = {0x09, 1, 2, 3}; int pushed = 0;
    while (r.push(p)) pushed++;
    CHECK(pushed == RP_PKT_RING_SIZE - 1, "ring capacity");
    uint8_t q[4]; int popped = 0; while (r.pop(q)) popped++;
    CHECK(popped == pushed && q[3] == 3, "ring drains in order"); }

  // 21. BLE-MIDI input joins the merged stream, tagged as BLE, running status expanded.
  reset(); for (uint8_t b : {0x93, 0x30, 0x40, 0x31, 0x40}) g_bleIn.push_back(b);
  { Got g = readAll(); CHECK((g.bytes == Bytes{0x93, 0x30, 0x40, 0x93, 0x31, 0x40}), "BLE input merged");
    CHECK(!g.src.empty() && g.src[0] == RP_SRC_BLE, "BLE source tag"); }

  // 22. Generated output is also sent over BLE, as complete messages; thru is not.
  reset(); rpMidi.write(0xF8); rpMidi.write(0xB0); rpMidi.write(0x07); rpMidi.write(0x64);
  CHECK(g_bleOut.size() == 2 && (g_bleOut[1] == Bytes{0xB0, 0x07, 0x64}), "generated MIDI sent to BLE");
  reset(); midiThru(0xF8);
  CHECK(g_bleOut.empty(), "thru not sent to BLE");

  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
