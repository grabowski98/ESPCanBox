// Host test: supply voltage calibration "vcal" (lib/core/vbat_cal.h): offset from a meter reading, the
// displayed voltage, the stored value check and parsing of the console argument. Synthetic values.
//
// Run: bash tools/run_host_tests.sh (README.md, section on tests on recordings).
#include <cstdio>

#include "vbat_cal.h"

static int failures = 0;
static int checks = 0;

static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "OK  " : "FAIL", what);
    checks++;
    if (!ok) failures++;
}

static bool near(float a, float b) { return a - b < 0.0005f && b - a < 0.0005f; }

int main() {
    const float VALID = 6.0f;
    int16_t o = 0;
    std::printf("--- offset ---\n");
    check(vbatcal::offsetFrom(13.90f, 14.70f, VALID, o) && o == 800,
          "rail 13.90 V behind the diode, meter 14.70 V at the battery: +800 mV (20.11.2026 numbers)");
    check(vbatcal::offsetFrom(12.43f, 12.40f, VALID, o) && o == -30, "board v2 (no diode): small negative offset -30 mV");
    check(!vbatcal::offsetFrom(3.0f, 14.7f, VALID, o), "USB power only (rail 3.0 V): refused");
    check(!vbatcal::offsetFrom(13.9f, 17.0f, VALID, o), "meter 3.1 V above the rail: out of range, refused");
    check(!vbatcal::offsetFrom(13.9f, 13.3f, VALID, o), "meter 0.6 V below the rail: out of range, refused");
    check(vbatcal::offsetFrom(12.0f, 14.0f, VALID, o) && o == 2000, "exactly +2000 mV: accepted");
    std::printf("--- shown voltage ---\n");
    check(near(vbatcal::apply(13.90f, 800, VALID), 14.70f), "13.90 V + 800 mV = 14.70 V");
    check(near(vbatcal::apply(3.0f, 800, VALID), 3.0f), "no 12 V stays no 12 V (3.0 V unchanged)");
    check(near(vbatcal::apply(13.90f, 0, VALID), 13.90f), "not calibrated: unchanged");
    std::printf("--- stored value ---\n");
    check(!vbatcal::storedValid(0) && vbatcal::storedValid(800) && !vbatcal::storedValid(2001) &&
              !vbatcal::storedValid(-501) && vbatcal::storedValid(-500),
          "0 = not calibrated, -500..2000 valid, outside = ignored");
    std::printf("--- console argument ---\n");
    float v = 0;
    check(vbatcal::parseVolts("14.70", v) && near(v, 14.70f), "\"14.70\" -> 14.70 V");
    check(vbatcal::parseVolts("14", v) && near(v, 14.0f), "\"14\" -> 14.00 V");
    const char* bad[] = {"", "14,7", "-14", "+14", "1e1", "inf", "nan", "14.7V", "5.9", "20.1", "14 7"};
    bool allBad = true;
    for (const char* b : bad) allBad = allBad && !vbatcal::parseVolts(b, v);
    check(allBad, "refused: empty, comma, sign, exponent, inf, nan, unit, below 6 V, above 20 V, space");
    std::printf("vbat_cal: %d checks, %d errors\n", checks, failures);
    return failures ? 1 : 0;
}
