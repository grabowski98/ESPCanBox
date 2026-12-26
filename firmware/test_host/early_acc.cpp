// Host test of "earlyacc" (lib/core/early_acc.h): ACC to the radio from the unlocking of the car.
// Without an argument: the rules one by one, and the Decoder with made-up frames. With a capture from the car: the
// capture goes through the Decoder class as in the device, including deep sleep in the silent part (a new Decoder,
// only the RTC record stays); after its end the bus stays silent for 4 minutes.
//
// Run: bash tools/run_host_tests.sh (README.md, section on tests on recordings).
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "candump.h"
#include "decoder.h"
#include "early_acc.h"
#include "profile_generic.h"
#include "psa_signals.h"

using earlyacc::EarlyAcc;
using earlyacc::Event;
using earlyacc::Inputs;
using earlyacc::Record;

static int failures = 0;
static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "OK  " : "FAIL", what);
    if (!ok) failures++;
}

// ---------- the class alone ----------
struct Rig {
    Record rec;
    EarlyAcc e;
    uint32_t now = 1000;
    Inputs in;
    Rig() {
        std::memset(&rec, 0xA5, sizeof(rec));      // power-on: random RTC memory
        e.begin(&rec);
        in.enabled = true;
        in.ignitionOff = true;
        in.haveVolts = true;
        in.volts = 12.4f;
    }
    void ignition(bool on) { in.ignitionOn = on; in.ignitionOff = !on; }
    Event lock(bool locked, int frames = 2) {      // frames every 500 ms, as in the car
        Event last = Event::NONE;
        for (int i = 0; i < frames; i++) {
            now += 500;
            e.onLock(locked);
            const Event ev = e.update(in, now);
            if (ev != Event::NONE) last = ev;
        }
        return last;
    }
    Event run(uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 100) {
            now += 100;
            const Event ev = e.update(in, now);
            if (ev != Event::NONE) return ev;
        }
        return Event::NONE;
    }
    void sleepAndWake() { e = EarlyAcc(); e.begin(&rec); }
};

