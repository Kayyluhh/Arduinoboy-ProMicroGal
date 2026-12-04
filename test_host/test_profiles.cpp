// Host tests for the hardware profiles in Board_RP2350.h (RP_HW build flag):
// each profile's pin defaults, and the compile-time checks. run.sh builds this
// file once per profile and also checks that bad configurations fail to compile.
#include <cstdio>
#include "Arduino.h"
#include "EEPROM.h"
#include "Adafruit_TinyUSB.h"
#include "../Arduinoboy/Board_RP2350.h"

static int failures = 0, checks = 0;
static void check(bool ok, const char *what) { checks++; if (!ok) { failures++; printf("FAIL: %s\n", what); } }

int main()
{
  // Pins every profile shares (spec 4.10).
  check(RP_PIN_MIDI_TX == 0 && RP_PIN_MIDI_RX == 1, "MIDI on GP0/GP1");
  check(RP_PIN_GB_CLOCK == 2 && RP_PIN_GB_OUT == 3 && RP_PIN_GB_IN == 4 && RP_PIN_GB_CLK_DIR == 5, "GB link on GP2-GP5");
  check(RP_PIN_USB_HOST_DP == 6 && RP_PIN_USB_HOST_DM == 7, "USB host on GP6/GP7");
  check(RP_PIN_HOST_EN == 10 && RP_PIN_HOST_FAULT == 11, "host EN/FAULT on GP10/GP11");
#if RP_HW == RP_HW_ZERO
  printf("profile RP_HW_ZERO\n");
  check(RP_PIN_BUTTON == 12, "Zero: button on GP12");
  check(RP_PIN_NEOPIXEL == 13, "Zero: NeoPixel on GP13");
  check(RP_PIN_STATUS_LED == -1, "Zero: no status LED");
  // GP8/GP9 (UART1) and GP14/GP15 stay free for the WIDI Core (spec 4.12).
  const int used[] = { RP_PIN_MIDI_TX, RP_PIN_MIDI_RX, RP_PIN_GB_CLOCK, RP_PIN_GB_OUT, RP_PIN_GB_IN,
                       RP_PIN_GB_CLK_DIR, RP_PIN_USB_HOST_DP, RP_PIN_USB_HOST_DM, RP_PIN_NEOPIXEL,
                       RP_PIN_BUTTON, RP_PIN_HOST_EN, RP_PIN_HOST_FAULT, RP_PIN_STATUS_LED };
  bool widiFree = true;
  for (int p : used) if (p == 8 || p == 9 || p == 14 || p == 15) widiFree = false;
  check(widiFree, "Zero: GP8, GP9, GP14, GP15 kept free for the WIDI");
  bool onEdge = true;                       // castellated edge pads: GP0-15 and GP26-29
  for (int p : used) if (p >= 16 && !(p >= 26 && p <= 29)) onEdge = false;
  check(onEdge, "Zero: every pin is on an edge pad");
#else
  printf("profile RP_HW_PLUS_W\n");
  check(RP_PIN_NEOPIXEL == 8 && RP_PIN_BUTTON == 9 && RP_PIN_STATUS_LED == 23, "Plus-W: GP8/GP9/GP23 as built");
#endif
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
