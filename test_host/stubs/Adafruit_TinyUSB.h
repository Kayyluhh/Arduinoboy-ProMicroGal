#pragma once
#include <array>
struct FakeUsbDevice {
  bool isMounted = true;
  bool mounted() { return isMounted; }
  bool isInitialized() { return true; }
  void begin(int) {}
  void setProductDescriptor(const char *) {}
  void detach() {}
  void attach() {}
};
extern FakeUsbDevice TinyUSBDevice;
// USB-MIDI stand-in: test pushes packets into rx; router's packets land in tx.
struct Adafruit_USBD_MIDI {
  static std::deque<std::array<uint8_t, 4>> rx;
  static std::vector<std::array<uint8_t, 4>> tx;
  static size_t txCapacity;                       // simulate a full USB buffer
  void setStringDescriptor(const char *) {}
  bool begin() { return true; }
  bool readPacket(uint8_t p[4]) { if (rx.empty()) return false; auto a = rx.front(); rx.pop_front(); memcpy(p, a.data(), 4); return true; }
  bool writePacket(const uint8_t p[4]) { if (tx.size() >= txCapacity) return false; std::array<uint8_t,4> a; memcpy(a.data(), p, 4); tx.push_back(a); return true; }
};
