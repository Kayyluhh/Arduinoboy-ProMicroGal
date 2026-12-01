/***************************************************************************
 * RP2350 board support (Waveshare RP2350B-Plus-W, Waveshare RP2350-Zero)
 *
 * Included from the board-selection block in Arduinoboy.ino when building
 * with the arduino-pico core. Pin assignments and the reasons behind them
 * are in docs/RP2350_SPEC.md (section 4.10 GPIO map).
 *
 * What this file changes compared with the AVR builds:
 *  - GB_SET writes clock and data in one masked SIO write and then holds the
 *    level for GB_MIN_PULSE_US, so the clock never pulses faster than the
 *    Game Boy can see at 144 MHz (spec section 6.4).
 *  - The clock line goes through an SN74LVC1T45 whose direction pin must
 *    follow the pin direction. pinMode() on the clock pin is routed through
 *    boardPinMode(), which switches the direction pin in the safe order.
 *  - The six mode LEDs are replaced by one NeoPixel. pinLeds[] holds virtual
 *    pin numbers; digitalWrite() on those sets bits that boardLedsService()
 *    renders to the NeoPixel (spec section 6.9).
 *  - Settings live in emulated EEPROM, which only persists after
 *    EEPROM.commit(); see EEPROM_COMMIT().
 ***************************************************************************/
#pragma once

#include <Arduino.h>
#include <EEPROM.h>
#include <Adafruit_NeoPixel.h>
#include <Adafruit_TinyUSB.h>
#include <hardware/gpio.h>

#define USE_RP2350 1
#define USE_USB 1          // MIDI UART at 31250 baud, no opto power pin

// ---- Hardware profile (spec 4.12) -------------------------------------------
// One build flag picks the board's pin defaults, so every supported board can
// live on one branch: -DRP_HW=RP_HW_ZERO in that board's [env].
//   RP_HW_PLUS_W  Waveshare RP2350B-Plus-W (prototype #1). Default.
//   RP_HW_ZERO    Waveshare RP2350-Zero. No radio and no plain status LED.
#define RP_HW_PLUS_W  1
#define RP_HW_ZERO    2
#ifndef RP_HW
#define RP_HW RP_HW_PLUS_W
#endif

#if RP_HW == RP_HW_PLUS_W
  #define RP_HW_NAME "RP2350B-Plus-W"
  #if defined(ARDUINO_WAVESHARE_RP2350_ZERO)
    #error "RP_HW is RP_HW_PLUS_W but the board is waveshare_rp2350_zero: add -DRP_HW=RP_HW_ZERO to the env"
  #endif
#elif RP_HW == RP_HW_ZERO
  #define RP_HW_NAME "RP2350-Zero"
  #if defined(ARDUINO_WAVESHARE_RP2350B_PLUS_W)
    #error "RP_HW is RP_HW_ZERO but the board is waveshare_rp2350b_plus_w"
  #endif
  #if defined(ENABLE_BLE)
    #error "The RP2350-Zero has no radio. Bluetooth on this build will come from a CME WIDI Core on a UART (spec 4.12)."
  #endif
#else
  #error "Unknown RP_HW: use RP_HW_PLUS_W or RP_HW_ZERO"
#endif

// ---- GPIO map (spec 4.10, 4.12) ---------------------------------------------
// Defaults come from the hardware profile above. Every pin can still be
// overridden from platformio.ini (build_flags = -DRP_PIN_NEOPIXEL=16 ...).
// Constraints:
//  - USB host: D- is always D+ + 1 (Pico-PIO-USB's default pin order).
//  - MIDI TX/RX must be a valid TX/RX pair for RP_MIDI_SERIAL (Serial1 = UART0,
//    Serial2 = UART1; see the RP2350 datasheet GPIO function table).
//  - Keep the Game Boy and MIDI lines off ADC-capable pins (spec section 5, rule 3).
//  - -1 means "not fitted" (only RP_PIN_STATUS_LED supports that).
//  - The compile-time check below stops two functions sharing one GPIO.
// Pins that differ between the profiles:
#if RP_HW == RP_HW_ZERO
  #ifndef RP_PIN_NEOPIXEL
  #define RP_PIN_NEOPIXEL  13   // -> SN74AHCT1G125 -> WS2812B (not the onboard LED on GP16)
  #endif
  #ifndef RP_PIN_BUTTON
  #define RP_PIN_BUTTON    12   // mode button to GND
  #endif
  #ifndef RP_PIN_STATUS_LED
  #define RP_PIN_STATUS_LED -1  // the Zero has no plain LED
  #endif
  // GP8/GP9 (UART1), GP14 and GP15 are kept free for the WIDI Core (phase W).
