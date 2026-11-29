/***************************************************************************
 * BLE-MIDI 1.0 packet codec (no Arduino or Bluetooth dependencies, so it can
 * be unit-tested on a PC: test_host/test_ble_midi.cpp).
 *
 * A BLE-MIDI packet is one header byte (bit 7 set, bits 5-0 = timestamp high),
 * then MIDI messages, each preceded by a timestamp-low byte (bit 7 set).
 * Running status may omit the status byte; a real-time message (with its own
 * timestamp) may appear inside another message; sysex may continue over
 * several packets, a continuation packet carrying data straight after the
 * header, and the closing F7 is preceded by a timestamp.
 *
 * Decoder: strips header and timestamps, outputs plain MIDI bytes for the
 *          per-source MIDI parser. Timestamps are ignored (spec 6.10).
 * Encoder: packs complete messages into packets of at most
 *          RP_BLE_MIDI_MAX_PACKET bytes (the 20-byte payload of the default
 *          23-byte ATT MTU).
 ***************************************************************************/
#pragma once
#include <stdint.h>

#ifndef RP_BLE_MIDI_MAX_PACKET
#define RP_BLE_MIDI_MAX_PACKET 20
#endif

static inline uint8_t rpBleMsgLength(uint8_t status)
{
  if (status < 0xF0) {
    const uint8_t type = status & 0xF0;
    return (type == 0xC0 || type == 0xD0) ? 2 : 3;
  }
  switch (status) {
    case 0xF1: case 0xF3: return 2;
    case 0xF2:            return 3;
    default:              return 1;
  }
}

struct RpBleMidiDecoder {
  uint8_t running = 0;      // running status (channel messages only)
  uint8_t need = 0;         // data bytes still expected for the current message
  bool    inSysex = false;  // persists across packets

  template <typename Emit>
  void decode(const uint8_t *p, uint16_t len, Emit emit)
  {
    if (len < 2 || !(p[0] & 0x80)) return;               // no valid header
    uint16_t i = 1;
    while (i < len) {
      const uint8_t b = p[i];

      if (inSysex) {
        if (b < 0x80) { emit(b); i++; continue; }        // sysex data
        // b is a timestamp; it precedes the closing F7 or a real-time byte
        if (i + 1 < len) {
          const uint8_t n = p[i + 1];
          if (n == 0xF7) { emit(n); inSysex = false; i += 2; continue; }
          if (n >= 0xF8) { emit(n); i += 2; continue; }
        }
        i++;                                             // stray byte: skip
        continue;
      }

      if (need == 0) {                                   // between messages
        if (b >= 0x80) {                                 // timestamp
          i++;
          if (i >= len) break;
          const uint8_t n = p[i];
          if (n >= 0x80) {                               // status byte
            emit(n); i++;
            if (n == 0xF0) { inSysex = true; continue; }
            if (n >= 0xF8 || n == 0xF7) continue;        // real-time / stray: no state change
            running = (n < 0xF0) ? n : 0;
            need = rpBleMsgLength(n) - 1;
            continue;
          }
          // data straight after a timestamp: running status, handled below
        }
        // Data byte (with or without a timestamp before it): running status.
        if (!running) { i++; continue; }                 // nothing to attach it to
        need = rpBleMsgLength(running) - 1;
        continue;                                        // the data bytes are taken below
      }

      // Inside a message, expecting data bytes
      if (b < 0x80) { emit(b); need--; i++; continue; }
      // A timestamp inside a message: a real-time byte may follow
      if (i + 1 < len && p[i + 1] >= 0xF8) { emit(p[i + 1]); i += 2; continue; }
      need = 0;                                          // malformed: resynchronise at this byte
    }
  }
};

struct RpBleMidiEncoder {
  uint8_t buf[RP_BLE_MIDI_MAX_PACKET];
  uint8_t len = 0;

  void clear() { len = 0; }

  // Bytes needed to add message m (length n) to the current packet.
  uint16_t sizeFor(const uint8_t *m, uint16_t n) const
  {
    return (len == 0 ? 1 : 0) + 1 + n + (m[0] == 0xF0 ? 1 : 0);
  }

  // Append one complete message stamped with `ms`. Returns false (and adds
  // nothing) if it doesn't fit; the caller sends the packet and tries again.
  // A sysex that can't fit in an empty packet is never sent (not split).
  bool add(const uint8_t *m, uint16_t n, uint32_t ms)
  {
    if (n == 0) return true;
    if (len + sizeFor(m, n) > RP_BLE_MIDI_MAX_PACKET) return false;
    const uint8_t ts = (uint8_t)(0x80 | (ms & 0x7F));
    if (len == 0) buf[len++] = (uint8_t)(0x80 | ((ms >> 7) & 0x3F));
    if (m[0] == 0xF0) {                                  // ts F0 data... ts F7
      buf[len++] = ts;
      for (uint16_t k = 0; k + 1 < n; k++) buf[len++] = m[k];
      buf[len++] = ts;
      buf[len++] = 0xF7;
    } else {
      buf[len++] = ts;
      for (uint16_t k = 0; k < n; k++) buf[len++] = m[k];
    }
    return true;
  }
};
