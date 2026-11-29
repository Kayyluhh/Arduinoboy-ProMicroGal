#pragma once
struct FakeEeprom { void begin(int) {} void commit() {} };
extern FakeEeprom EEPROM;
