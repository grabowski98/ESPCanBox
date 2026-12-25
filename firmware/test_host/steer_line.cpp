// Host test: the "#steer" line for the rear camera app (lib/core/tablet_lines.h steerDue / formatSteerLine and
// Decoder::steeringFresh / steeringRaw).
// Without arguments: format, timing rules, freshness, a car profile without the angle.
// With a capture as the argument: the capture goes through the Decoder class with a 1 ms loop, as in the device, and
// every line is compared with frame 10B read straight from the capture.
//
// Run: bash tools/run_host_tests.sh (README.md, section on tests on recordings).
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <vector>

#include "candump.h"
#include "decoder.h"
#include "profile_generic.h"
#include "tablet_lines.h"

static int failures = 0;

static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "OK  " : "FAIL", what);
    if (!ok) failures++;
}

static void noLog(const char*) {}

static CanFrame frame(uint32_t id, std::initializer_list<uint8_t> d) {
    CanFrame f;
    f.id = id;
    f.len = (uint8_t)d.size();
    uint8_t i = 0;
    for (uint8_t b : d) f.data[i++] = b;
    return f;
}

static bool lineIs(bool known, int16_t v, const char* want) {
    char l[16];
    const int n = tablet::formatSteerLine(known, v, l, sizeof(l));
    return n == (int)std::strlen(want) && std::strcmp(l, want) == 0;
}

static void synthetic() {
    std::printf("== format ==\n");
    check(lineIs(true, 0, "#steer 0\n") && lineIs(true, -5, "#steer -5\n") && lineIs(true, 5107, "#steer 5107\n"),
          "signed decimal number");
    check(lineIs(true, -32768, "#steer -32768\n"), "longest line: 14 bytes");
    check(lineIs(false, 123, "#steer -\n"), "angle not known: -");

    std::printf("== when ==\n");
    tablet::SteerState st;
    check(!tablet::steerDue(1000, 0, true, 10, st), "reverse off: nothing");
    check(tablet::steerDue(1001, 1, true, 10, st), "reverse engaged: at once");
    check(!tablet::steerDue(1002, 1, true, 10, st) && !tablet::steerDue(2000, 1, true, 10, st), "no change: wait");
    check(tablet::steerDue(2001, 1, true, 10, st), "no change: again after 1 s");
    check(!tablet::steerDue(2100, 1, true, 11, st), "change after 99 ms: wait");
    check(tablet::steerDue(2101, 1, true, 12, st) && st.value == 12, "change after 100 ms: the newest value");
    check(!tablet::steerDue(2200, 1, false, 12, st) && tablet::steerDue(2201, 1, false, 12, st), "angle lost: a change");
    check(!tablet::steerDue(2400, 1, false, 99, st), "still not known: the old number does not count as a change");
    check(tablet::steerDue(2401, 1, true, 12, st), "angle back: a change");
    check(!tablet::steerDue(2402, 0, true, 50, st), "reverse released: nothing");
    check(tablet::steerDue(2403, 1, true, 12, st), "reverse again: at once, also 2 ms after the last line");
    tablet::SteerState w;
    w.on = true; w.known = true; w.value = 1; w.sentMs = 0xFFFFFFF0u;
    check(!tablet::steerDue(83, 1, true, 2, w) && tablet::steerDue(84, 1, true, 2, w), "millis() wrap: 99 ms wait, 100 ms send");

    std::printf("== Decoder ==\n");
    DecoderConfig cfg;
    cfg.decoderMode = true;
    static Decoder d;
    d.begin(cfg, noLog);
    check(!d.steeringFresh(0, tablet::STEER_FRESH_MS), "start: not known");
    d.onCanFrame(frame(0x10B, {0xEC, 0x35, 0, 0, 0, 0, 0}), 1000, true);
    check(d.steeringFresh(1000, tablet::STEER_FRESH_MS) && d.steeringRaw() == -5067, "10B EC 35 = -5067");
    d.onCanFrame(frame(0x10B, {0x13, 0xF3, 0, 0, 0, 0, 0}), 1100, true);
    check(d.steeringRaw() == 5107, "10B 13 F3 = 5107");
    d.onCanFrame(frame(0x10B, {0x00}), 1500, true);
    check(d.steeringRaw() == 5107 && d.steeringFresh(1600, tablet::STEER_FRESH_MS) &&
          !d.steeringFresh(1601, tablet::STEER_FRESH_MS), "1 byte frame ignored; 500 ms fresh, 501 ms not");
    DecoderConfig g;
    g.decoderMode = true;
    g.car = &kCarGeneric;
    static Decoder dg;
    dg.begin(g, noLog);
    dg.onCanFrame(frame(0x10B, {0x13, 0xF3, 0, 0, 0, 0, 0}), 1000, true);
    check(!dg.steeringFresh(1000, tablet::STEER_FRESH_MS), "a car profile without the angle: never known");
}

