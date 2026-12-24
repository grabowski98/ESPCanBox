// Host test: decisions about Wi-Fi, standby and attempts to connect to the home network (net_policy).
//
// Build (from the firmware directory):
//   uvx --from ziglang python -m ziglang c++ -std=c++17 -O1 -Wall -I lib/core test_host/net_policy.cpp
//       lib/core/net_policy.cpp -o .build_host/net_policy.exe
#include <cmath>
#include <cstdio>
#include <cstring>

#include "fault_latch.h"
#include "net_policy.h"
#include "wifi_auto.h"

static int failures = 0;

static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "OK  " : "FAIL", what);
    if (!ok) failures++;
}

static NetInputs awake() {
    NetInputs in;
    in.busAlive = true;
    in.accOn = true;
    return in;
}

static NetInputs quiet() { return NetInputs(); }

// The client polls at time 'ms'.
static NetInputs quietClient(uint32_t ms) {
    NetInputs in;
    in.clientSeen = true;
    in.lastClientMs = ms;
    return in;
}

static void testBasic() {
    NetPolicy p;
    NetDecision d = p.update(awake(), 1000);
    check(d.wifiOn && !d.holdAwake, "car awake: Wi-Fi on, no hold");
    NetInputs in = awake();
    in.enabled = false;
    d = p.update(in, 1100);
    check(!d.wifiOn, "the user switch turns Wi-Fi off");
    in = quiet();
    in.accOn = true;
    d = p.update(in, 1200);
    check(d.wifiOn, "ACC alone = car awake");
    in = quiet();
    in.usbPlugged = true;
    d = p.update(in, 1300);
    check(d.wifiOn && !d.holdAwake, "computer on USB = Wi-Fi on");

    // bus goes silent with no client: off immediately
    d = p.update(quiet(), 1400);
    check(!d.wifiOn && !d.holdAwake, "USB unplugged on a quiet bus without a client: Wi-Fi off");
}

static void testLinger(uint32_t t0, const char* label) {
    char name[160];
    NetPolicy p;
    NetDecision d = p.update(awake(), t0);
    // the client polled just before the bus went silent
    NetInputs in = quietClient(t0 + 500);
    d = p.update(in, t0 + 1000);    // bus goes silent
    std::snprintf(name, sizeof(name), "%s: going quiet with an active client holds", label);
    check(d.wifiOn && d.holdAwake, name);
    // the client stopped polling: 60 s from the last request
    d = p.update(in, t0 + 500 + 59999);
    std::snprintf(name, sizeof(name), "%s: 59.999 s after a request still holds", label);
    check(d.wifiOn && d.holdAwake, name);
    d = p.update(in, t0 + 500 + 60000);
    std::snprintf(name, sizeof(name), "%s: 60 s after a request the standby ends", label);
    check(!d.wifiOn && !d.holdAwake, name);
    // a late request after the decision does not resume standby
    in.lastClientMs = t0 + 500 + 60000;
    d = p.update(in, t0 + 500 + 60001);
    std::snprintf(name, sizeof(name), "%s: an ended standby does not come back without the car waking up", label);
    check(!d.wifiOn && !d.holdAwake, name);

    // 10 min limit with a client polling continuously
    NetPolicy q;
    q.update(awake(), t0);
    uint32_t quietAt = t0 + 100;
    bool held = true;
    uint32_t t = quietAt;
    for (; (uint32_t)(t - quietAt) < 600000; t += 1000) {
        d = q.update(quietClient(t), t);
        if (!d.holdAwake || !d.wifiOn) held = false;
    }
    d = q.update(quietClient(t), t);
    std::snprintf(name, sizeof(name), "%s: an active client holds up to 10 min, then the end", label);
    check(held && !d.holdAwake && !d.wifiOn, name);
    // after the car wakes up, standby is possible again
    q.update(awake(), t + 1000);
    d = q.update(quietClient(t + 2000), t + 2000);
    std::snprintf(name, sizeof(name), "%s: after the car wakes up a new standby", label);
    check(d.holdAwake && d.wifiOn, name);
}