#else
  #ifndef RP_PIN_NEOPIXEL
  #define RP_PIN_NEOPIXEL   8   // -> SN74AHCT1G125 -> WS2812B
  #endif
  #ifndef RP_PIN_BUTTON
  #define RP_PIN_BUTTON     9   // mode button to GND
  #endif
  #ifndef RP_PIN_STATUS_LED
  #define RP_PIN_STATUS_LED 23  // onboard LED2 on the RP2350B-Plus-W
  #endif
#endif
// Pins shared by both profiles:
#ifndef RP_PIN_MIDI_TX
#define RP_PIN_MIDI_TX      0   // UART TX -> SN74LVC1G07 (MIDI OUT)
#endif
#ifndef RP_PIN_MIDI_RX
#define RP_PIN_MIDI_RX      1   // UART RX <- H11L1M (MIDI IN)
#endif
#ifndef RP_MIDI_SERIAL
#define RP_MIDI_SERIAL      Serial1
#endif
#ifndef RP_PIN_GB_CLOCK
#define RP_PIN_GB_CLOCK     2   // SN74LVC1T45 U4 A side
#endif
#ifndef RP_PIN_GB_OUT
#define RP_PIN_GB_OUT       3   // SN74LVC1T45 U5 A side (data to Game Boy)
#endif
#ifndef RP_PIN_GB_IN
#define RP_PIN_GB_IN        4   // SN74LVC1T45 U6 A side (data from Game Boy)
#endif
#ifndef RP_PIN_GB_CLK_DIR
#define RP_PIN_GB_CLK_DIR   5   // U4 DIR: HIGH = MCU drives clock, LOW = GB drives
#endif
#ifndef RP_PIN_USB_HOST_DP
#define RP_PIN_USB_HOST_DP  6   // USB host D+ (PIO-USB)
#endif
#define RP_PIN_USB_HOST_DM  (RP_PIN_USB_HOST_DP + 1)   // fixed by the pin order, not configurable
#ifndef RP_PIN_HOST_EN
#define RP_PIN_HOST_EN     10   // TPS2553/AP22653 EN (active high)
#endif
#ifndef RP_PIN_HOST_FAULT
#define RP_PIN_HOST_FAULT  11   // TPS2553/AP22653 FAULT (active low)
#endif

// No two functions may share a GPIO.
namespace rp_pin_check {
  constexpr int pins[] = {
    RP_PIN_MIDI_TX, RP_PIN_MIDI_RX, RP_PIN_GB_CLOCK, RP_PIN_GB_OUT, RP_PIN_GB_IN,
    RP_PIN_GB_CLK_DIR, RP_PIN_USB_HOST_DP, RP_PIN_USB_HOST_DM, RP_PIN_NEOPIXEL,
    RP_PIN_BUTTON, RP_PIN_HOST_EN, RP_PIN_HOST_FAULT, RP_PIN_STATUS_LED };
  constexpr int count = sizeof(pins) / sizeof(pins[0]);
  constexpr bool allDistinct(int i = 0, int j = 1) {
    return i >= count - 1 ? true
         : j >= count     ? allDistinct(i + 1, i + 2)
         : ((pins[i] < 0 || pins[i] != pins[j]) && allDistinct(i, j + 1));   // -1 = not fitted
  }
  static_assert(allDistinct(), "Board_RP2350.h: two functions are assigned the same GPIO (USB host D- is D+ + 1)");
}

// Virtual pin numbers for the six original LEDs (never real GPIOs).
#define RP_VLED_BASE      200
#define RP_VLED_COUNT       6

// Minimum time each GB_SET level is held, in microseconds (spec 6.4).
#ifndef GB_MIN_PULSE_US
#define GB_MIN_PULSE_US     1
#endif

// ---- Game Boy serial write ------------------------------------------------
static inline void gbSet(uint32_t clockLevel, uint32_t outLevel)
{
  const uint32_t mask = (1u << RP_PIN_GB_CLOCK) | (1u << RP_PIN_GB_OUT);
  const uint32_t value = ((clockLevel & 1u) << RP_PIN_GB_CLOCK) | ((outLevel & 1u) << RP_PIN_GB_OUT);
  gpio_put_masked(mask, value);
  delayMicroseconds(GB_MIN_PULSE_US);
}
// bit_in is the Game Boy -> MCU line; it is an input here, so it is not written.
#define GB_SET(bit_cl, bit_out, bit_in) gbSet((bit_cl), (bit_out))

