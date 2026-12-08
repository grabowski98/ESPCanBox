// Supply voltage calibration ("vcal", NVS key "vcal"): one fixed offset in mV added to the voltage measured by the
// board, so that "stat", "#car" and the panel show the battery voltage. On proto_v1 the divider sits behind the
// input diode (about 0.8 V lower); the drop depends on the diode a builder fits, hence a per-board calibration.
// The offset is NOT part of the settings backup (another board has another diode), and the Wi-Fi power policy
// keeps using the uncalibrated rail (its 11.0 V threshold is defined for that point, config.h).
// The drop changes with current and temperature: a fixed offset is an approximation (size not measured).
// Logic only, no hardware. Test: test_host/vbat_cal.cpp.
#pragma once
#include <stdint.h>
#include <stdlib.h>

namespace vbatcal {

const int16_t OFS_MIN_MV = -500;    // a meter below the measured point by more than this: wrong reading
const int16_t OFS_MAX_MV = 2000;    // a silicon diode drop with margin

// Offset from one calibration: meter reading at the battery minus the rail measured by the board.
// false = rail not valid (no 12 V, USB power) or offset out of range: nothing to store.
inline bool offsetFrom(float railV, float meterV, float validMinV, int16_t& outMv) {
    if (railV < validMinV || meterV < validMinV) return false;
    const float d = (meterV - railV) * 1000.0f;
    const long mv = (long)(d < 0 ? d - 0.5f : d + 0.5f);
    if (mv < OFS_MIN_MV || mv > OFS_MAX_MV) return false;
    outMv = (int16_t)mv;
    return true;
}

// Voltage to show: rail + offset. An invalid rail (no 12 V) is returned unchanged, so "no 12 V" stays "no 12 V".
inline float apply(float railV, int16_t ofsMv, float validMinV) {
    return railV < validMinV ? railV : railV + ofsMv / 1000.0f;
}

// A stored value outside the range (another firmware, damaged flash) counts as "not calibrated".
inline bool storedValid(int16_t mv) { return mv != 0 && mv >= OFS_MIN_MV && mv <= OFS_MAX_MV; }

// Meter reading typed in the console: "14.7" or "14.70" volts, 6..20 V, nothing else on the line.
inline bool parseVolts(const char* s, float& out) {
    if (s == nullptr || *s == 0) return false;
    char* end = nullptr;
    const float v = strtof(s, &end);
    if (end == s || *end != 0) return false;
    for (const char* p = s; *p; p++)
        if (!((*p >= '0' && *p <= '9') || *p == '.')) return false;   // no sign, exponent, inf, nan
    if (v < 6.0f || v > 20.0f) return false;
    out = v;
    return true;
}

}  // namespace vbatcal
