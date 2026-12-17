#include "dbc_signal.h"

namespace dbc {

namespace {

// Next bit of a Motorola signal after bit 'b' (going towards the least significant bit): down inside the byte,
// from bit 0 of a byte to bit 7 of the next byte.
inline uint16_t motorolaNext(uint16_t b) { return (b % 8 == 0) ? (uint16_t)(b + 15) : (uint16_t)(b - 1); }

// Highest byte index the signal touches (for the length check). Walks the bits: at most 32 steps.
bool lastByte(const DbcSignal& s, uint8_t& out) {
    if (s.len == 0 || s.len > 32 || s.start > 63) return false;
    uint16_t b = s.start;
    uint16_t hi = 0;
    for (uint8_t i = 0; i < s.len; i++) {
        if (b > 63) return false;                        // runs off the end of an 8-byte frame
        if (b / 8 > hi) hi = b / 8;
        if (i + 1 < s.len) b = s.motorola ? motorolaNext(b) : (uint16_t)(b + 1);
    }
    out = (uint8_t)hi;
    return true;
}

inline uint32_t bitAt(const CanFrame& f, uint16_t b) { return (f.data[b / 8] >> (b % 8)) & 1u; }

}  // namespace

bool present(const CanFrame& f, const DbcSignal& s) {
    if (s.id == 0 || f.id != s.id) return false;
    uint8_t hi = 0;
    if (!lastByte(s, hi)) return false;
    return f.len > hi;
}

uint32_t raw(const CanFrame& f, const DbcSignal& s) {
    if (!present(f, s)) return 0;
    uint32_t v = 0;
    uint16_t b = s.start;
    if (s.motorola) {
        // Most significant bit first.
        for (uint8_t i = 0; i < s.len; i++) {
            v = (v << 1) | bitAt(f, b);
            b = motorolaNext(b);
        }
    } else {
        // Least significant bit first.
        for (uint8_t i = 0; i < s.len; i++) v |= bitAt(f, (uint16_t)(b + i)) << i;
    }
    return v;
}

bool equals(const CanFrame& f, const DbcSignal& s, uint32_t value, bool& out) {
    if (!present(f, s)) return false;
    out = raw(f, s) == value;
    return true;
}

}  // namespace dbc