static void testStartQuiet() {
    // start with a silent bus: the first update() = bus silent
    NetPolicy p;
    NetDecision d = p.update(quietClient(5000), 5000);
    check(d.wifiOn && d.holdAwake, "start on a quiet bus with a client: standby");
    d = p.update(quietClient(5000), 5000 + 59999);
    check(d.holdAwake, "start: the client holds 60 s");
    d = p.update(quietClient(5000), 5000 + 60000);
    check(!d.holdAwake && !d.wifiOn, "start: after 60 s without requests the end");

    NetPolicy q;
    bool held = true;
    uint32_t t = 5000;
    for (; t < 5000 + 600000; t += 10000)
        if (!q.update(quietClient(t), t).holdAwake) held = false;
    d = q.update(quietClient(t), t);
    check(held && !d.holdAwake, "start: in total at most 10 min from the first update()");

    NetPolicy r;
    d = r.update(quiet(), 5000);
    check(d.wifiOn && d.holdAwake, "start on a quiet bus without a client: Wi-Fi for 60 s (a client has time to ask)");
    d = r.update(quiet(), 5000 + 59999);
    check(d.wifiOn, "start without a client: still in the 60 s window");
    d = r.update(quiet(), 5000 + 60000);
    check(!d.wifiOn && !d.holdAwake, "start without a client: after 60 s Wi-Fi off");

    // start with a silent bus, the client polls from t = 5 s every 5 s: standby longer than 60 s, up to 10 min
    NetPolicy s;
    NetInputs in = quiet();
    d = s.update(in, 0);
    bool on = d.wifiOn;
    t = 0;
    t = 5000;
    for (; t < 600000; t += 5000) {
        in = quietClient(t);
        if (!s.update(in, t).wifiOn) on = false;
    }
    check(on, "start, client since 5 s: Wi-Fi on for more than 60 s up to 10 min");
    d = s.update(quietClient(t), t);
    check(!d.wifiOn && !d.holdAwake, "start, client since 5 s: after 10 min Wi-Fi off");

    // start after an update: confirmation waits 90 s (longer than the start window), the client polls from 95 s
    NetPolicy u;
    in = quiet();
    in.otaActive = true;
    for (uint32_t k = 0; k <= 90000; k += 1000) u.update(in, k);
    in = quiet();
    on = true;
    for (t = 95000; t < 300000; t += 5000) {
        in = quietClient(t);
        if (!u.update(in, t).wifiOn) on = false;
    }
    check(on, "after a new program is confirmed the client holds Wi-Fi (quiet bus)");
}

static void testClientTime() {
    NetPolicy p;
    p.update(awake(), 1000);
    // client timestamp written by the other core later than nowMs: age 0, not "wrapped"
    NetDecision d = p.update(quietClient(2005), 2000);
    check(d.holdAwake && d.wifiOn, "lastClientMs = nowMs + 5 counts as age 0");
    d = p.update(quietClient(2005), 2005 + 59999);
    check(d.holdAwake, "then the usual 60 s from that timestamp");

    NetPolicy q;
    q.update(awake(), 1000);
    NetInputs in = quietClient(2000);
    in.clientSeen = false;
    d = q.update(in, 2000);
    check(!d.holdAwake, "clientSeen == false: the timestamp does not count");
}

static void testBattery() {
    NetPolicy p;
    p.update(awake(), 1000);
    NetInputs in = quietClient(2000);
    in.batteryMeasured = true;
    in.batteryV = 12.1f;
    NetDecision d = p.update(in, 2000);
    check(d.holdAwake, "voltage above the threshold: standby");
    in.batteryV = 11.79f;
    d = p.update(in, 3000);
    check(!d.holdAwake && !d.wifiOn, "voltage below the threshold: end of standby");

    NetPolicy q;
    q.update(awake(), 1000);
    in = quietClient(2000);
    in.batteryMeasured = false;
    in.batteryV = 3.0f;
    d = q.update(in, 2000);
    check(d.holdAwake, "voltage not measured: no threshold");

    NetPolicy r;
    r.update(awake(), 1000);
    in = quietClient(2000);
    in.batteryMeasured = true;
    in.batteryV = NAN;
    d = r.update(in, 2000);
    check(!d.holdAwake, "voltage NaN while measuring: end of standby");

    NetPolicy s;
    s.update(awake(), 1000);
    in = quietClient(2000);
    in.batteryMeasured = true;
    in.batteryV = 11.8f;
    d = s.update(in, 2000);
    check(d.holdAwake, "voltage equal to the threshold: standby");

    // the voltage does not matter while the car is awake
    NetPolicy u;
    in = awake();
    in.batteryMeasured = true;
    in.batteryV = 10.0f;
    d = u.update(in, 1000);
    check(d.wifiOn, "car awake: low voltage does not turn Wi-Fi off");
}

