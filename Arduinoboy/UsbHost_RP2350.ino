/***************************************************************************
 * RP2350 USB host port (phase 3): a USB MIDI controller plugged into J3.
 *
 * Runs on core1 (setup1/loop1) so the PIO-USB bit-banging never disturbs the
 * Game Boy timing on core0. MIDI from the controller goes to core0 through
 * rpHostIn and joins the merged stream as source RP_SRC_USB_HOST; MIDI for
 * the controller arrives from core0 through rpHostOut.
 *
 * Also owns the host-port power switch (TPS2553 or AP22653): EN on GPIO 10,
 * FAULT on GPIO 11 (spec 4.7 and 6.7).
 * Compiles only for the RP2350 build.
 ***************************************************************************/
#ifdef USE_RP2350

RpPacketRing rpHostIn;
RpPacketRing rpHostOut;
volatile bool rpHostMidiMounted = false;
volatile bool rpHostFault = false;

// ---- Settings commit (see EEPROM_COMMIT in Board_RP2350.h) -------------------
static volatile bool rpHostLoopRunning = false;      // core1 is in loop1()
static volatile bool rpCommitRequested = false;      // core0 -> core1

bool rpEepromCommit()
{
  if (!rpHostLoopRunning) { EEPROM.commit(); return true; }   // core1 not hosting yet
  rpCommitRequested = true;
  const uint32_t start = millis();
  while (rpCommitRequested) {
    if (millis() - start > RP_COMMIT_WAIT_MS) {
      rpDiagCommitsSkipped = rpDiagCommitsSkipped + 1;   // core1 stuck: skip rather than hang.
      return false;                                  // The request stays set, so core1
    }                                                // saves when it recovers.
  }
  return true;
}

static void rpServiceCommit()                         // core1, between host tasks
{
  if (!rpCommitRequested) return;
  EEPROM.commit();                                   // pauses core0 briefly, which is safe there
  rpCommitRequested = false;
}

#if defined(CFG_TUH_RPI_PIO_USB) && CFG_TUH_RPI_PIO_USB
#include "pio_usb.h"
#include <hardware/pio.h>
#include <hardware/dma.h>

Adafruit_USBH_Host USBHost;
static volatile uint8_t rpHostMidiIdx = 0;

// ---- Host-port power -------------------------------------------------------
// FAULT is deglitched in both directions: it asserts and clears only after a
// delay (AP22653: 2-20 ms, 6 typ; TPS2553: 3-11 ms, 7.5 typ). So after EN goes
// high, FAULT is ignored for RP_FAULT_BLANK_MS, longer than either worst case.
// If FAULT then shows within RP_EN_RETRY_WINDOW_MS, that is most likely the
// switch charging C9 at its current limit. A latch-off part (AP22653A,
// TPS2553-1) stays off until EN is toggled, so pulse EN low briefly and try
// again, up to 3 times. After that, or for a fault later on, switch off and
// retry once a second (spec 6.7).
#define RP_FAULT_BLANK_MS      25
#define RP_EN_RETRY_WINDOW_MS  75
#define RP_EN_QUICK_RETRIES     3
#define RP_EN_COOLDOWN_MS    1000
#define RP_FAULT_CLEAR_MS     200

enum RpPowerState : uint8_t { RP_PWR_OFF, RP_PWR_ON, RP_PWR_COOLDOWN };
static RpPowerState rpPwrState = RP_PWR_OFF;
static uint32_t rpPwrSince = 0;
static uint8_t  rpPwrRetries = 0;

static inline bool rpFaultActive() { return gpio_get(RP_PIN_HOST_FAULT) == 0; }   // FAULT is active-low
static inline void rpSetEnable(bool on) { gpio_put(RP_PIN_HOST_EN, on ? 1 : 0); }

static void rpPowerOn()
{
  rpSetEnable(true);
  rpPwrState = RP_PWR_ON;
  rpPwrSince = millis();
}

static void rpPowerService()
{
  const uint32_t now = millis();
  switch (rpPwrState) {
    case RP_PWR_OFF:
      break;
    case RP_PWR_ON:
      if ((now - rpPwrSince) < RP_FAULT_BLANK_MS) break;   // FAULT may still be settling
      if (rpFaultActive()) {
        if ((now - rpPwrSince) < RP_EN_RETRY_WINDOW_MS && rpPwrRetries < RP_EN_QUICK_RETRIES) {
          rpSetEnable(false);
          delayMicroseconds(1000);     // short, so C9 keeps most of its charge (600 ohm discharge, ~90 ms)
          rpPwrRetries++;
          rpPowerOn();
        } else {
          rpSetEnable(false);
          rpHostFault = true;
          rpDiagFaultCount = rpDiagFaultCount + 1;
          rpPwrState = RP_PWR_COOLDOWN;
          rpPwrSince = now;
        }
      } else if (rpHostFault && (now - rpPwrSince) > RP_FAULT_CLEAR_MS) {
        rpHostFault = false;           // powered without a fault for a while: recovered
        rpPwrRetries = 0;
      } else if ((now - rpPwrSince) > RP_EN_RETRY_WINDOW_MS) {
        rpPwrRetries = 0;
      }
      break;
    case RP_PWR_COOLDOWN:
      if ((now - rpPwrSince) >= RP_EN_COOLDOWN_MS) {
        rpPwrRetries = 0;
        rpPowerOn();
      }
      break;
  }
}

