/***************************************************************************
 * RP2350 BLE-MIDI (phase 4, optional): the board advertises the standard
 * BLE-MIDI service, and BLE-MIDI joins the merged MIDI stream as source
 * RP_SRC_BLE. Messages the modes generate are also sent over BLE.
 *
 * Built only in the Bluetooth env (ENABLE_BLE). Packet format: BleMidiCodec.h.
 * Timing caveat (spec 6.10): BLE adds jitter on the order of the connection
 * interval, so don't use it as the clock source for LSDJ/Nanoloop sync.
 ***************************************************************************/
// A separate .cpp, not an .ino: BTstack's headers clash with TinyUSB's (both
// define hid_report_type_t), and all .ino files share one translation unit.
#if defined(ARDUINO_ARCH_RP2040)
#include <Arduino.h>
#include "BleMidiCodec.h"

#ifndef RP_BLE_NAME
#define RP_BLE_NAME "ProMicroGal"          // keep in step with Board_RP2350.h
#endif

void rpBleInit();
bool rpBlePopByte(uint8_t &b);
void rpBleSend(const uint8_t *msg, uint16_t len);
void rpBleService();

#if defined(ENABLE_BLE)
#include <BLE.h>
#include <btstack.h>
#include <BluetoothLock.h>

// Service and characteristic UUIDs from the BLE-MIDI 1.0 specification
// (as used by lathoub/Arduino-BLE-MIDI, BLEMIDI_Transport.h).
#define RP_BLE_MIDI_SERVICE_UUID "03b80e5a-ede8-4b33-a751-6ce34ec4c700"
#define RP_BLE_MIDI_CHAR_UUID    "7772e5db-3868-4112-a1a9-f2669d106bf3"

// BLECharacteristic::setValue() notifies later from a pointer to its own
// buffer, which the next setValue() may realloc: two quick sends could send
// freed memory. This subclass notifies from its own fixed buffer and sends
// only after the previous notification has gone out.
class RpBleMidiChar : public BLECharacteristic {
public:
  RpBleMidiChar(BLEUUID u, uint16_t perms, const char *desc) : BLECharacteristic(u, perms, desc) {}

  bool ready() const { return con_handle != 0 && _notificationEnabled && !_busy; }

  bool sendPacket(const uint8_t *p, uint8_t n)          // core0, application context
  {
    if (!ready() || n > sizeof(_pkt)) return false;
    memcpy(_pkt, p, n);
    _pktLen = n;
    _busy = true;
    _reg.callback = canSend;
    _reg.context = this;
    BluetoothLock lock;
    att_server_register_can_send_now_callback(&_reg, con_handle);
    return true;
  }

protected:
  void disconnected() override
  {
    BLECharacteristic::disconnected();
    _busy = false;                                       // a pending send will never complete
  }

private:
  static void canSend(void *ctx)                         // Bluetooth context
  {
    RpBleMidiChar *self = static_cast<RpBleMidiChar *>(ctx);
    att_server_notify(self->con_handle, self->_valueHandle, self->_pkt, self->_pktLen);
    self->_busy = false;
  }

  uint8_t _pkt[RP_BLE_MIDI_MAX_PACKET];
  uint8_t _pktLen = 0;
  volatile bool _busy = false;
  btstack_context_callback_registration_t _reg;
};

static BLEService      *rpBleService_ = nullptr;
static RpBleMidiChar   *rpBleChar = nullptr;
static RpBleMidiDecoder rpBleDecoder;                    // used only in the Bluetooth context
static RpBleMidiEncoder rpBleEncoder;                    // used only on core0

// Decoded bytes: Bluetooth context (producer) -> core0 (consumer).
#define RP_BLE_RING_SIZE 512                             // power of two
static uint8_t rpBleRing[RP_BLE_RING_SIZE];
static volatile uint16_t rpBleHead = 0, rpBleTail = 0;

static void rpBleRingPush(uint8_t b)
{
  const uint16_t h = rpBleHead, next = (h + 1) & (RP_BLE_RING_SIZE - 1);
  if (next == rpBleTail) return;                         // full: drop
  rpBleRing[h] = b;
  __sync_synchronize();
  rpBleHead = next;
}

bool rpBlePopByte(uint8_t &b)
{
  const uint16_t t = rpBleTail;
  if (t == rpBleHead) return false;
  __sync_synchronize();
  b = rpBleRing[t];
  __sync_synchronize();
  rpBleTail = (t + 1) & (RP_BLE_RING_SIZE - 1);
  return true;
}


void rpBleInit()
{
  BLE.begin(RP_BLE_NAME);
  rpBleService_ = new BLEService(BLEUUID(RP_BLE_MIDI_SERVICE_UUID));
  rpBleChar = new RpBleMidiChar(BLEUUID(RP_BLE_MIDI_CHAR_UUID),
                                BLERead | BLEWriteWithoutResponse | BLENotify, "MIDI");
  rpBleChar->onWrite([](BLECharacteristic *c) {        // Bluetooth context
    rpBleDecoder.decode((const uint8_t *)c->valueData(), (uint16_t)c->valueLen(),
                        [](uint8_t b) { rpBleRingPush(b); });
  });
  rpBleService_->addCharacteristic(rpBleChar);
  BLE.server()->addService(rpBleService_);
  BLE.startAdvertising();
}

void rpBleService()
{
  if (rpBleChar && rpBleEncoder.len && rpBleChar->ready()) {
    if (rpBleChar->sendPacket(rpBleEncoder.buf, rpBleEncoder.len)) rpBleEncoder.clear();
  }
}

void rpBleSend(const uint8_t *msg, uint16_t len)
{
  if (!rpBleChar) return;
  const uint32_t ms = millis();
  if (rpBleEncoder.add(msg, len, ms)) return;
  rpBleService();                                        // packet full: send it if we can...
  if (rpBleEncoder.len == 0) rpBleEncoder.add(msg, len, ms);   // ...then retry; otherwise drop
}

#else  // no Bluetooth in this build

void rpBleInit() {}
bool rpBlePopByte(uint8_t &b) { (void)b; return false; }
void rpBleSend(const uint8_t *msg, uint16_t len) { (void)msg; (void)len; }
void rpBleService() {}

#endif // ENABLE_BLE
#endif // ARDUINO_ARCH_RP2040
