// Host test: deep sleep log for "sleeplog" (lib/core/sleep_log.h): fresh record after power-on, sleeps ended
// by the bus or by a restart, ring of the last entries, clock reset, the printed lines. Synthetic times.
//
// Run: bash tools/run_host_tests.sh (README.md, section on tests on recordings).
#include <cstdio>
#include <cstring>

#include "sleep_log.h"

static int failures = 0;
static int checks = 0;

static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "OK  " : "FAIL", what);
    checks++;
    if (!ok) failures++;
}

static void printAll(const sleeplog::Record& r, uint32_t nowS) {
    char buf[200];
    for (uint8_t i = 0; sleeplog::formatLine(r, nowS, i, buf, sizeof(buf)); i++) std::printf("%s", buf);
}

int main() {
    using namespace sleeplog;
    Record r;
    std::memset(&r, 0xA5, sizeof(r));   // power-on: random RTC content
    std::printf("--- power-on ---\n");
    check(begin(r, 2, START_OTHER), "random content: fresh record");
    check(r.sleeps == 0 && r.wakesBus == 0 && r.startsOther == 0 && r.count == 0, "fresh record: all counters 0");
    printAll(r, 10);

    std::printf("--- one night: awake 300 s, asleep 8 h, woken by the bus ---\n");
    noteSleep(r, 302);
    check(r.pending == 1 && r.sleeps == 1, "sleep noted");
    check(!begin(r, 302 + 28800, START_BUS), "wake-up keeps the record");
    check(r.wakesBus == 1 && r.count == 1 && r.e[0].awakeS == 300 && r.e[0].wakeS - r.e[0].sleepS == 28800,
          "entry: awake 300 s, slept 28800 s, by bus");
    printAll(r, 302 + 28800 + 60);

    std::printf("--- short wake-up without ignition, back to sleep, then a restart while awake ---\n");
    const uint32_t t1 = 302 + 28800;
    noteSleep(r, t1 + 40);
    begin(r, t1 + 40 + 600, START_BUS);
    begin(r, t1 + 40 + 600 + 5, START_OTHER);       // update or crash: no sleep in between
    check(r.wakesBus == 2 && r.startsOther == 1 && r.count == 2, "restart counted, no extra entry");
    noteSleep(r, t1 + 40 + 600 + 100);
    begin(r, t1 + 40 + 600 + 100 + 50, START_OTHER);   // slept, then a reset (not the bus) ended it
    check(r.count == 3 && r.e[2].how == START_OTHER, "sleep ended by a restart: entry says restart");
    printAll(r, t1 + 40 + 600 + 100 + 50 + 10);

    std::printf("--- ring of the last 8 ---\n");
    uint32_t t = 40000;
    for (int k = 0; k < 10; k++) {
        noteSleep(r, t + 10);
        t += 10 + 100 * (uint32_t)(k + 1);
        begin(r, t, START_BUS);
    }
    check(r.count == ENTRIES && r.sleeps == 13, "count stops at 8, sleeps keep counting");
    char buf[200];
    formatLine(r, t, 1, buf, sizeof(buf));
    check(std::strstr(buf, "slept 300s") != nullptr, "oldest shown is the 3rd of the last 10 (slept 300 s)");
    formatLine(r, t, 8, buf, sizeof(buf));
    check(std::strstr(buf, "slept 1000s") != nullptr && std::strstr(buf, "0s ago") != nullptr,
          "newest shown last (slept 1000 s, just now)");
    check(!formatLine(r, t, 10, buf, sizeof(buf)), "no line past the last");

    std::printf("--- clock started again (RTC lost, record kept) ---\n");
    begin(r, 3, START_OTHER);
    check(r.clockResets == 1, "clock going backwards is counted");

    std::printf("--- broken record ---\n");
    Record b = r;
    b.head = 9;
    check(!valid(b), "head out of range: not valid");
    noteSleep(b, 100);
    check(b.sleeps == r.sleeps, "noteSleep on an invalid record changes nothing");
    check(begin(b, 5, START_BUS) && b.count == 0, "begin starts it fresh");
    std::printf("sleep_log: %d checks, %d errors\n", checks, failures);
    return failures ? 1 : 0;
}
