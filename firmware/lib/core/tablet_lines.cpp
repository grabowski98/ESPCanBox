#include "tablet_lines.h"

#include <stdio.h>
#include <string.h>

namespace tablet {

const char* const CAR2_NAMES[CAR2_FIELDS] = {"t0", "t1", "t2", "air", "p126", "l227", "e3E1", "h2AD", "v1E8", "v2A7", "v267"};

void hexField(const uint8_t* d, uint8_t len, bool valid, char* out, size_t cap) {
    if (cap == 0) return;
    if (!valid || len == 0 || d == nullptr || cap < 2) {
        snprintf(out, cap, "-");
        return;
    }
    const uint8_t n = len <= 8 ? len : 8;
    out[0] = 0;
    for (uint8_t i = 0; i < n && 2 * (size_t)i + 2 < cap; i++) snprintf(out + 2 * i, cap - 2 * i, "%02X", d[i]);
}

int formatCarLine(const CarLine& c, char* out, size_t cap) {
    char vbat[12] = "-";
    if (c.haveVbat) snprintf(vbat, sizeof(vbat), "%.2f", c.vbat);
    char temp[12] = "-";
    if (c.haveTemp) snprintf(temp, sizeof(temp), "%.1f", c.tempC);
    char park[24] = "-";
    if (c.havePark)
        snprintf(park, sizeof(park), "%u,%u,%u,%u,%u,%u", c.park[0], c.park[1], c.park[2], c.park[3], c.park[4],
                 c.park[5]);
    char s260[20];
    hexField(c.s260, c.s260Len, c.s260 != nullptr, s260, sizeof(s260));
    return snprintf(out, cap, "#car ign=%u acc=%u rev=%u ill=%u doors=%d vbat=%s temp=%s park=%s s260=%s\n", c.ign,
                    c.acc, c.rev, c.ill, c.doorsKnown ? (int)c.doors : -1, vbat, temp, park, s260);
}

int formatCar2Line(const char* const v[CAR2_FIELDS], char* out, size_t cap) {
    return snprintf(out, cap, "#car2 %s=%s %s=%s %s=%s %s=%s %s=%s %s=%s %s=%s %s=%s %s=%s %s=%s %s=%s\n",
                    CAR2_NAMES[0], v[0], CAR2_NAMES[1], v[1], CAR2_NAMES[2], v[2], CAR2_NAMES[3], v[3], CAR2_NAMES[4],
                    v[4], CAR2_NAMES[5], v[5], CAR2_NAMES[6], v[6], CAR2_NAMES[7], v[7], CAR2_NAMES[8], v[8],
                    CAR2_NAMES[9], v[9], CAR2_NAMES[10], v[10]);
}

int formatKeyLine(uint8_t code, uint8_t state, char* out, size_t cap) {
    return snprintf(out, cap, "#key %02X %u\n", code, state);
}

}  // namespace tablet
