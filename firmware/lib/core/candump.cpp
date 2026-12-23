#include "candump.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int hexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool parseCandumpLine(const char* line, CanFrame& out, double* timeSec) {
    if (timeSec) *timeSec = -1.0;
    const char* p = line;
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '#') return false;                // comment (e.g. a "# KROK ..." step marker)
    if (*p == '(') {
        if (timeSec) *timeSec = atof(p + 1);
        p = strchr(p, ')');
        if (!p) return false;
        p++;
    }
    const char* hash = strchr(p, '#');
    if (!hash) return false;
    // identifier: hexadecimal digits directly before the '#' character
    const char* idStart = hash;
    while (idStart > p && hexVal(*(idStart - 1)) >= 0) idStart--;
    if (idStart == hash || hash - idStart > 3) return false;   // 11-bit frames only
    uint32_t id = 0;
    for (const char* q = idStart; q < hash; q++) id = (id << 4) | (uint32_t)hexVal(*q);

    uint8_t len = 0;
    const char* d = hash + 1;
    while (hexVal(d[0]) >= 0 && hexVal(d[1]) >= 0) {
        if (len >= 8) return false;
        out.data[len++] = (uint8_t)((hexVal(d[0]) << 4) | hexVal(d[1]));
        d += 2;
    }
    out.id = id;
    out.len = len;
    return true;
}

unsigned formatCandumpLine(char* out, unsigned cap, const CanFrame& f, uint32_t nowMs) {
    static const char HEX_DIGITS[] = "0123456789ABCDEF";
    const uint8_t len = f.len > 8 ? 8 : f.len;
    int n = snprintf(out, cap, "(%lu.%03lu) can0 %03lX#", (unsigned long)(nowMs / 1000), (unsigned long)(nowMs % 1000),
                     (unsigned long)f.id);
    if (n < 0 || (unsigned)n + 2u * len + 2u > cap) return 0;
    for (uint8_t i = 0; i < len; i++) {
        out[n++] = HEX_DIGITS[f.data[i] >> 4];
        out[n++] = HEX_DIGITS[f.data[i] & 0x0F];
    }
    out[n++] = '\r';
    out[n++] = '\n';
    return (unsigned)n;
}
