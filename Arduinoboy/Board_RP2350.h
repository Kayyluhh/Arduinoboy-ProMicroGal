/***************************************************************************
 * RP2350 board support (Waveshare RP2350B-Plus-W)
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
#include <hardware/gpio.h>

#define USE_RP2350 1
#define USE_USB 1          // MIDI UART at 31250 baud, no opto power pin

// ---- GPIO map (spec 4.10) -------------------------------------------------
#define RP_PIN_MIDI_TX      0   // UART0 TX -> SN74LVC1G07 (MIDI OUT)
#define RP_PIN_MIDI_RX      1   // UART0 RX <- H11L1M (MIDI IN)
#define RP_PIN_GB_CLOCK     2   // SN74LVC1T45 U4 A side
#define RP_PIN_GB_OUT       3   // SN74LVC1T45 U5 A side (data to Game Boy)
#define RP_PIN_GB_IN        4   // SN74LVC1T45 U6 A side (data from Game Boy)
#define RP_PIN_GB_CLK_DIR   5   // U4 DIR: HIGH = MCU drives clock, LOW = GB drives
#define RP_PIN_NEOPIXEL     8   // -> SN74AHCT1G125 -> WS2812B
#define RP_PIN_BUTTON       9   // mode button to GND
#define RP_PIN_HOST_EN     10   // TPS2553/AP22653 EN (active high)
#define RP_PIN_HOST_FAULT  11   // TPS2553/AP22653 FAULT (active low)
#define RP_PIN_STATUS_LED  23   // onboard LED2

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
#define EEPROM_COMMIT() EEPROM.commit()

// ---- Hooks (implemented in Board_RP2350.ino) ------------------------------
void boardInit();
void boardLedsService();
void boardPinMode(int pin, int mode);
void boardDigitalWrite(int pin, int value);

// Route the sketch's pinMode()/digitalWrite() calls through the hooks above.
// Defined after all library headers are included, so only sketch code is affected.
#define pinMode(p, m)       boardPinMode((p), (m))
#define digitalWrite(p, v)  boardDigitalWrite((p), (v))