// ---- MIDI to the controller --------------------------------------------------
static void rpHostSendQueued()
{
  uint8_t pkt[4];
  if (!rpHostMidiMounted) {
    while (rpHostOut.pop(pkt)) {}      // nobody to send to: discard
    return;
  }
  bool any = false;
  while (rpHostOut.pop(pkt)) {
    if (!tuh_midi_packet_write(rpHostMidiIdx, pkt)) break;   // buffer full: drop the rest
    any = true;
  }
  if (any) tuh_midi_write_flush(rpHostMidiIdx);
}

// ---- TinyUSB MIDI host callbacks (run on core1, inside USBHost.task()) ------
void tuh_midi_mount_cb(uint8_t idx, const tuh_midi_mount_cb_t *mount_cb_data)
{
  (void)mount_cb_data;
  rpHostMidiIdx = idx;
  rpHostMidiMounted = true;
}

void tuh_midi_umount_cb(uint8_t idx)
{
  if (idx == rpHostMidiIdx) rpHostMidiMounted = false;
}

void tuh_midi_rx_cb(uint8_t idx, uint32_t xferred_bytes)
{
  (void)xferred_bytes;
  uint8_t buf[64];
  uint32_t n;
  while ((n = tuh_midi_packet_read_n(idx, buf, sizeof(buf))) > 0) {
    for (uint32_t i = 0; i + 4 <= n; i += 4) {
      if (!rpHostIn.push(&buf[i])) return;        // core0 not keeping up: drop
    }
  }
}

// ---- PIO block and DMA channel for PIO-USB ----------------------------------
// PIO-USB loads 32 instructions (a whole block) and claims its DMA channel with
// dma_claim_mask(), which panics if the channel is already taken. The radio
// driver claims a PIO block and two DMA channels at boot, so neither can be
// hard-coded (see RP_PIO_USB_BLOCK in Board_RP2350.h).
static int rpPickPioBlock()
{
  if (RP_PIO_USB_BLOCK >= 0) return RP_PIO_USB_BLOCK;
  for (uint n = 0; n < NUM_PIOS; n++) {
    PIO pio = pio_get_instance(n);
    bool anyClaimed = false;
    for (uint sm = 0; sm < NUM_PIO_STATE_MACHINES; sm++) anyClaimed |= pio_sm_is_claimed(pio, sm);
    if (!anyClaimed) return (int)n;
  }
  return -1;
}

static int rpPickDmaChannel()
{
  const int ch = dma_claim_unused_channel(false);    // find a free one...
  if (ch >= 0) dma_channel_unclaim(ch);               // ...and let PIO-USB claim it itself
  return ch;
}

// ---- core1 -----------------------------------------------------------------
void setup1()
{
  while (!rpCore0Ready) delay(1);                // wait for boardInit() on core0 (EN held low)

  const int block = rpPickPioBlock();
  const int dmaCh = rpPickDmaChannel();
  if (block < 0 || dmaCh < 0) return;            // no free PIO block or DMA channel: no host port
#if PICO_PIO_USE_GPIO_BASE
  pio_set_gpio_base(pio_get_instance(block), 0); // host pins are below GPIO32
#endif

  pio_usb_configuration_t cfg = PIO_USB_DEFAULT_CONFIG;
  cfg.pin_dp     = RP_PIN_USB_HOST_DP;           // D- = D+ + 1 (PIO_USB_PINOUT_DPDM)
  cfg.pio_tx_num = (uint8_t)block;
  cfg.pio_rx_num = (uint8_t)block;
  cfg.tx_ch      = (uint8_t)dmaCh;
  rpDiagPioBlock = (int8_t)block;
  rpDiagDmaCh    = (int8_t)dmaCh;
  USBHost.configure_pio_usb(1, &cfg);
  USBHost.begin(1);

  rpPowerOn();                                   // power the port only once the host stack runs
  rpHostLoopRunning = true;
}

void loop1()
{
  USBHost.task();
  rpServiceCommit();
  rpHostSendQueued();
  rpPowerService();
}

#else  // no PIO-USB host in this build
bool rpEepromCommit() { EEPROM.commit(); return true; }
#endif // CFG_TUH_RPI_PIO_USB
#endif // USE_RP2350