static void capture(const char* path) {
    FILE* fp = std::fopen(path, "rb");
    if (!fp) {
        check(false, "capture opened");
        return;
    }
    struct Rec { uint32_t ms; CanFrame f; };
    std::vector<Rec> recs;
    char buf[256];
    double t0 = -1;
    while (std::fgets(buf, sizeof(buf), fp)) {
        CanFrame f;
        double t = 0;
        if (!parseCandumpLine(buf, f, &t)) continue;
        if (t0 < 0) t0 = t;
        recs.push_back({(uint32_t)((t - t0) * 1000.0 + 0.5) + 1000, f});
    }
    std::fclose(fp);

    DecoderConfig cfg;
    cfg.decoderMode = true;
    static Decoder d;
    d.begin(cfg, noLog);
    tablet::SteerState st;
    unsigned lines = 0, reverses = 0, unknown = 0, wrong = 0, outside = 0, early = 0, late = 0, notFirst = 0;
    int lo = 32767, hi = -32768, prevV = 0;
    bool haveRaw = false, revBefore = false, prevKnown = false;
    int raw = 0;
    uint32_t rawMs = 0, lastLine = 0;
    size_t i = 0;
    const uint32_t end = recs.empty() ? 0 : recs.back().ms;
    for (uint32_t now = 1000; now <= end; now++) {
        for (; i < recs.size() && recs[i].ms <= now; i++) {
            const CanFrame& f = recs[i].f;
            d.onCanFrame(f, now, true);
            if (f.id == 0x10B && f.len >= 2) {          // read here on its own, without the decoder
                raw = f.data[0] * 256 + f.data[1];
                if (raw > 32767) raw -= 65536;
                haveRaw = true;
                rawMs = now;
            }
        }
        d.tick(now, false);
        const bool rev = d.power().reverse;
        const bool known = d.steeringFresh(now, tablet::STEER_FRESH_MS);
        const bool due = tablet::steerDue(now, rev, known, d.steeringRaw(), st);
        const bool first = rev && !revBefore;
        revBefore = rev;
        if (first) {
            reverses++;
            if (!due) notFirst++;
        }
        const bool wantKnown = haveRaw && now - rawMs <= 500;
        if (!due) {
            if (rev && now - lastLine >= 1000) late++;
            if (rev && now - lastLine >= 100 && (wantKnown != prevKnown || (wantKnown && raw != prevV))) late++;
            continue;
        }
        lines++;
        if (!rev) outside++;
        if (!first && now - lastLine < 100) early++;
        if (known != wantKnown || (known && d.steeringRaw() != raw)) wrong++;
        if (!known) unknown++;
        else {
            if (raw < lo) lo = raw;
            if (raw > hi) hi = raw;
        }
        prevKnown = wantKnown;
        prevV = raw;
        lastLine = now;
    }
    std::printf("  reverse engaged %u times, #steer lines %u (unknown %u), values %d..%d\n", reverses, lines, unknown, lo, hi);
    check(reverses > 0 && lines > reverses, "the capture has reverse and lines");
    check(notFirst == 0, "first line in the pass reverse is engaged");
    check(outside == 0, "no line outside reverse");
    check(wrong == 0, "every line = the last 10B of the capture");
    check(early == 0 && late == 0, "a change at most every 100 ms and not later, a repeat after 1 s");
}

int main(int argc, char** argv) {
    if (argc > 1) capture(argv[1]);
    else synthetic();
    std::printf("failures: %d\n", failures);
    return failures == 0 ? 0 : 1;
}
