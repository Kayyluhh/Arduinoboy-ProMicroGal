/***************************************************************************
 * RP2350 MIDI routing: merged input stream, USB-MIDI device, thru.
 * See RpMidiPort in Board_RP2350.h and docs/RP2350_SPEC.md section 6.5.
 * Compiles only for the RP2350 build.
 ***************************************************************************/
#ifdef USE_RP2350

RpMidiPort rpMidi;
static Adafruit_USBD_MIDI rpUsbMidi;

// ---------------------------------------------------------------------------
// Merged input queue: bytes of complete messages, each tagged with its source.
// ---------------------------------------------------------------------------
#define RP_QUEUE_SIZE 512                       // power of two
static uint8_t  rpQData[RP_QUEUE_SIZE];
static uint8_t  rpQSrc[RP_QUEUE_SIZE];
static uint16_t rpQHead = 0;                    // next write index
static uint16_t rpQTail = 0;                    // next read index
static RpMidiSource rpLastSource = RP_SRC_NONE;
static uint32_t rpDroppedMessages = 0;          // queue full (kept for debugging)

static inline uint16_t rpQCount() { return (uint16_t)(rpQHead - rpQTail) & (RP_QUEUE_SIZE - 1); }
static inline uint16_t rpQFree()  { return (RP_QUEUE_SIZE - 1) - rpQCount(); }

static void rpQPush(const uint8_t *msg, uint16_t len, RpMidiSource src)
{
  if (len > rpQFree()) { rpDroppedMessages++; return; }   // whole message or nothing
  for (uint16_t i = 0; i < len; i++) {
    rpQData[rpQHead] = msg[i];
    rpQSrc[rpQHead]  = src;
    rpQHead = (rpQHead + 1) & (RP_QUEUE_SIZE - 1);
  }
}

// ---------------------------------------------------------------------------
// MIDI 1.0 byte-stream parser: emits complete messages, expands running
// status, passes real-time bytes straight through.
// ---------------------------------------------------------------------------
// RpParser and RpEmit are declared in Board_RP2350.h (the .ino-to-.cpp step
// declares functions before the first type defined in a sketch file).

static uint8_t rpMsgLength(uint8_t status)
{
  if (status < 0xF0) {
    const uint8_t type = status & 0xF0;
    return (type == 0xC0 || type == 0xD0) ? 2 : 3;
  }
  switch (status) {
    case 0xF1: case 0xF3: return 2;   // MTC quarter frame, song select
    case 0xF2:            return 3;   // song position pointer
    default:              return 1;   // tune request, undefined, real-time
  }
}

static void rpParse(RpParser &p, uint8_t b, RpMidiSource src, RpEmit emit)
{
  if (b >= 0xF8) { emit(&b, 1, src); return; }          // real-time: may appear anywhere

  if (b == 0xF0) {                                       // start of sysex
    p.inSysex = true; p.sysexOverflow = false; p.sysexLen = 0;
    p.sysex[p.sysexLen++] = b;
    p.running = 0; p.len = 0;
    return;
  }
  if (p.inSysex) {
    if (b == 0xF7) {
      if (!p.sysexOverflow && p.sysexLen < RP_SYSEX_MAX) {
        p.sysex[p.sysexLen++] = b;
        emit(p.sysex, p.sysexLen, src);
      }
      p.inSysex = false;
      return;
    }
    if (!(b & 0x80)) {
      if (p.sysexLen < RP_SYSEX_MAX) p.sysex[p.sysexLen++] = b; else p.sysexOverflow = true;
      return;
    }
    p.inSysex = false;                                   // a status byte ends an unterminated sysex
  }

  if (b & 0x80) {
    if (b == 0xF7) return;                               // stray end-of-exclusive
    const uint8_t n = rpMsgLength(b);
    p.running = (b < 0xF0) ? b : 0;                      // system common clears running status
    if (n == 1) { emit(&b, 1, src); p.len = 0; return; }
    p.msg[0] = b; p.len = 1; p.need = n;
    return;
  }

  // Data byte
  if (p.len == 0) {
    if (!p.running) return;                              // no status to attach it to
    p.msg[0] = p.running; p.len = 1; p.need = rpMsgLength(p.running);
  }
  p.msg[p.len++] = b;
  if (p.len >= p.need) { emit(p.msg, p.len, src); p.len = 0; }
}

// ---------------------------------------------------------------------------
// Input side
// ---------------------------------------------------------------------------
static RpParser rpTrsParser;
static RpParser rpUsbDevParser;
static RpParser rpUsbHostParser;
static RpParser rpBleParser;

static RpMidiSource rpClockSource = RP_SRC_NONE;
static uint32_t rpClockLastMs = 0;

