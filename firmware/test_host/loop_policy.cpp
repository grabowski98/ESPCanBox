// Host test: main loop decisions without hardware (lib/core/loop_policy.h)
// ("deferred save test").
//   - SaveDeferral: saving settings to flash is deferred while the car needs the device
//     (reverse, active sensors), executed once that ends, at most one per loop pass;
//   - Deadline: a deadline with an "active" flag (test beep, amplifier hold), which does not
//     come back after 24.9 days of uptime (millis() wrap-around);
//   - DriverInit: after a driver error at startup the 12 V outputs stay off, the amplifier asleep and the
//     LED red on every loop pass (review: the first pass used to turn the red LED off).
//
// Run: bash tools/run_host_tests.sh (README.md, section on tests on recordings).
#include <cstdio>

#include "loop_policy.h"

static int failures = 0;
static int checks = 0;

static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "OK  " : "FAIL", what);
    checks++;
    if (!ok) failures++;
}

static void testSaveDeferral() {
    std::printf("--- deferral of settings writes ---\n");
    const uint8_t VOL = SaveDeferral::VOLUME, SAVE = SaveDeferral::KEYMAP_SAVE, CLEAR = SaveDeferral::KEYMAP_CLEAR;
    {
        SaveDeferral s;
        check(s.pending() == 0 && s.takeDue(false) == 0 && s.takeDue(true) == 0, "after startup nothing is pending");
        check(s.request(VOL, false) && s.pending() == 0 && s.deferred() == 0, "car free: write at once, nothing pending");
        check(s.request(SAVE, false) && s.request(CLEAR, false) && s.pending() == 0, "car free: the table at once too");
    }
    {
        SaveDeferral s;
        check(!s.request(VOL, true) && s.pending() == VOL && s.deferred() == 1, "car busy: volume deferred");
        check(s.takeDue(true) == 0 && s.pending() == VOL, "still busy: nothing to do, the write waits");
        bool waits = true;
        for (int i = 0; i < 1000; i++)
            if (s.takeDue(true) != 0) waits = false;
        check(waits && s.pending() == VOL, "1000 passes with the car busy: no write at all");
        check(s.takeDue(false) == VOL && s.pending() == 0, "car free: volume write to do, once");
        check(s.takeDue(false) == 0, "the second time nothing");
    }
    {
        SaveDeferral s;
        s.request(VOL, true);
        s.request(VOL, true);
        check(s.pending() == VOL && s.deferred() == 2, "volume twice: one write pending (the console keeps the value)");
        s.request(SAVE, true);
        check(s.pending() == (VOL | SAVE), "volume and table: both pending");
        uint8_t a = s.takeDue(false);
        uint8_t b = s.takeDue(false);
        uint8_t c = s.takeDue(false);
        check(a == VOL && b == SAVE && c == 0, "afterwards: one write per pass (volume, table, nothing)");
    }
    {
        SaveDeferral s;
        s.request(SAVE, true);
        s.request(CLEAR, true);
        check(s.pending() == CLEAR, "map FROM TO, then map reset: only the table removal remains");
        s.request(SAVE, true);
        check(s.pending() == SAVE, "map reset, then map FROM TO: only the table write remains");
        check(s.takeDue(false) == SAVE && s.takeDue(false) == 0, "one table write done");
    }
    {
        SaveDeferral s;
        s.request(VOL, true);
        s.request(CLEAR, true);
        check(s.request(VOL, false) && s.pending() == CLEAR, "an immediate volume write cancels the pending volume write");
        check(s.request(SAVE, false) && s.pending() == 0, "an immediate table write cancels the pending removal");
        check(s.takeDue(false) == 0, "nothing left to do");
    }
    {
        // Car busy with gaps: the save waits for the first free pass, then does not come back.
        SaveDeferral s;
        s.request(VOL, true);
        int done = 0, firstFree = -1;
        for (int i = 0; i < 100; i++) {
            bool busy = i < 40 || (i >= 50 && i < 60);
            if (s.takeDue(busy) != 0) {
                done++;
                if (firstFree < 0) firstFree = i;
            }
        }
        check(done == 1 && firstFree == 40, "busy for 40 passes: write in the 41st, exactly once");
    }
}

