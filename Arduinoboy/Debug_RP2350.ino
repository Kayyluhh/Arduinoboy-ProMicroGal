/***************************************************************************
 * RP2350 bring-up diagnostics (see "Diagnostics" in Board_RP2350.h).
 * Build: pio run -e rp2350b_plus_w_debug, then: pio device monitor -b 115200
 * Compiles only for the RP2350 build; prints only when RP_DEBUG=1.
 ***************************************************************************/
#ifdef USE_RP2350

volatile int8_t   rpDiagPioBlock = -1;
volatile int8_t   rpDiagDmaCh = -1;
volatile uint16_t rpDiagFaultCount = 0;
volatile uint16_t rpDiagCommitsSkipped = 0;

#if RP_DEBUG

static const char *rpSourceName(uint8_t s)
{
  switch (s) {
    case RP_SRC_TRS:        return "trs ";
    case RP_SRC_USB_DEVICE: return "usb ";
    case RP_SRC_USB_HOST:   return "host";
    case RP_SRC_BLE:        return "ble ";
    default:                return "?   ";
  }
}

// Received messages, logged on core0 in rpEmitInput, printed later.
// Clock (F8) and active sensing (FE) are counted, not listed.
struct RpLogEntry { uint8_t src; uint8_t len; uint8_t b[3]; uint16_t fullLen; };
#define RP_LOG_SIZE 32
static RpLogEntry rpLog[RP_LOG_SIZE];
static uint8_t rpLogHead = 0, rpLogTail = 0;
static uint16_t rpLogDropped = 0;
static uint16_t rpClockCount = 0;
static uint8_t  rpClockCountSrc = RP_SRC_NONE;
static int8_t   rpClockSrcChanged = -1;

void rpDebugLogInput(const uint8_t *msg, uint16_t len, RpMidiSource src)
{
  if (len == 1 && (msg[0] == 0xF8 || msg[0] == 0xFE)) {
    if (msg[0] == 0xF8) { rpClockCount++; rpClockCountSrc = src; }
    return;
  }
  const uint8_t next = (rpLogHead + 1) % RP_LOG_SIZE;
  if (next == rpLogTail) { rpLogDropped++; return; }
  RpLogEntry &e = rpLog[rpLogHead];
  e.src = src; e.fullLen = len; e.len = len > 3 ? 3 : (uint8_t)len;
  for (uint8_t i = 0; i < e.len; i++) e.b[i] = msg[i];
  rpLogHead = next;
}

void rpDebugClockSource(RpMidiSource src) { rpClockSrcChanged = (int8_t)src; }

void rpDebugService()
{
  if (!Serial) return;                                   // no terminal open
  static bool booted = false;
  static uint32_t lastSecond = 0;
  static bool lastMounted = false, lastFault = false;
  static uint16_t lastSkipped = 0;

  if (!booted && millis() > 1500) {
    booted = true;
    // Chip version: pico-sdk's rp2350_chip_version() returns 2 for an A2 chip
    // (comment in its platform.c). Erratum E9 matters on A2 only (spec 4.12).
    Serial.printf("[boot] ProMicroGal %s, chip version %u, f_cpu %lu MHz, USB host on PIO%d DMA %d, mode %d\r\n",
                  RP_HW_NAME, (unsigned)rp2350_chip_version(), (unsigned long)(F_CPU / 1000000),
                  rpDiagPioBlock, rpDiagDmaCh, memory[MEM_MODE]);
  }
  while (rpLogTail != rpLogHead) {
    const RpLogEntry &e = rpLog[rpLogTail];
    if (e.b[0] == 0xF0) Serial.printf("[in] %s sysex, %u bytes\r\n", rpSourceName(e.src), e.fullLen);
    else if (e.len == 3) Serial.printf("[in] %s %02X %02X %02X\r\n", rpSourceName(e.src), e.b[0], e.b[1], e.b[2]);
    else if (e.len == 2) Serial.printf("[in] %s %02X %02X\r\n", rpSourceName(e.src), e.b[0], e.b[1]);
    else Serial.printf("[in] %s %02X\r\n", rpSourceName(e.src), e.b[0]);
    rpLogTail = (rpLogTail + 1) % RP_LOG_SIZE;
  }
  if (rpLogDropped) { Serial.printf("[in] (%u messages not shown)\r\n", rpLogDropped); rpLogDropped = 0; }
  if (rpClockSrcChanged >= 0) {
    Serial.printf("[clock] source is now %s\r\n", rpSourceName((uint8_t)rpClockSrcChanged));
    rpClockSrcChanged = -1;
  }
  if (millis() - lastSecond >= 1000) {
    lastSecond = millis();
    if (rpClockCount) { Serial.printf("[clock] %u ticks/s from %s\r\n", rpClockCount, rpSourceName(rpClockCountSrc)); rpClockCount = 0; }
  }
  if (rpHostMidiMounted != lastMounted) {
    lastMounted = rpHostMidiMounted;
    Serial.println(lastMounted ? "[host] MIDI device connected" : "[host] MIDI device disconnected");
  }
  if (rpHostFault != lastFault) {
    lastFault = rpHostFault;
    if (lastFault) Serial.printf("[host] power FAULT (total %u): port switched off, retrying\r\n", rpDiagFaultCount);
    else Serial.println("[host] power OK");
  }
  if (rpDiagCommitsSkipped != lastSkipped) {
    lastSkipped = rpDiagCommitsSkipped;
    Serial.printf("[settings] save skipped: core1 busy (total %u)\r\n", lastSkipped);
  }
}

#else  // RP_DEBUG == 0

void rpDebugService() {}
void rpDebugLogInput(const uint8_t *msg, uint16_t len, RpMidiSource src) { (void)msg; (void)len; (void)src; }
void rpDebugClockSource(RpMidiSource src) { (void)src; }

#endif // RP_DEBUG
#endif // USE_RP2350
