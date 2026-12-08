// Host test: lines for the tablet app on USB (lib/core/tablet_lines.h): "#car", "#car2", "#key".
// The expected texts are the format of version 1.0.0 (firmware/centralka console_cmds.cpp) and the
// examples parsed by the app (android/centralka UsbCarLink.kt, tests CarLineTest / Car2LineTest).
//
// Run: bash tools/run_host_tests.sh (README.md, section on tests on recordings).
#include <cstdio>
#include <cstring>

#include "tablet_lines.h"

static int failures = 0;

static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "OK  " : "FAIL", what);
    if (!ok) failures++;
}

static void checkLine(const char* got, const char* want, const char* what) {
    std::printf("  %s", got);
    check(std::strcmp(got, want) == 0, what);
}

int main() {
    char line[256];

    std::printf("== #car ==\n");
    tablet::CarLine c;
    tablet::formatCarLine(c, line, sizeof(line));
    checkLine(line, "#car ign=0 acc=0 rev=0 ill=0 doors=-1 vbat=- temp=- park=- s260=-\n", "nothing known");

    const uint8_t s260[7] = {0xA4, 0x1C, 0x8F, 0xBB, 0xC5, 0x50, 0x00};
    c.ign = 1; c.acc = 1; c.rev = 0; c.ill = 1;
    c.doorsKnown = true; c.doors = 0x40;
    c.haveVbat = true; c.vbat = 13.9f;
    c.haveTemp = true; c.tempC = 0x5C / 2.0f - 40.0f;     // byte 7 of 0F6 = 5C -> 6.0 deg C
    c.havePark = true;
    const uint8_t park[6] = {7, 7, 7, 7, 3, 7};
    std::memcpy(c.park, park, 6);
    c.s260 = s260; c.s260Len = 7;
    tablet::formatCarLine(c, line, sizeof(line));
    checkLine(line, "#car ign=1 acc=1 rev=0 ill=1 doors=64 vbat=13.90 temp=6.0 park=7,7,7,7,3,7 s260=A41C8FBBC55000\n",
              "all fields");

    c.doors = 0; c.tempC = -12.5f;
    c.s260Len = 0;                                         // frame seen with length 0: "-"
    tablet::formatCarLine(c, line, sizeof(line));
    checkLine(line, "#car ign=1 acc=1 rev=0 ill=1 doors=0 vbat=13.90 temp=-12.5 park=7,7,7,7,3,7 s260=-\n",
              "doors closed, negative temperature, empty 260");

    const uint8_t long260[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    c.s260 = long260; c.s260Len = 200;                     // the length is not trusted: cut to 8
    tablet::formatCarLine(c, line, sizeof(line));
    check(std::strstr(line, " s260=0102030405060708\n") != nullptr, "260 with length 200 cut to 8 bytes");

    char small[20];
    int n = tablet::formatCarLine(c, small, sizeof(small));
    check(n >= (int)sizeof(small) && std::strlen(small) == sizeof(small) - 1, "small buffer: truncated and terminated");

    std::printf("== hexField ==\n");
    char f[20];
    const uint8_t d[8] = {0x00, 0x12, 0xAB, 0x34, 0xCD, 0x56, 0xEF, 0x00};
    tablet::hexField(d, 8, true, f, sizeof(f));
    check(std::strcmp(f, "0012AB34CD56EF00") == 0, "8 bytes");
    tablet::hexField(d, 3, true, f, sizeof(f));
    check(std::strcmp(f, "0012AB") == 0, "3 bytes");
    tablet::hexField(d, 8, false, f, sizeof(f));
    check(std::strcmp(f, "-") == 0, "stale or never seen -> -");
    tablet::hexField(d, 0, true, f, sizeof(f));
    check(std::strcmp(f, "-") == 0, "length 0 -> -");
    tablet::hexField(d, 9, true, f, sizeof(f));
    check(std::strcmp(f, "0012AB34CD56EF00") == 0, "length 9 cut to 8");
    char tiny[6];
    tablet::hexField(d, 8, true, tiny, sizeof(tiny));
    check(std::strcmp(tiny, "0012") == 0, "buffer of 6: two whole bytes, terminated");

    std::printf("== #car2 ==\n");
    const char* v[tablet::CAR2_FIELDS] = {"0012AB34CD56EF00", "-", "-", "0800001E1E40", "00B000", "40001100",
                                          "00000040", "20", "-", "-", "-"};
    tablet::formatCar2Line(v, line, sizeof(line));
    checkLine(line,
              "#car2 t0=0012AB34CD56EF00 t1=- t2=- air=0800001E1E40 p126=00B000 l227=40001100 e3E1=00000040 h2AD=20 "
              "v1E8=- v2A7=- v267=-\n",
              "example from Car2LineTest");
    const char* full = "0011223344556677";
    const char* w[tablet::CAR2_FIELDS];
    for (size_t i = 0; i < tablet::CAR2_FIELDS; i++) w[i] = full;
    n = tablet::formatCar2Line(w, line, sizeof(line));
    std::printf("  longest line: %d characters\n", n);
    check(n > 0 && n < 256 && line[n - 1] == '\n', "longest #car2 fits in 256 (CON_PRINTF_MAX)");

    std::printf("== #key ==\n");
    tablet::formatKeyLine(0x14, 1, line, sizeof(line));
    checkLine(line, "#key 14 1\n", "pressed");
    tablet::formatKeyLine(0x9E, 0, line, sizeof(line));
    checkLine(line, "#key 9E 0\n", "released");
    tablet::formatKeyLine(0x05, 2, line, sizeof(line));
    checkLine(line, "#key 05 2\n", "held");

    std::printf("failures: %d\n", failures);
    return failures == 0 ? 0 : 1;
}