static void testDeadline() {
    std::printf("--- deadline with an active flag ---\n");
    Deadline d;
    check(!d.running(0) && !d.running(0x80000001u) && d.leftMs(0x80000001u) == 0,
          "not set: not running, also when the counter passes half of its range (before: running)");
    d.start(1000, 1500);
    check(d.running(1000) && d.leftMs(1000) == 1500 && d.running(2499) && d.leftMs(2499) == 1, "start: runs 1500 ms");
    check(!d.running(2500) && d.leftMs(2500) == 0, "after 1500 ms: end");
    d.poll(2499);
    check(d.active, "poll before the deadline: the flag stays");
    d.poll(2500);
    check(!d.active, "poll after the deadline: the flag is cleared");
    check(!d.running(2500u + 0x80000000u) && !d.running(2500u + 0x80000001u),
          "24.9 days later: not running (a time comparison alone would say 'running' again)");
    // Refresh on every pass (amplifier hold): lasts as long as it is refreshed.
    Deadline a;
    bool on = true;
    for (uint32_t t = 0; t < 5000; t++) {
        a.start(t, 2000);
        a.poll(t);
        if (!a.running(t)) on = false;
    }
    check(on, "refreshed every 1 ms: runs all the time");
    bool heldFor = true;
    for (uint32_t t = 5000; t < 6999; t++) {
        a.poll(t);
        if (!a.running(t)) heldFor = false;
    }
    a.poll(6999);
    check(heldFor && !a.running(6999) && !a.active, "after the last refresh it holds 2000 ms and ends");
    // Millisecond counter wrapping through zero during the deadline.
    Deadline w;
    w.start(0xFFFFFF00u, 1500);
    w.poll(0xFFFFFFFFu);
    bool mid = w.running(0xFFFFFFFFu) && w.running(0x00000100u) && w.leftMs(0x00000100u) == 988;
    w.poll(0x000004DCu);
    check(mid && !w.running(0x000004DCu) && !w.active, "counter wrapping through zero: 1500 ms counted correctly");
}

