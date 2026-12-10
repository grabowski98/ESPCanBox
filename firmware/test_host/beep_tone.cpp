// Host test: beep tone chosen by the user ("tone", lib/core/beep_tone.h): stored value check, the tone played
// and parsing of the console argument. Synthetic values.
//
// Run: bash tools/run_host_tests.sh (README.md, section on tests on recordings).
#include <cstdio>

#include "beep_tone.h"

static int failures = 0;
static int checks = 0;

static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "OK  " : "FAIL", what);
    checks++;
    if (!ok) failures++;
}

int main() {
    using namespace beeptone;
    std::printf("--- tone played ---\n");
    check(effective(0, 498) == 498, "nothing stored: the car profile tone (498 Hz, the car's buzzer)");
    check(effective(800, 498) == 800, "stored 800 Hz: 800 Hz");
    check(effective(299, 498) == 498 && effective(2501, 498) == 498, "stored value out of range (another firmware): car tone");
    check(effective(300, 498) == 300 && effective(2500, 498) == 2500, "range ends 300 and 2500 Hz accepted");
    std::printf("--- console argument ---\n");
    uint16_t hz = 0;
    check(parseHz("800", hz) && hz == 800, "\"800\" -> 800 Hz");
    check(parseHz("300", hz) && hz == 300 && parseHz("2500", hz) && hz == 2500, "range ends");
    const char* bad[] = {"", "299", "2501", "-800", "+800", "800.5", "8e2", "800Hz", " 800", "99999", "123456"};
    bool allBad = true;
    for (const char* b : bad) allBad = allBad && !parseHz(b, hz);
    check(allBad && hz == 2500, "refused (value kept): empty, out of range, sign, decimal, exponent, unit, space, too long");
    check(!parseHz(nullptr, hz), "no argument");
    std::printf("beep_tone: %d checks, %d errors\n", checks, failures);
    return failures ? 1 : 0;
}