// ---- Leonardo-only type ---------------------------------------------------
// The .ino-to-.cpp step declares every function it finds, including the
// Leonardo-only sendUsbMidiPacket(midiEventPacket_t) in UsbMidi.ino, even though
// its body is #ifdef'd out. This matches MIDIUSB's layout so that declaration
// compiles. Remove it if this build ever includes <MIDIUSB.h>.
typedef struct { uint8_t header; uint8_t byte1; uint8_t byte2; uint8_t byte3; } midiEventPacket_t;

// ---- Settings persistence -------------------------------------------------
// EEPROM.commit() disables interrupts and then waits for the other core to
// pause. If core1 is in the middle of a PIO-USB transfer it may never answer,
// and the whole box hangs (seen in practice in wozlol's RP2040 Host Edition).
// So once the USB host runs, the commit is done by core1 between host tasks;
// core0 waits up to RP_COMMIT_WAIT_MS and skips the save rather than hang.
#ifndef RP_COMMIT_WAIT_MS
#define RP_COMMIT_WAIT_MS 500
#endif
bool rpEepromCommit();                               // implemented in UsbHost_RP2350.ino
#define EEPROM_COMMIT() rpEepromCommit()

// ---- Merged MIDI port (implemented in MidiRouter_RP2350.ino) --------------
// Every mode reads MIDI through `serial`. On RP2350 `serial` points at this
// port, which merges TRS MIDI IN (UART0) and USB-MIDI from the computer
// (and, in phase 3, the USB host port) into one stream of complete messages
// (spec 6.5):
//  - each source has its own parser, so messages from different sources never
//    interleave and running status is expanded per source;
//  - MIDI clock/start/continue/stop are taken from one source at a time: the
//    first that sends them, until it has sent none for RP_CLOCK_RELEASE_MS.
// write() is for messages the modes generate: they go to TRS MIDI OUT and to
// USB-MIDI. Thru echoes use midiThru(), which goes to TRS MIDI OUT only.
enum RpMidiSource : uint8_t { RP_SRC_NONE = 0, RP_SRC_TRS = 1, RP_SRC_USB_DEVICE = 2, RP_SRC_USB_HOST = 3, RP_SRC_BLE = 4 };

#ifndef RP_CLOCK_RELEASE_MS
#define RP_CLOCK_RELEASE_MS 500
#endif

// Parser state for one MIDI byte stream (used by MidiRouter_RP2350.ino).
#define RP_SYSEX_MAX 256

struct RpParser {
  uint8_t  running = 0;     // running status (channel messages only)
  uint8_t  msg[3];
  uint8_t  len = 0;
  uint8_t  need = 0;
  bool     inSysex = false;
  bool     sysexOverflow = false;
  uint16_t sysexLen = 0;
  uint8_t  sysex[RP_SYSEX_MAX];
};

typedef void (*RpEmit)(const uint8_t *msg, uint16_t len, RpMidiSource src);

// Turns one complete MIDI message into USB-MIDI 1.0 event packets and hands
// each to a sink (USB device endpoint, or the queue to the USB host core).
// A sink returns false when it is full; the rest of the message is dropped.
typedef bool (*RpPacketSink)(const uint8_t pkt[4]);

// ---- USB host port (phase 3, implemented in UsbHost_RP2350.ino) ------------
// The host stack runs on core1 (setup1/loop1); core0 runs the modes. MIDI moves
// between the cores as 4-byte USB-MIDI packets through single-producer,
// single-consumer rings.
#define RP_PKT_RING_SIZE 256                        // power of two

struct RpPacketRing {
  volatile uint16_t head = 0;                       // written only by the producer
  volatile uint16_t tail = 0;                       // written only by the consumer
  uint8_t pkt[RP_PKT_RING_SIZE][4];

  bool push(const uint8_t p[4]) {
    const uint16_t h = head;
    const uint16_t next = (h + 1) & (RP_PKT_RING_SIZE - 1);
    if (next == tail) return false;                 // full
    pkt[h][0] = p[0]; pkt[h][1] = p[1]; pkt[h][2] = p[2]; pkt[h][3] = p[3];
    __sync_synchronize();                           // data visible before the index moves
    head = next;
    return true;
  }
  bool pop(uint8_t p[4]) {
    const uint16_t t = tail;
    if (t == head) return false;                    // empty
    __sync_synchronize();
    p[0] = pkt[t][0]; p[1] = pkt[t][1]; p[2] = pkt[t][2]; p[3] = pkt[t][3];
    __sync_synchronize();
    tail = (t + 1) & (RP_PKT_RING_SIZE - 1);
    return true;
  }
};
extern RpPacketRing rpHostIn;                        // core1 -> core0: from the controller
extern RpPacketRing rpHostOut;                       // core0 -> core1: to the controller
extern volatile bool rpHostMidiMounted;              // a MIDI device is attached
extern volatile bool rpHostFault;                    // power switch reports a fault
extern volatile bool rpCore0Ready;                   // boardInit() has set up the pins