static void testOta() {
    NetPolicy p;
    p.update(awake(), 1000);
    NetInputs in = quiet();
    in.otaActive = true;
    NetDecision d = p.update(in, 2000);
    check(d.holdAwake && d.wifiOn, "otaActive: holds and Wi-Fi on");
    in.enabled = false;
    d = p.update(in, 3000);
    check(d.holdAwake && !d.wifiOn, "otaActive with enabled == false: holds, Wi-Fi off");
    in.uploadBusy = true;
    d = p.update(in, 4000);
    check(d.holdAwake && d.wifiOn, "uploadBusy: Wi-Fi on also with enabled == false");
    in.uploadBusy = false;
    d = p.update(in, 5000);
    check(d.holdAwake && !d.wifiOn, "upload finished: the switch works");
    in.otaActive = false;
    d = p.update(in, 6000);
    check(!d.holdAwake && !d.wifiOn, "otaActive released: holdAwake == false in the same call");

    // otaActive also holds after 10 minutes of silence
    NetPolicy q;
    q.update(awake(), 0);
    q.update(quiet(), 100);
    in = quiet();
    in.otaActive = true;
    d = q.update(in, 900000);
    check(d.holdAwake && d.wifiOn, "otaActive holds regardless of the 10 min limit");
    in.otaActive = false;
    d = q.update(in, 900001);
    check(!d.holdAwake && !d.wifiOn, "after otaActive without a client: the end");
}

static void testSta(uint32_t t0, const char* label) {
    char name[160];
    NetPolicy p;
    NetInputs in = awake();
    in.staConfigured = true;
    NetDecision d = p.update(in, t0);
    std::snprintf(name, sizeof(name), "%s: no pulse at once (the start makes the first connection)", label);
    check(!d.staAttempt, name);
    int pulses = 0;
    bool earlyPulse = false;
    for (uint32_t t = 1000; t <= 120000; t += 1000) {
        d = p.update(in, t0 + t);
        if (d.staAttempt) {
            pulses++;
            if (t % 30000 != 0) earlyPulse = true;
        }
    }
    std::snprintf(name, sizeof(name), "%s: tries every 30 s", label);
    check(pulses == 4 && !earlyPulse, name);

    // someone on our network: every 5 min
    NetPolicy q;
    in.apStations = 1;
    q.update(in, t0);
    pulses = 0;
    for (uint32_t t = 1000; t <= 600000; t += 1000)
        if (q.update(in, t0 + t).staAttempt) pulses++;
    std::snprintf(name, sizeof(name), "%s: with a client on our network every 5 min", label);
    check(pulses == 2, name);

    // engine running: never
    NetPolicy r;
    in.apStations = 0;
    in.engineRunning = true;
    pulses = 0;
    for (uint32_t t = 0; t <= 600000; t += 1000)
        if (r.update(in, t0 + t).staAttempt) pulses++;
    std::snprintf(name, sizeof(name), "%s: never with the engine running", label);
    check(pulses == 0, name);
    // after the engine is switched off, the first pulse after a full 30 s
    in.engineRunning = false;
    bool at30 = false, before30 = false;
    for (uint32_t t = 601000; t <= 631000; t += 1000) {
        bool a = r.update(in, t0 + t).staAttempt;
        if (a && t < 631000) before30 = true;
        if (a && t == 631000) at30 = true;
    }
    std::snprintf(name, sizeof(name), "%s: after the engine stops the first try after 30 s", label);
    check(at30 && !before30, name);

    // connected, not configured, Wi-Fi off, flashing: never
    NetPolicy s;
    NetInputs a = awake();
    a.staConfigured = true;
    a.staConnected = true;
    NetInputs b = awake();
    NetInputs c = awake();
    c.staConfigured = true;
    c.enabled = false;
    NetInputs e = awake();
    e.staConfigured = true;
    e.uploadBusy = true;
    e.otaActive = true;
    pulses = 0;
    NetPolicy s2, s3, s4;
    for (uint32_t t = 0; t <= 300000; t += 1000) {
        if (s.update(a, t0 + t).staAttempt) pulses++;
        if (s2.update(b, t0 + t).staAttempt) pulses++;
        if (s3.update(c, t0 + t).staAttempt) pulses++;
        if (s4.update(e, t0 + t).staAttempt) pulses++;
    }
    std::snprintf(name, sizeof(name), "%s: no tries when connected / no network / Wi-Fi off / uploading", label);
    check(pulses == 0, name);
}