static inline bool rpIsClockFamily(uint8_t b) { return b == 0xF8 || b == 0xFA || b == 0xFB || b == 0xFC; }

static void rpEmitInput(const uint8_t *msg, uint16_t len, RpMidiSource src)
{
  if (len == 1 && rpIsClockFamily(msg[0])) {
    const uint32_t now = millis();
    const bool held = rpClockSource != RP_SRC_NONE && rpClockSource != src &&
                      (now - rpClockLastMs) < RP_CLOCK_RELEASE_MS;
    if (held) return;                                    // another source owns the clock
#if RP_DEBUG
    if (rpClockSource != src) rpDebugClockSource(src);
#endif
    rpClockSource = src;
    rpClockLastMs = now;
  }
  rpQPush(msg, len, src);
#if RP_DEBUG
  rpDebugLogInput(msg, len, src);
#endif
}

// Number of MIDI bytes in a USB-MIDI 1.0 event packet, indexed by its CIN.
static const uint8_t rpCinLength[16] = { 0, 0, 2, 3, 3, 1, 2, 3, 3, 3, 3, 3, 2, 2, 3, 1 };

static void rpPoll()
{
  while (RP_MIDI_SERIAL.available()) {
    rpParse(rpTrsParser, (uint8_t)RP_MIDI_SERIAL.read(), RP_SRC_TRS, rpEmitInput);
  }
  if (TinyUSBDevice.mounted()) {
    uint8_t pkt[4];
    while (rpUsbMidi.readPacket(pkt)) {
      const uint8_t n = rpCinLength[pkt[0] & 0x0F];
      for (uint8_t i = 0; i < n; i++) rpParse(rpUsbDevParser, pkt[1 + i], RP_SRC_USB_DEVICE, rpEmitInput);
    }
  }
  {
    uint8_t pkt[4];                                      // from the USB host port (core1)
    while (rpHostIn.pop(pkt)) {
      const uint8_t n = rpCinLength[pkt[0] & 0x0F];
      for (uint8_t i = 0; i < n; i++) rpParse(rpUsbHostParser, pkt[1 + i], RP_SRC_USB_HOST, rpEmitInput);
    }
  }
  {
    uint8_t b;                                           // from BLE-MIDI (already de-framed)
    while (rpBlePopByte(b)) rpParse(rpBleParser, b, RP_SRC_BLE, rpEmitInput);
    rpBleService();
  }
}

// ---------------------------------------------------------------------------
// USB-MIDI device output: complete messages -> USB-MIDI 1.0 event packets.
// A message that doesn't fit in the USB buffer is dropped whole; sends never
// wait (no host listening must never stall a mode, as on the AVR build).
// ---------------------------------------------------------------------------
static void rpPacketize(const uint8_t *m, uint16_t len, RpPacketSink sink)
{
  if (len == 0) return;
  uint8_t pkt[4] = {0, 0, 0, 0};
  const uint8_t s = m[0];

  if (s == 0xF0) {                                       // sysex: 3 bytes per packet
    uint16_t i = 0;
    while (len - i > 3) {
      pkt[0] = 0x4; pkt[1] = m[i]; pkt[2] = m[i + 1]; pkt[3] = m[i + 2];
      if (!sink(pkt)) return;
      i += 3;
    }
    const uint16_t rest = len - i;                       // 1..3, ends with 0xF7
    pkt[0] = (uint8_t)(0x4 + rest);                      // CIN 5, 6 or 7
    pkt[1] = m[i];
    pkt[2] = rest > 1 ? m[i + 1] : 0;
    pkt[3] = rest > 2 ? m[i + 2] : 0;
    sink(pkt);
    return;
  }

  if (s < 0xF0)              pkt[0] = s >> 4;            // channel voice: CIN = message type
  else if (s >= 0xF8)        pkt[0] = 0xF;               // real-time: single byte
  else if (len == 2)         pkt[0] = 0x2;               // 2-byte system common
  else if (len == 3)         pkt[0] = 0x3;               // 3-byte system common
  else                       pkt[0] = 0x5;               // 1-byte system common
  pkt[1] = s;
  pkt[2] = len > 1 ? m[1] : 0;
  pkt[3] = len > 2 ? m[2] : 0;
  sink(pkt);
}

static bool rpDeviceSink(const uint8_t pkt[4]) { return rpUsbMidi.writePacket(pkt); }
static bool rpHostSink(const uint8_t pkt[4])   { return rpHostOut.push(pkt); }

// USB device (the computer): only while it is connected.
static void rpUsbSend(const uint8_t *m, uint16_t len)
{
  if (TinyUSBDevice.mounted()) rpPacketize(m, len, rpDeviceSink);
}