static void rules() {
    std::printf("== rules ==\n");
    {
        Rig r;
        check(!r.e.armed() && r.lock(false) == Event::NONE, "power-on, car open: nothing");
        check(r.lock(true) == Event::NONE && r.e.armed(), "locked with the ignition off: armed");
        r.sleepAndWake();
        check(r.e.armed(), "armed after deep sleep");
        check(r.lock(true, 20) == Event::NONE && !r.e.active() && r.e.armed(), "the bus woke up, still locked: nothing, still armed");
        check(r.lock(false, 1) == Event::NONE && r.lock(false, 1) == Event::STARTED, "unlocked: starts with the second frame");
        check(r.e.active() && r.e.leftMs(r.now) == 180000 && !r.e.armed(), "180 s, arming used up");
        const uint32_t t0 = r.now;
        check(r.run(200000) == Event::END_TIME && r.now - t0 == 180000, "no ignition: ends after exactly 180 s, also with a silent bus");
        check(r.lock(false, 50) == Event::NONE, "still open: does not start again");
        check(r.lock(true) == Event::NONE && r.lock(false) == Event::STARTED, "locked and unlocked again: a new start");
        check(r.lock(true, 1) == Event::END_LOCKED && !r.e.active(), "locked: ends with the first frame");
        r.lock(true, 1);
        check(r.e.armed(), "and is armed for the next unlocking");
    }
    {
        Rig r;
        r.lock(true);
        r.sleepAndWake();
        check(r.lock(false, 3) == Event::NONE && !r.e.armed(), "power-on with the car already locked: not armed");
    }
    {
        Rig r;
        r.lock(false);
        r.ignition(true);
        r.lock(true);
        r.ignition(false);
        check(r.lock(true, 10) == Event::NONE && !r.e.armed(), "locked from inside while driving, then ignition off: not armed");
        check(r.lock(false) == Event::NONE && !r.e.active(), "opening the door to get out: nothing");
        r.lock(true);
        check(r.e.armed() && r.lock(false) == Event::STARTED, "then locked outside and unlocked: starts");
        r.ignition(true);
        check(r.run(100) == Event::END_IGNITION, "ignition: ends");
        r.ignition(false);
        check(r.run(300000) == Event::NONE && !r.e.active(), "ignition off again, still open: nothing");
    }
    {
        Rig r;
        r.lock(false);
        r.lock(true);
        r.lock(false);
        r.sleepAndWake();
        check(!r.e.active() && r.lock(false, 10) == Event::NONE, "restart in the middle: not given a second time");
    }
    {
        Rig r;
        r.lock(false);
        r.lock(true);
        r.in.volts = 11.9f;
        check(r.lock(false) == Event::SKIPPED_LOW, "11.9 V: no start");
        r.in.volts = 12.5f;
        check(r.run(10000) == Event::NONE, "voltage back up: this unlocking is over");
        r.lock(true);
        r.lock(false);
        r.in.volts = 11.7f;
        check(r.run(4000) == Event::NONE && r.e.active(), "11.7 V for 4 s: goes on");
        r.in.volts = 12.1f;
        r.run(1000);
        r.in.volts = 11.7f;
        const uint32_t t0 = r.now;
        check(r.run(10000) == Event::END_LOW && r.now - t0 == 5000, "11.7 V for 5 s: ends");
    }
    {
        Rig r;
        r.lock(false);
        r.lock(true);
        r.in.haveVolts = false;
        check(r.lock(false, 4) == Event::NONE && r.e.armed(), "no voltage reading yet: waits");
        r.in.haveVolts = true;
        check(r.run(100) == Event::STARTED, "reading there: starts");
        r.in.haveVolts = false;
        check(r.run(10000) == Event::END_LOW, "reading gone for 5 s: ends");
    }
    {
        Rig r;
        r.in.enabled = false;
        r.lock(false);
        r.lock(true);
        check(r.e.armed() && r.lock(false) == Event::NONE && !r.e.armed(), "option off: an unlocking starts nothing");
        r.in.enabled = true;
        check(r.run(10000) == Event::NONE, "switched on afterwards: no start from the past");
        r.lock(true);
        r.lock(false);
        r.in.enabled = false;
        check(r.run(100) == Event::END_DISABLED, "switched off while running: ends");
    }
    {
        Rig r;
        r.lock(false);
        r.lock(true);
        r.in.ignitionOff = false;
        check(r.lock(false, 6) == Event::NONE && r.e.armed(), "ignition state not known: waits");
        r.in.ignitionOff = true;
        check(r.run(100) == Event::STARTED, "ignition known to be off: starts");
    }
    {
        Rig r;
        r.lock(false);
        for (int i = 0; i < 20; i++) r.lock(i % 2 != 0, 1);
        check(!r.e.armed() && !r.e.active(), "a lock bit changing with every frame: nothing");
    }
    {
        Rig r;
        r.now = 0xFFFFFFFFu - 60000u;
        r.lock(false);
        r.lock(true);
        check(r.lock(false) == Event::STARTED, "start just before the millisecond counter wraps");
        const uint32_t t0 = r.now;
        check(r.run(200000) == Event::END_TIME && (uint32_t)(r.now - t0) == 180000, "and 180 s across the wrap");
    }
    {
        Rig r;
        r.lock(false);
        r.lock(true);
        r.rec.lock ^= 1;                            // one byte damaged
        r.sleepAndWake();
        check(!r.e.armed(), "damaged RTC record: not armed");
    }
}

// ---------- the Decoder ----------
static double s_t = 0;
static std::vector<std::string> s_log;
static void keepLog(const char* line) {
    if (std::strncmp(line, "[earlyacc]", 10) != 0 && std::strncmp(line, "[car] acc", 9) != 0) return;
    std::printf("  %10.3f %s", s_t, line);
    s_log.push_back(line);
}
static bool logged(const char* part) {
    for (const std::string& l : s_log)
        if (l.find(part) != std::string::npos) return true;
    return false;
}