// Crash counter that holds the network (lib/core/fault_latch.h): two program slots, MAX = NET_FAULT_RESETS_MAX.
static void testFaultLatch() {
    const uint32_t A = 0x10000, B = 0x340000;
    const uint8_t MAX = 2;
    FaultLatch f;
    std::memset(&f, 0xA5, sizeof(f));                      // RTC memory after power-on: random
    f.atBoot(true, false, A, MAX);
    check(f.count == 0 && !f.blocked && f.switched == 0, "crash counter: power-on clears random content");
    f.atBoot(false, true, A, MAX);
    check(f.count == 1 && !f.blocked, "crash counter: own crash counts");
    f.atBoot(false, true, A, MAX);
    check(f.count == 2 && f.blocked == 1, "crash counter: second own crash holds the network");
    f.atBoot(true, false, A, MAX);
    for (int i = 0; i < 3; i++) {                          // A uploads B, B crashes at its first start, back to A
        f.noteSwitch(A);
        f.atBoot(false, true, A, MAX);                     // B died before it could count anything
    }
    check(f.count == 0 && !f.blocked, "crash counter: three rejected updates do not count against the old program");
    f.noteSwitch(A);
    f.atBoot(false, false, B, MAX);                        // B starts, runs its setup(), then crashes
    f.atBoot(false, true, A, MAX);
    check(f.count == 0 && f.switched == 0, "crash counter: the same when the new program got further before the crash");
    f.atBoot(false, true, A, MAX);
    check(f.count == 1, "crash counter: only the first start after the switch is excused");
    f.clear();
    f.noteSwitch(A);
    f.atBoot(false, false, B, MAX);
    f.atBoot(false, true, B, MAX);
    f.atBoot(false, true, B, MAX);
    check(f.blocked == 1, "crash counter: a confirmed new program that keeps crashing is held");
}

// ---------- "wifi auto" ----------

struct AutoRun {
    WifiAuto a;
    WifiAutoInputs in;
    uint32_t t;
    explicit AutoRun(uint32_t t0) : t(t0) { in.autoOn = true; }
    // Runs for 'ms' in 100 ms passes; returns the last decision.
    bool run(uint32_t ms) {
        bool off = false;
        for (uint32_t i = 0; i <= ms; i += 100) off = a.update(in, t + i);
        t += ms;
        return off;
    }
};

