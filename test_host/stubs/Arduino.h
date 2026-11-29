// Minimal host stand-ins for the Arduino/arduino-pico API used by the RP2350
// MIDI router, so its logic can be unit-tested on a PC. Not a full emulation.
#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <deque>
#include <vector>
typedef bool boolean;
typedef uint8_t byte;
enum PinMode { INPUT = 0, OUTPUT = 1, INPUT_PULLUP = 2 };
enum PinStatus { LOW = 0, HIGH = 1 };
inline void pinMode(int, PinMode) {}
inline void digitalWrite(int, PinStatus) {}
extern uint32_t g_millis;
inline uint32_t millis() { return g_millis; }
inline void delay(unsigned long) {}
inline void delayMicroseconds(unsigned int) {}

class Print {
public:
  virtual ~Print() {}
  virtual size_t write(uint8_t) = 0;
  virtual size_t write(const uint8_t *b, size_t n) { for (size_t i = 0; i < n; i++) write(b[i]); return n; }
};
class Stream : public Print {
public:
  virtual int available() = 0;
  virtual int read() = 0;
  virtual int peek() = 0;
};
class HardwareSerial : public Stream {
public:
  virtual void begin(unsigned long) = 0;
  virtual void begin(unsigned long, uint16_t) = 0;
  virtual void end() = 0;
  virtual void flush() = 0;
  virtual operator bool() = 0;
};

// UART0 stand-in: test pushes bytes into rx, router's output lands in tx.
class FakeUart {
public:
  std::deque<uint8_t> rx;
  std::vector<uint8_t> tx;
  bool setTX(int) { return true; }
  bool setRX(int) { return true; }
  void begin(unsigned long) {}
  void begin(unsigned long, uint16_t) {}
  void end() {}
  void flush() {}
  int available() { return (int)rx.size(); }
  int read() { if (rx.empty()) return -1; int b = rx.front(); rx.pop_front(); return b; }
  size_t write(uint8_t b) { tx.push_back(b); return 1; }
};
extern FakeUart Serial1;