// Send the modes' generated MIDI to the USB host port as well (spec F3).
#ifndef RP_SEND_TO_USB_HOST
#define RP_SEND_TO_USB_HOST 1
#endif
// PIO block for PIO-USB, which needs a whole block of its own. Default -1:
// pick a block at start-up that nothing has claimed. On this board the radio
// driver starts before setup() (variant init calls init_cyw43_wifi()) and
// takes a whole block, shifting its pin window to GPIO16-47 to reach GPIO36-39.
// The SDK searches from PIO2 down, so it lands on PIO2. NeoPixel claims a PIO0
// state machine in its constructor. Set 0-2 to force a block.
#ifndef RP_PIO_USB_BLOCK
#define RP_PIO_USB_BLOCK -1
#endif

// ---- BLE-MIDI (phase 4, implemented in BleMidi_RP2350.ino) -----------------
// Built only in the Bluetooth env (-DPIO_FRAMEWORK_ARDUINO_ENABLE_BLUETOOTH,
// which defines ENABLE_BLE); elsewhere these are empty stubs.
#ifndef RP_BLE_NAME
#define RP_BLE_NAME "ProMicroGal"
#endif
// Send the modes' generated MIDI over BLE as well (spec 6.10).
#ifndef RP_SEND_TO_BLE
#define RP_SEND_TO_BLE 1
#endif
void rpBleInit();                                    // start advertising the BLE-MIDI service
bool rpBlePopByte(uint8_t &b);                       // next decoded MIDI byte from BLE, if any
void rpBleSend(const uint8_t *msg, uint16_t len);   // queue one complete message for BLE
void rpBleService();                                 // send the queued BLE-MIDI packet when possible

class RpMidiPort : public HardwareSerial {
public:
  void begin(unsigned long baud) override;
  void begin(unsigned long baud, uint16_t config) override;
  void end() override;
  int available() override;
  int peek() override;
  int read() override;
  void flush() override;
  size_t write(uint8_t b) override;
  using Print::write;
  operator bool() override { return true; }

  RpMidiSource lastSource() const;   // source of the byte last returned by read()
};
extern RpMidiPort rpMidi;

void midiThru(uint8_t b);            // echo a received byte to TRS MIDI OUT only
void rpUsbMidiInit();                // USB-MIDI device setup (called from usbMidiInit)

// ---- Diagnostics (Debug_RP2350.ino) ---------------------------------------
// RP_DEBUG=1 (env rp2350b_plus_w_debug) prints bring-up diagnostics on the
// USB serial port: boot configuration, each received MIDI message with its
// source, clock-source changes, USB host and power events, skipped saves.
// Printing happens only from core0's idle path (setMode), never during the
// Game Boy bit-banging. With RP_DEBUG=0 all of it compiles out.
#ifndef RP_DEBUG
#define RP_DEBUG 0
#endif
extern volatile int8_t   rpDiagPioBlock;             // PIO block PIO-USB got (-1: none)
extern volatile int8_t   rpDiagDmaCh;                // DMA channel PIO-USB got (-1: none)
extern volatile uint16_t rpDiagFaultCount;           // host-port power faults so far
extern volatile uint16_t rpDiagCommitsSkipped;       // settings saves skipped (core1 busy)
void rpDebugService();                               // core0 idle: print what changed
void rpDebugLogInput(const uint8_t *msg, uint16_t len, RpMidiSource src);
void rpDebugClockSource(RpMidiSource src);

// ---- Hooks (implemented in Board_RP2350.ino) ------------------------------
void boardInit();
void boardLedsService();
void boardPinMode(int pin, int mode);
void boardDigitalWrite(int pin, int value);

// Route the sketch's pinMode()/digitalWrite() calls through the hooks above.
// Defined after all library headers are included, so only sketch code is affected.
#define pinMode(p, m)       boardPinMode((p), (m))
#define digitalWrite(p, v)  boardDigitalWrite((p), (v))