static std::unique_ptr<Decoder> start(Record* rec, bool on) {
    DecoderConfig cfg;
    cfg.decoderMode = true;
    std::unique_ptr<Decoder> d(new Decoder());
    d->begin(cfg, keepLog);
    d->attachEarlyAcc(rec, earlyacc::Config());
    d->setEarlyAcc(on);
    d->setSupply(true, 12.4f);
    return d;
}

static CanFrame frame(const char* text) {
    CanFrame f;
    char line[64];
    std::snprintf(line, sizeof(line), "(1.000000) can0 %s", text);
    double t = 0;
    if (!parseCandumpLine(line, f, &t)) check(false, "test frame parsed");
    return f;
}

static void decoderCases() {
    std::printf("== decoder ==\n");
    const CanFrame off = frame("0F6#803C1E3678626224"), on = frame("0F6#883C1E3678626224");
    const CanFrame open = frame("2AD#0E00003232"), locked = frame("2AD#8E00003232");
    Record rec;
    std::memset(&rec, 0, sizeof(rec));
    std::unique_ptr<Decoder> d = start(&rec, true);
    uint32_t now = 1000;
    bool gap = false, badOutputs = false;
    const auto step = [&](const CanFrame& ign, const CanFrame& lock, uint32_t ms, bool expectAcc) {
        for (uint32_t t = 0; t < ms; t += 10, now += 10) {
            s_t = now / 1000.0;
            if (t % 500 == 0) d->onCanFrame(ign, now, true);
            if (t % 500 == 100) d->onCanFrame(lock, now, true);
            const PowerOutputs& p = d->tick(now, false).power;
            if (expectAcc && !p.acc) gap = true;
            if (p.pre && (p.ignition || p.reverse || p.illumination || !p.acc)) badOutputs = true;
        }
    };
    step(off, open, 2000, false);
    step(off, locked, 2000, false);
    check(!d->power().acc && d->earlyAcc().armed(), "locked: no ACC, armed");
    step(off, open, 700, false);
    check(d->power().acc && d->power().pre && !d->power().ignition, "unlocked: acc=1 pre=1 ign=0 within 0.7 s");
    step(off, open, 20000, true);
    step(on, open, 5000, true);
    check(!gap, "ACC has no gap from the unlocking through the ignition");
    check(d->power().acc && !d->power().pre && d->power().ignition, "ignition: acc=1 pre=0 ign=1");
    step(off, open, 2490, true);
    check(!gap && d->power().acc && !d->power().pre, "ignition off: ACC still on 2.49 s later, pre=0");
    step(off, open, 100, false);
    check(!d->power().acc, "ACC off after 2.5 s as before");
    check(!badOutputs, "pre=1 only with ACC, without ignition, reverse and illumination");

    // The web panel can paste frames: they never arm or start anything.
    step(off, locked, 2000, false);
    for (int i = 0; i < 10; i++, now += 100) {
        d->onCanFrame(off, now, false);
        d->onCanFrame(open, now, false);
        d->tick(now, false);
    }
    check(!d->power().acc, "frames pasted in the web panel do not unlock");

    // A car profile without the lock state: the option is not available.
    DecoderConfig g;
    g.decoderMode = true;
    g.car = &kCarGeneric;
    Decoder none;
    none.begin(g, keepLog);
    DecoderConfig l;
    Decoder beside;
    l.decoderMode = false;
    beside.begin(l, keepLog);
    check(!none.earlyAccPossible() && !beside.earlyAccPossible() && d->earlyAccPossible(),
          "possible only in decoder mode with a profile that knows the lock");
    CanFrame shortFrame = open;
    shortFrame.len = 4;
    bool v = false;
    check(!psa::decodeLocked(shortFrame, v) && !psa::decodeLocked(off, v), "short 2AD and other frames: no lock state");
}

