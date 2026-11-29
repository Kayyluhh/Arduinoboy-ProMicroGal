// Host unit tests for the USB host-port power logic in UsbHost_RP2350.ino
// (EN/FAULT handling, including the latch-off retry rule). Run: test_host/run.sh
#include <cstdio>
#include <vector>
#include <array>
#include <deque>
#include "Arduino.h"
#include "EEPROM.h"
#include "Adafruit_TinyUSB.h"
#include "pio_usb.h"

uint32_t g_millis = 0;
FakeUart Serial1;
FakeEeprom EEPROM;
FakeUsbDevice TinyUSBDevice;
std::deque<std::array<uint8_t, 4>> Adafruit_USBD_MIDI::rx;
std::vector<std::array<uint8_t, 4>> Adafruit_USBD_MIDI::tx;
size_t Adafruit_USBD_MIDI::txCapacity = 1000;

// Model of a latch-off power switch (AP22653A): after EN goes high it trips
// 8 ms later while `tripsLeft` > 0 and stays latched until EN goes low; FAULT
// then clears 10 ms later (deglitch). `overload` forces a trip at any time.
static int g_en = 0, g_enToggles = 0, g_tripsLeft = 0, g_latched = 0, g_overload = 0;
static uint32_t g_enOnAt = 0, g_faultClearAt = 0;
inline int gpio_get(int pin) {
  if (pin != 11) return 0;
  const bool faultLow = g_latched || g_millis < g_faultClearAt;
  return faultLow ? 0 : 1;
}
inline void gpio_put(int pin, int v) {
  if (pin != 10) return;
  if (v != g_en) g_enToggles++;
  if (v && !g_en) g_enOnAt = g_millis;
  if (!v && g_latched) { g_latched = 0; g_faultClearAt = g_millis + 10; }
  g_en = v;
}
static void deviceTick() {
  if (g_en && !g_latched && g_tripsLeft > 0 && g_millis - g_enOnAt >= 8) { g_latched = 1; g_tripsLeft--; }
  if (g_en && !g_latched && g_overload) g_latched = 1;
}

// TinyUSB host stand-ins (only what UsbHost_RP2350.ino calls).
#define CFG_TUH_RPI_PIO_USB 1
typedef struct { uint8_t daddr, bInterfaceNumber, rx_cable_count, tx_cable_count; } tuh_midi_mount_cb_t;
bool g_smClaimed[3][4] = {};
int g_firstFreeDma = 2;
static int g_cfgPio = -9, g_cfgDma = -9;
struct Adafruit_USBH_Host {
  void configure_pio_usb(int, const void *c) { auto *cfg = (const pio_usb_configuration_t *)c; g_cfgPio = cfg->pio_tx_num; g_cfgDma = cfg->tx_ch; }
  void begin(int) {} void task() {}
};
inline bool tuh_midi_packet_write(uint8_t, const uint8_t *) { return true; }
inline uint32_t tuh_midi_write_flush(uint8_t) { return 0; }
inline uint32_t tuh_midi_packet_read_n(uint8_t, uint8_t *, uint32_t) { return 0; }

#include "../Arduinoboy/Board_RP2350.h"
volatile bool rpCore0Ready = true;
volatile int8_t rpDiagPioBlock = -1, rpDiagDmaCh = -1;
volatile uint16_t rpDiagFaultCount = 0, rpDiagCommitsSkipped = 0;
#include "../Arduinoboy/UsbHost_RP2350.ino"

static int failures = 0, checks = 0;
#define CHECK(cond, what) do { checks++; if (!(cond)) { failures++; printf("FAIL: %s (line %d)\n", what, __LINE__); } } while (0)

static void run(uint32_t ms) { for (uint32_t i = 0; i < ms; i++) { g_millis++; deviceTick(); rpPowerService(); } }
static void start(int trips) {
  g_en = 0; g_enToggles = 0; g_latched = 0; g_overload = 0; g_faultClearAt = 0; g_tripsLeft = trips;
  rpHostFault = false; rpPwrState = RP_PWR_OFF; rpPwrRetries = 0;
  g_millis += 1000; setup1();
}

int main()
{
  // 1. Normal start: EN goes high and stays high.
  start(0); run(2000);
  CHECK(g_en == 1 && !rpHostFault, "normal start: powered, no fault");

  // 2. Latch-off part trips once while charging C9: a quick EN pulse recovers it.
  start(1); run(500);
  CHECK(g_en == 1 && !rpHostFault, "one inrush trip recovered by a quick retry");
  CHECK(g_enToggles == 3, "EN pulsed once (on, off, on)");

  // 3. Trips three times at enable: still recovers within the quick retries.
  start(3); run(500);
  CHECK(g_en == 1 && !rpHostFault, "three inrush trips recovered");

  // 4. Persistent short: quick retries run out, port off, fault flagged, then
  //    retried once a second; recovers when the short goes away.
  start(1000); run(400);
  CHECK(g_en == 0 && rpHostFault, "persistent fault: port off, fault flagged");
  int toggles = g_enToggles; run(1100);
  CHECK(g_enToggles > toggles, "retried after the cooldown");
  g_tripsLeft = 0; run(2500);
  CHECK(g_en == 1, "powered again once the short is gone");
  CHECK(!rpHostFault, "fault flag cleared after running cleanly");

  // 5. Overload long after start (controller drawing too much): no quick
  //    retries, straight to cooldown.
  start(0); run(1000); g_overload = 1; run(15);
  CHECK(g_en == 0 && rpHostFault, "late fault: switched off");
  CHECK(rpDiagFaultCount > 0, "faults are counted for the debug log");
  CHECK(g_enToggles == 2, "late fault: no quick retries");

  // 6. PIO-USB avoids the blocks the radio driver (PIO2) and NeoPixel (PIO0)
  //    already hold, and uses a DMA channel nobody has claimed.
  for (auto &p : g_smClaimed) for (auto &sm : p) sm = false;
  g_smClaimed[2][0] = true;                       // radio: PIO2, state machine 0
  g_smClaimed[0][0] = true;                       // NeoPixel: PIO0, state machine 0
  g_firstFreeDma = 2;                             // radio holds DMA 0 and 1
  start(0);
  CHECK(g_cfgPio == 1, "PIO-USB placed on the only free block (PIO1)");
  CHECK(g_cfgDma == 2, "PIO-USB uses a free DMA channel, not channel 0");
  CHECK(rpDiagPioBlock == 1 && rpDiagDmaCh == 2, "chosen block and channel recorded for the debug log");

  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