static void testAuto(uint32_t t0, const char* label) {
    std::printf("--- wifi auto, %s ---\n", label);
    {
        AutoRun r(t0);
        r.in.autoOn = false;
        r.in.appOnUsb = true;
        check(!r.run(60000), "setting off: the app on USB changes nothing");
        r.in.autoOn = true;
        check(!r.run(9900) && r.run(200), "switched on with the app connected: off after 10 s");
    }
    {
        AutoRun r(t0);
        check(r.run(19900), "start: Wi-Fi waits for the app");
        check(!r.run(200), "no app in 20 s: Wi-Fi comes up");
        check(!r.run(3600000), "no app at all: stays on");
        r.in.appOnUsb = true;
        check(!r.run(9900), "app present for 9.9 s: still on");
        check(r.run(200), "app present for 10 s: off");
        r.in.appOnUsb = false;
        check(r.run(24800), "app gone for less than 25 s: still off");
        check(!r.run(300), "app gone for 25 s: Wi-Fi comes back");
        r.in.appOnUsb = true;
        r.run(5000);
        r.in.appOnUsb = false;
        r.run(2000);
        r.in.appOnUsb = true;
        check(r.run(3200), "a gap under 3 s does not restart the 10 s");
    }
    {
        AutoRun r(t0);
        r.run(5000);
        r.in.appOnUsb = true;
        r.run(100);
        r.in.appOnUsb = false;
        check(r.run(20000), "app seen during the start wait: Wi-Fi does not come up in between");
        check(!r.run(6000), "... and comes up when the app does not return");
    }
    {
        AutoRun r(t0);
        r.run(21000);
        r.in.appOnUsb = r.in.clientActive = true;
        check(!r.run(599000), "a phone in the panel delays switching off");
        check(r.run(2000), "... for 10 minutes at most");
    }
    {
        AutoRun r(t0);
        r.run(21000);
        r.in.appOnUsb = r.in.uploadBusy = true;
        check(!r.run(700000), "an upload over Wi-Fi is never cut");
    }
    {
        AutoRun r(t0);
        r.in.appOnUsb = r.in.confirmPending = true;
        check(!r.run(60000), "a new program waiting for confirmation: network up, also right after the start");
        r.in.confirmPending = false;
        check(r.run(100), "confirmed: off");
    }
    {
        AutoRun r(t0);
        r.in.appOnUsb = true;
        check(r.run(30000), "app connected: off");
        r.a.open(r.t);
        check(!r.run(100) && r.a.openLeftS(r.t) == 600, "open: on at once, 600 s left");
        check(!r.run(599000), "open: on for 10 minutes");
        check(r.run(2000) && r.a.openLeftS(r.t) == 0, "... then off again");
        r.a.open(r.t);
        r.run(1000);
        r.a.close();
        check(r.run(100), "close: off at once");
    }
}

static void testAutoOffInPolicy() {
    std::printf("--- wifi auto in the Wi-Fi rules ---\n");
    NetPolicy p;
    NetInputs in = awake();
    in.autoOff = true;
    NetDecision d = p.update(in, 1000);
    check(!d.wifiOn && !d.holdAwake, "car awake, app on USB: Wi-Fi off, no hold");
    in.uploadBusy = in.otaActive = true;
    check(p.update(in, 1100).wifiOn, "the upload itself keeps Wi-Fi on");
    in.uploadBusy = false;
    d = p.update(in, 1200);
    check(!d.wifiOn && d.holdAwake, "upload over USB: device awake, Wi-Fi stays off");
    in.otaActive = in.autoOff = false;
    check(p.update(in, 1300).wifiOn, "app gone: Wi-Fi back");

    NetPolicy q;
    in = quiet();
    in.autoOff = true;
    d = q.update(in, 1000);
    check(!d.wifiOn && d.holdAwake, "start with a quiet bus, waiting for the app: awake, Wi-Fi off");
    in.autoOff = false;
    d = q.update(in, 21000);
    check(d.wifiOn && d.holdAwake, "... no app: Wi-Fi up for the rest of the 60 s");
    check(!q.update(in, 61000).wifiOn, "... and off after them");

    NetPolicy s;
    in = awake();
    in.staConfigured = in.autoOff = true;
    bool any = false;
    for (uint32_t t = 0; t < 120000; t += 1000) any = any || s.update(in, t).staAttempt;
    check(!any, "Wi-Fi off by the app: no attempts to join the home network");
}

int main() {
    testFaultLatch();
    testBasic();
    testLinger(1000, "standby");
    testLinger(0xFFFFFFFFu - 30000, "standby with millis wrapping");
    testStartQuiet();
    testClientTime();
    testBattery();
    testOta();
    testAuto(1000, "from the start");
    testAuto(0xFFFFFFFFu - 25000, "millis wrapping");
    testAutoOffInPolicy();
    testSta(0, "home network");
    testSta(0xFFFFFFFFu - 100000, "home network with millis wrapping");
    if (failures == 0) std::printf("\nALL OK\n");
    else std::printf("\nERRORS: %d\n", failures);
    return failures == 0 ? 0 : 1;
}
