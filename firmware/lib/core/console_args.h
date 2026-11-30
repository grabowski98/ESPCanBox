// Strict parsing of console command arguments (header only, no Arduino.h, tested on the PC:
// test_host/console_alias.cpp).
//
// Up to 2.0.0 the console read arguments with strtoul / atoi / sscanf, which accept rubbish:
// "key ZZ" sent code 00 to the radio and "vol abc" set the beep volume to 0 (silence until a restart).
// These functions accept only the documented form and say "no" to anything else; the caller then
// prints a hint instead of acting.
#pragma once
#include <stdint.h>

namespace conargs {

inline int hexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

// One byte in hex: 1 or 2 hex digits. On success p points after the digits.
inline bool hexByte(const char*& p, uint8_t& out) {
    int d0 = hexDigit(p[0]);
    if (d0 < 0) return false;
    int d1 = hexDigit(p[1]);
    if (d1 < 0) {
        out = (uint8_t)d0;
        p += 1;
        return true;
    }
    if (hexDigit(p[2]) >= 0) return false;      // three digits: not a byte
    out = (uint8_t)(d0 * 16 + d1);
    p += 2;
    return true;
}

inline void skipSpaces(const char*& p) {
    while (*p == ' ') p++;
}

// The whole text is one hex byte, with optional spaces around it ("9B", " 1f ").
inline bool parseHexByte(const char* s, uint8_t& out) {
    const char* p = s;
    skipSpaces(p);
    if (!hexByte(p, out)) return false;
    skipSpaces(p);
    return *p == 0;
}

// The whole text is two hex bytes separated by spaces ("9B 1F").
inline bool parseHexPair(const char* s, uint8_t& a, uint8_t& b) {
    const char* p = s;
    skipSpaces(p);
    if (!hexByte(p, a) || *p != ' ') return false;
    skipSpaces(p);
    if (!hexByte(p, b)) return false;
    skipSpaces(p);
    return *p == 0;
}

// The whole text is a decimal number 0..maxValue (at most 3 digits), with optional spaces around it.
inline bool parseDecimal(const char* s, unsigned maxValue, unsigned& out) {
    const char* p = s;
    skipSpaces(p);
    unsigned v = 0;
    int digits = 0;
    while (*p >= '0' && *p <= '9') {
        if (++digits > 3) return false;
        v = v * 10 + (unsigned)(*p - '0');
        p++;
    }
    if (digits == 0) return false;
    skipSpaces(p);
    if (*p != 0 || v > maxValue) return false;
    out = v;
    return true;
}

}  // namespace conargs