// ---------- capture ----------
static int capture(const char* path, const char* expect) {
    FILE* fp = std::fopen(path, "rb");
    if (!fp) {
        check(false, "capture opened");
        return 1;
    }
    Record rec;
    std::memset(&rec, 0, sizeof(rec));
    // "live": the capture begins with the car locked; it was locked 13 s earlier, at the end of the capture before it
    // (can_20261111_184217.log, 499.7 s), so the record says so.
    if (std::strcmp(expect, "live") == 0) {
        EarlyAcc before;
        before.begin(&rec);
        Inputs in;
        in.ignitionOff = true;
        const bool states[4] = {false, false, true, true};
        for (int i = 0; i < 4; i++) {
            before.onLock(states[i]);
            before.update(in, 1000 + 500 * i);
        }
    }
    std::unique_ptr<Decoder> d = start(&rec, true);       // option on
    std::unique_ptr<PowerPolicy> ref(new PowerPolicy());  // ACC as it was before this option
    char buf[256];
    double t0 = -1, tLast = -1;
    uint32_t now = 1000, last = 0, lastFrame = 0;
    unsigned wrong = 0, sleeps = 0;
    uint32_t preMs = 0, longest = 0, preStart = 0;
    const auto advance = [&](uint32_t to) {
        while (last < to) {
            last += 10;
            s_t = t0 + ((double)last - 1000.0) / 1000.0;
            const PowerOutputs p = d->tick(last, false).power;
            const PowerOutputs q = ref->update(last);
            if (p.ignition != q.ignition || p.reverse != q.reverse || p.illumination != q.illumination || p.acc != (q.acc || p.pre)) wrong++;
            if (p.pre) {
                if (!preStart) preStart = last;
                preMs += 10;
                if (last - preStart + 10 > longest) longest = last - preStart + 10;
            } else preStart = 0;
            if (!p.acc && last - lastFrame > 30000 && to - last > 100) {   // the device sleeps until the next frame
                sleeps++;
                std::printf("  %10.3f sleep\n", s_t);
                d = start(&rec, true);
                ref.reset(new PowerPolicy());
                last = to - 10;
            }
        }
    };
    while (std::fgets(buf, sizeof(buf), fp)) {
        CanFrame f;
        double t = 0;
        if (!parseCandumpLine(buf, f, &t)) continue;
        if (t0 < 0) { t0 = t; last = 1000; }
        if (t < tLast) continue;                       // the last line of a capture may be cut in the middle
        tLast = t;
        now = (uint32_t)((t - t0) * 1000.0 + 0.5) + 1000;
        advance(now);
        lastFrame = now;
        d->onCanFrame(f, now, true);
        vehicle::BodyState b;
        if (psa::decodeBodyState(f, b)) ref->onBodyState(b, now);
        bool lights = false;
        if (psa::decodeLightsOn(f, lights)) ref->onLights(lights, now);
    }
    std::fclose(fp);
    std::printf("  %10.3f end of the capture, silence follows\n", s_t);
    advance(now + 240000);
    std::printf("  early ACC %.1f s together, longest %.1f s; sleeps %u\n", preMs / 1000.0, longest / 1000.0, sleeps);
    check(wrong == 0, "everything else as without the option (ignition, reverse, lights, the 2.5 s of ACC)");
    if (std::strcmp(expect, "wake") == 0) {
        check(sleeps > 0 && logged("car unlocked: ACC"), "locked, slept, unlocked: ACC given");
        check(longest == 180000 && logged("time is up"), "no ignition and a silent bus: ACC off after 180 s");
    } else if (std::strcmp(expect, "live") == 0) {
        check(logged("car unlocked: ACC") && logged("end: car locked"), "unlocked and locked with the bus awake: given and taken back");
    } else {
        check(preMs == 0 && !logged("[earlyacc]"), "never given in this capture");
    }
    return 0;
}

int main(int argc, char** argv) {
    if (argc > 2) capture(argv[1], argv[2]);
    else {
        rules();
        decoderCases();
    }
    std::printf("failures: %d\n", failures);
    return failures == 0 ? 0 : 1;
}
