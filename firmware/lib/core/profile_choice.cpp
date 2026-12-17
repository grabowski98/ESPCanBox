#include "profile_choice.h"

#include <string.h>

namespace profchoice {

bool validId(const char* s, size_t n) {
    if (!s || n == 0 || n >= ID_MAX) return false;
    for (size_t i = 0; i < n; i++) {
        const char c = s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return false;
    }
    return true;
}

bool bitrateAllowed(uint32_t b) {
    for (size_t i = 0; i < BITRATE_COUNT; i++)
        if (BITRATES[i] == b) return true;
    return false;
}

bool parse(const char* text, Choice& out) {
    if (!text) return false;
    const size_t len = strlen(text);
    if (len == 0 || len >= TEXT_MAX) return false;
    const char* a = strchr(text, '/');
    if (!a) return false;
    const char* b = strchr(a + 1, '/');
    const size_t carLen = (size_t)(a - text);
    const size_t radioLen = b ? (size_t)(b - a - 1) : (size_t)(text + len - a - 1);
    if (!validId(text, carLen) || !validId(a + 1, radioLen)) return false;
    uint32_t bitrate = 0;
    if (b) {
        const char* d = b + 1;
        if (*d == 0 || strlen(d) > 7) return false;     // up to 1000000
        for (const char* p = d; *p; p++) {
            if (*p < '0' || *p > '9') return false;
            bitrate = bitrate * 10 + (uint32_t)(*p - '0');
        }
        if (*d == '0' || !bitrateAllowed(bitrate)) return false;
    }
    Choice c;
    memcpy(c.car, text, carLen);
    memcpy(c.radio, a + 1, radioLen);
    c.bitrate = bitrate;
    out = c;
    return true;
}

size_t format(const Choice& c, char* out, size_t cap) {
    const size_t carLen = strnlen(c.car, ID_MAX), radioLen = strnlen(c.radio, ID_MAX);
    if (!validId(c.car, carLen) || !validId(c.radio, radioLen)) return 0;
    if (c.bitrate != 0 && !bitrateAllowed(c.bitrate)) return 0;
    char tail[12] = "";
    if (c.bitrate) {
        char digits[11];
        size_t n = 0;
        for (uint32_t v = c.bitrate; v; v /= 10) digits[n++] = (char)('0' + v % 10);
        tail[0] = '/';
        for (size_t i = 0; i < n; i++) tail[1 + i] = digits[n - 1 - i];
        tail[1 + n] = 0;
    }
    const size_t total = carLen + 1 + radioLen + strlen(tail);
    if (cap <= total) return 0;
    memcpy(out, c.car, carLen);
    out[carLen] = '/';
    memcpy(out + carLen + 1, c.radio, radioLen);
    memcpy(out + carLen + 1 + radioLen, tail, strlen(tail) + 1);
    return total;
}

}  // namespace profchoice
