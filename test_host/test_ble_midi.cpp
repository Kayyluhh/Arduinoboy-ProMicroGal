// Host unit tests for Arduinoboy/BleMidiCodec.h (BLE-MIDI decode/encode).
#include <cstdio>
#include <vector>
#include "../Arduinoboy/BleMidiCodec.h"

static int failures = 0, checks = 0;
#define CHECK(cond, what) do { checks++; if (!(cond)) { failures++; printf("FAIL: %s (line %d)\n", what, __LINE__); } } while (0)
typedef std::vector<uint8_t> Bytes;

static Bytes dec(RpBleMidiDecoder &d, Bytes p) { Bytes out; d.decode(p.data(), (uint16_t)p.size(), [&](uint8_t b) { out.push_back(b); }); return out; }
static Bytes dec1(Bytes p) { RpBleMidiDecoder d; return dec(d, p); }

int main()
{
  // Decoding
  CHECK((dec1({0x80, 0x80, 0x90, 0x40, 0x7F}) == Bytes{0x90, 0x40, 0x7F}), "single note-on");
  CHECK((dec1({0x80, 0x80, 0x90, 0x40, 0x7F, 0x81, 0x80, 0x41, 0x00}) == Bytes{0x90, 0x40, 0x7F, 0x80, 0x41, 0x00}), "two messages");
  CHECK((dec1({0x80, 0x80, 0x90, 0x40, 0x7F, 0x81, 0x41, 0x7F}) == Bytes{0x90, 0x40, 0x7F, 0x41, 0x7F}), "running status after a timestamp");
  CHECK((dec1({0x80, 0x80, 0x90, 0x40, 0x7F, 0x41, 0x7F}) == Bytes{0x90, 0x40, 0x7F, 0x41, 0x7F}), "running status without a timestamp");
  CHECK((dec1({0x80, 0x80, 0xC2, 0x05, 0x81, 0x06}) == Bytes{0xC2, 0x05, 0x06}), "two-byte running status");
  CHECK((dec1({0x80, 0x80, 0x90, 0x40, 0x81, 0xF8, 0x7F}) == Bytes{0x90, 0x40, 0xF8, 0x7F}), "real-time inside a message");
  CHECK((dec1({0x80, 0x80, 0xF8, 0x81, 0xFA}) == Bytes{0xF8, 0xFA}), "real-time messages");
  CHECK((dec1({0x80, 0x80, 0xF0, 0x69, 0x01, 0x81, 0xF7}) == Bytes{0xF0, 0x69, 0x01, 0xF7}), "sysex in one packet");
  { RpBleMidiDecoder d; Bytes a = dec(d, {0x80, 0x80, 0xF0, 0x69, 0x01});
    Bytes b = dec(d, {0x80, 0x02, 0x03, 0x82, 0xF7});
    a.insert(a.end(), b.begin(), b.end());
    CHECK((a == Bytes{0xF0, 0x69, 0x01, 0x02, 0x03, 0xF7}), "sysex across packets"); }
  { RpBleMidiDecoder d; Bytes a = dec(d, {0x80, 0x80, 0xF0, 0x01, 0x81, 0xF8, 0x02, 0x82, 0xF7});
    CHECK((a == Bytes{0xF0, 0x01, 0xF8, 0x02, 0xF7}), "real-time inside sysex"); }
  CHECK(dec1({0x10, 0x80, 0x90, 0x40, 0x7F}).empty(), "bad header ignored");
  CHECK(dec1({0x80}).empty(), "header-only packet ignored");
  CHECK(dec1({0x80, 0x80, 0x40, 0x7F}).empty(), "data with no running status ignored");

  // Encoding
  { RpBleMidiEncoder e; const uint8_t m[] = {0x90, 0x40, 0x7F};
    CHECK(e.add(m, 3, 0x1234), "add note");
    CHECK((Bytes(e.buf, e.buf + e.len) == Bytes{0xA4, 0xB4, 0x90, 0x40, 0x7F}), "header and timestamp bytes");
    const uint8_t clk[] = {0xF8};
    e.add(clk, 1, 0x1235);
    CHECK((Bytes(e.buf, e.buf + e.len) == Bytes{0xA4, 0xB4, 0x90, 0x40, 0x7F, 0xB5, 0xF8}), "second message, own timestamp"); }
  { RpBleMidiEncoder e; const uint8_t m[] = {0x90, 0x40, 0x7F}; int added = 0;
    while (e.add(m, 3, 0)) added++;
    CHECK(added == 4 && e.len <= RP_BLE_MIDI_MAX_PACKET, "packet full at 20 bytes (1 + 4 x 4)"); }
  { RpBleMidiEncoder e; const uint8_t sx[] = {0xF0, 0x69, 0x01, 0xF7};
    e.add(sx, 4, 5);
    CHECK((Bytes(e.buf, e.buf + e.len) == Bytes{0x80, 0x85, 0xF0, 0x69, 0x01, 0x85, 0xF7}), "sysex framing"); }
  { RpBleMidiEncoder e; uint8_t big[30] = {0xF0}; big[29] = 0xF7;
    CHECK(!e.add(big, 30, 0) && e.len == 0, "oversize sysex refused"); }

  // Round trip
  { RpBleMidiEncoder e; RpBleMidiDecoder d;
    const uint8_t a[] = {0xB0, 0x07, 0x64}, b[] = {0xF8}, c[] = {0xF0, 0x01, 0xF7};
    e.add(a, 3, 100); e.add(b, 1, 101); e.add(c, 3, 102);
    CHECK((dec(d, Bytes(e.buf, e.buf + e.len)) == Bytes{0xB0, 0x07, 0x64, 0xF8, 0xF0, 0x01, 0xF7}), "encode then decode"); }

  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