static RpParser rpOutParser;
static void rpEmitOutput(const uint8_t *msg, uint16_t len, RpMidiSource)
{
  rpUsbSend(msg, len);
#if RP_SEND_TO_USB_HOST
  if (rpHostMidiMounted) rpPacketize(msg, len, rpHostSink);
#endif
#if RP_SEND_TO_BLE
  rpBleSend(msg, len);
#endif
}

// ---------------------------------------------------------------------------
// RpMidiPort
// ---------------------------------------------------------------------------
static void rpMidiSetPins() { RP_MIDI_SERIAL.setTX(RP_PIN_MIDI_TX); RP_MIDI_SERIAL.setRX(RP_PIN_MIDI_RX); }
void RpMidiPort::begin(unsigned long baud)                 { rpMidiSetPins(); RP_MIDI_SERIAL.begin(baud); }
void RpMidiPort::begin(unsigned long baud, uint16_t cfg)   { rpMidiSetPins(); RP_MIDI_SERIAL.begin(baud, cfg); }
void RpMidiPort::end()                                     { RP_MIDI_SERIAL.end(); }
void RpMidiPort::flush()                                   { RP_MIDI_SERIAL.flush(); }
RpMidiSource RpMidiPort::lastSource() const                { return rpLastSource; }

int RpMidiPort::available()
{
  rpPoll();
  return rpQCount();
}

int RpMidiPort::peek()
{
  rpPoll();
  return rpQCount() ? rpQData[rpQTail] : -1;
}

int RpMidiPort::read()
{
  rpPoll();
  if (!rpQCount()) return -1;
  const uint8_t b = rpQData[rpQTail];
  rpLastSource = (RpMidiSource)rpQSrc[rpQTail];
  rpQTail = (rpQTail + 1) & (RP_QUEUE_SIZE - 1);
  return b;
}

// Messages generated by the modes: TRS MIDI OUT immediately, USB once complete.
size_t RpMidiPort::write(uint8_t b)
{
  RP_MIDI_SERIAL.write(b);
  rpParse(rpOutParser, b, RP_SRC_NONE, rpEmitOutput);
  return 1;
}

// Thru: received bytes go back out of the TRS MIDI OUT jack only, whatever
// their source, so the box can also pass USB MIDI on to a TRS synth. They are
// never sent back to USB, which would echo the computer's own messages.
void midiThru(uint8_t b)
{
  RP_MIDI_SERIAL.write(b);
}

// ---------------------------------------------------------------------------
// USB-MIDI device setup and the Teensy-style helpers some modes call
// ---------------------------------------------------------------------------
void rpUsbMidiInit()
{
  if (!TinyUSBDevice.isInitialized()) TinyUSBDevice.begin(0);
  TinyUSBDevice.setProductDescriptor("ProMicroGal");
  rpUsbMidi.setStringDescriptor("ProMicroGal MIDI");
  rpUsbMidi.begin();
  // Interfaces added after enumeration only appear after re-enumerating.
  if (TinyUSBDevice.mounted()) {
    TinyUSBDevice.detach();
    delay(10);
    TinyUSBDevice.attach();
  }
}

void usbMidiInit()   { rpUsbMidiInit(); rpBleInit(); }
void usbMidiUpdate() {}
void usbMidiHandleSysEx(const uint8_t *data, uint16_t length, bool complete) {}

// LSDJ MI.MAP mode forwards what it receives to USB with these (the Teensy
// build does the same). Skip messages that came from USB so the computer
// doesn't receive its own messages back.
static inline bool rpForwardToUsb() { return rpLastSource != RP_SRC_USB_DEVICE; }

// Like the Teensy versions in UsbMidi.ino, each helper only sends the message
// types it is meant for and ignores the rest.
void usbMidiSendTwoByteMessage(uint8_t b1, uint8_t b2)
{
  const uint8_t type = b1 & 0xF0;
  if (type != 0xC0 && type != 0xD0) return;             // program change, channel pressure
  if (!rpForwardToUsb()) return;
  const uint8_t m[2] = { b1, b2 };
  rpUsbSend(m, 2);
}

void usbMidiSendThreeByteMessage(uint8_t b1, uint8_t b2, uint8_t b3)
{
  const uint8_t type = b1 & 0xF0;
  if (type != 0x80 && type != 0x90 && type != 0xA0 && type != 0xB0 && type != 0xE0) return;
  if (!rpForwardToUsb()) return;
  const uint8_t m[3] = { b1, b2, b3 };
  rpUsbSend(m, 3);
}

void usbMidiSendRTMessage(uint8_t b)
{
  if (b < 0xF8) return;
  if (!rpForwardToUsb()) return;
  rpUsbSend(&b, 1);
}

#endif // USE_RP2350