static void testDriverInit() {
    std::printf("--- safe state after a driver error ---\n");
    DriverInit ok;
    ok.can = ok.audio = ok.radio = true;
    check(outputsAllowed(true, ok, true) && ampAllowed(ok), "all drivers up: outputs and amplifier allowed");
    check(!outputsAllowed(false, ok, true) && !outputsAllowed(true, ok, false),
          "beside the box or profile without outputs: outputs off");
    const char* names[3] = {"CAN", "I2S (audio)", "UART (radio)"};
    for (int i = 0; i < 3; i++) {
        DriverInit d = ok;
        if (i == 0) d.can = false;
        if (i == 1) d.audio = false;
        if (i == 2) d.radio = false;
        char what[96];
        std::snprintf(what, sizeof(what), "%s failed: outputs off, amplifier asleep, LED red", names[i]);
        // the LED stays red whatever the bus does (sound, frames, silence)
        bool red = true;
        for (int app = 0; app < 2; app++)
            red = red && statusLedState(d, true, true, true, app) == LED_RED &&
                  statusLedState(d, true, false, true, app) == LED_RED && statusLedState(d, true, false, false, app) == LED_RED;
        check(!outputsAllowed(true, d, true) && !ampAllowed(d) && red, what);
    }
    check(statusLedState(ok, false, true, true, true) == LED_RED && statusLedState(ok, false, false, false, true) == LED_RED,
          "drivers up, CAN controller not running: red, also with the app connected");
    check(statusLedState(ok, true, true, true, true) == LED_YELLOW && statusLedState(ok, true, true, false, false) == LED_YELLOW,
          "sound: yellow with or without the app and frames");
    check(statusLedState(ok, true, false, true, true) == LED_GREEN, "frames + app: green");
    check(statusLedState(ok, true, false, true, false) == LED_BLUE, "frames without the app: blue");
    check(statusLedState(ok, true, false, false, true) == LED_DIM_GREEN, "app without frames: dim green");
    check(statusLedState(ok, true, false, false, false) == LED_OFF, "neither: off");
    {
        const LedRgb plain = ledWireColour(0, 8, 0, false), swapped = ledWireColour(0, 8, 0, true);
        const LedRgb red = ledWireColour(16, 0, 0, true), blue = ledWireColour(0, 0, 8, true);
        check(plain.r == 0 && plain.g == 8 && plain.b == 0, "LED order WS2812B: colour sent as given");
        check(swapped.r == 8 && swapped.g == 0 && red.r == 0 && red.g == 16 && blue.b == 8 && blue.r == 0 && blue.g == 0,
              "LED with red and green swapped: green and red exchanged, blue unchanged");
    }
    check(!appLinkRecent(false, 0, 1000), "app link: never seen = no");
    check(appLinkRecent(true, 1000, 1000) && appLinkRecent(true, 1000, 5999) && !appLinkRecent(true, 1000, 6000),
          "app link: under 5000 ms since the last line = yes, from 5000 ms = no");
    check(appLinkRecent(true, 2000, 1990), "app link: time newer than now (other task) = age 0 = yes");
    check(appLinkRecent(true, 0xFFFFF000u, 0x00000200u) && !appLinkRecent(true, 0xFFFFF000u, 0x00002000u),
          "app link: counter wrapping through zero counted correctly");
    check(!appLinkRecent(true, 1000, 1000u + 0x80000000u) && !appLinkRecent(true, 1000, 1000u + 0xC0000000u),
          "app link: a stamp older than 24.9 days does not come back as recent");
    DriverInit noCan = ok;
    noCan.can = false;
    DriverInit noAudio = ok;
    noAudio.audio = false;
    check(sleepBusActivity(ok, true, false) && !sleepBusActivity(ok, false, true) && !sleepBusActivity(noAudio, false, true),
          "CAN driver up: bus activity = frames received; the RX pin sample is ignored");
    check(sleepBusActivity(noCan, false, true) && !sleepBusActivity(noCan, false, false),
          "CAN driver failed: a LOW sample of the CAN RX pin (dominant bit) counts as bus activity");

    check(sleepBusActivity(ok, false, false, true) && !sleepBusActivity(ok, false, false, false),
          "CAN driver up, no frames: signs of an active bus (bus errors, dropped 29-bit frames) count as activity");
    BusSignWatch watch;
    check(!watch.poll(500) && !watch.poll(500) && watch.poll(501) && !watch.poll(501) && watch.poll(0),
          "bus signs: first reading only stores, a standing counter = no, any change (also a wrap) = yes");

    {
        UsbHoldSupply u;                                    // thresholds of board v2: 12 V present from 6.0 V, low below 11.8 V
        bool ok1 = true;
        for (uint32_t t = 0; t < 60000; t += 1000) ok1 = ok1 && u.poll(true, 12.4f, 6.0f, 11.8f, t);
        check(ok1, "USB hold: good battery = USB keeps the device awake");
        bool dip = true;
        for (uint32_t t = 60000; t < 85000; t += 1000) dip = dip && u.poll(true, 9.5f, 6.0f, 11.8f, t);
        dip = dip && u.poll(true, 12.4f, 6.0f, 11.8f, 85000) && u.poll(true, 11.0f, 6.0f, 11.8f, 86000);
        check(dip, "USB hold: a dip shorter than 30 s (cranking) changes nothing");
        check(u.poll(true, 11.0f, 6.0f, 11.8f, 115999) && !u.poll(true, 11.0f, 6.0f, 11.8f, 116000),
              "USB hold: 30 s below the threshold = USB no longer counts");
        check(!u.poll(true, 11.0f, 6.0f, 11.8f, 86500u) && u.poll(true, 12.0f, 6.0f, 11.8f, 90000u),
              "USB hold: stays off through a counter wrap, back with the voltage");
        UsbHoldSupply b;
        bool bench = true;
        for (uint32_t t = 0; t < 90000; t += 1000) bench = bench && b.poll(true, 0.7f, 6.0f, 11.8f, t) && b.poll(false, 0.0f, 6.0f, 11.8f, t);
        check(bench, "USB hold: no 12 V (bench) or no divider = USB always counts");
    }

    // CAN driver failed, simulated main loop: one pass per ms, one RX pin sample per pass, sleep after 30 s
    // without activity (SLEEP_AFTER_MS in src/config.h, the same logic as sleepPoll). 120 s of car bus: about one
    // sample in ten LOW (pseudo-random); then silence (pin HIGH).
    const uint32_t SLEEP_AFTER = 30000;
    uint32_t lastActive = 0, sleptAt = 0, seed = 12345;
    bool slept = false;
    for (uint32_t now = 1; now <= 200000 && !slept; now++) {
        bool low = false;
        if (now <= 120000) {
            seed = seed * 1103515245u + 12345u;
            low = ((seed >> 16) % 10) == 0;
        }
        if (sleepBusActivity(noCan, false, low)) lastActive = now;
        else if (now - lastActive >= SLEEP_AFTER) {
            slept = true;
            sleptAt = now;
        }
    }
    char what[96];
    std::snprintf(what, sizeof(what), "CAN driver failed: awake while the bus runs, asleep %lu ms after the last LOW sample",
                  (unsigned long)(sleptAt - lastActive));
    check(slept && lastActive > 119000 && lastActive <= 120000 && sleptAt - lastActive == SLEEP_AFTER, what);

    // Sleep only with 12 V: USB power alone (bench, tablet as the USB host) keeps the device awake.
    const float VALID = 6.0f;                                // NET_VBAT_VALID_MIN_V
    check(!sleepPowerAllows(true, 0.0f, VALID) && !sleepPowerAllows(true, 1.5f, VALID) &&
              !sleepPowerAllows(true, 5.99f, VALID),
          "divider, no 12 V (USB power: 0..1.5 V noise): no deep sleep");
    check(sleepPowerAllows(true, 6.0f, VALID) && sleepPowerAllows(true, 11.0f, VALID) && sleepPowerAllows(true, 12.6f, VALID),
          "divider, 12 V present (parked car, 11..12.6 V): deep sleep allowed as before");
    check(sleepPowerAllows(false, 0.0f, VALID), "board without a divider: cannot tell, sleeps as before");
}

static void testFlashWriteBusy() {
    check(!flashWriteBusy(false, false) && flashWriteBusy(true, false) && flashWriteBusy(false, true) && flashWriteBusy(true, true),
          "flash write for the gate: an update or the archive copy of \"archive save\"");
}

static void testHubLockWait() {
    check(hubLockWaitMs(true, 2, 100) == 2 && hubLockWaitMs(false, 2, 100) == 100,
          "hub lock: the main loop (also for the panel over USB) waits 2 ms, other tasks 100 ms");
}

int main() {
    testHubLockWait();
    testFlashWriteBusy();
    testSaveDeferral();
    testDeadline();
    testDriverInit();
    std::printf("loop_policy: %d checks, %d errors\n", checks, failures);
    return failures ? 1 : 0;
}
