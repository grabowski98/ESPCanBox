// One signal of a CAN frame, described the way a DBC file describes it ("SG_ NAME : start|length@order"), and the
// reader of its raw value. Used by the car profiles that come from public signal databases (lib/car_dbc/), so a
// signal copied from a .dbc line can be checked against that line by eye. No allocation, no hardware.
//
// Bit numbering of a DBC file: bit b of the frame = bit (b % 8) of data byte b / 8, bit 0 = least significant.
//   Intel (DBC "@1", little endian):    'start' is the least significant bit; the following bits go up.
//   Motorola (DBC "@0", big endian):    'start' is the most significant bit; the following bits go down inside a
//                                       byte (7 6 5 ... 0) and continue at bit 7 of the next byte.
// The same numbering as tools that read DBC files (e.g. cantools, SavvyCAN); test: test_host/dbc_profiles.cpp.
#pragma once
#include <stdint.h>

#include "can_frame.h"

struct DbcSignal {
    uint16_t id = 0;        // 11-bit frame identifier; 0 = no such signal (the profile does not give it)
    uint8_t start = 0;      // DBC start bit, 0..63
    uint8_t len = 0;        // 1..32 bits
    bool motorola = false;  // true = DBC "@0" (big endian), false = DBC "@1" (little endian)
};

namespace dbc {

// true = 's' is given, 'f' is its frame and 'f' is long enough to hold every bit of it. A frame that is
// too short (a different variant of the frame) never gives a value.
bool present(const CanFrame& f, const DbcSignal& s);

// Raw unsigned value of the signal (before factor and offset). Call only when present() is true;
// otherwise returns 0.
uint32_t raw(const CanFrame& f, const DbcSignal& s);

// Raw value equal to 'value' (bit flags, gear positions). false when the signal is not in this frame.
// 'out' is written only when the signal is in this frame.
bool equals(const CanFrame& f, const DbcSignal& s, uint32_t value, bool& out);

}  // namespace dbc
