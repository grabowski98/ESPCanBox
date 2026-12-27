// Host test: Decoder::motion (does the car stand), used by POST /api/restart over the USB cable.
// Without arguments: single frames, freshness, a profile with its own speed. With a capture as the argument: the
// capture goes through the Decoder class with a 1 ms loop and is compared with frame 0B6 read straight from it.
//
// Run: bash tools/run_host_tests.sh (README.md, section on tests on recordings).
#include <cstdio>
#include <initializer_list>
#include <vector>

#include "candump.h"
#include "decoder.h"
#include "profile_generic.h"

static int failures = 0;

static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "OK  " : "FAIL", what);
    if (!ok) failures++;
}

static void noLog(const char*) {}
using restartrules::Motion;

static CanFrame frame(uint32_t id, std::initializer_list<uint8_t> d) {
    CanFrame f;
    f.id = id;
    f.len = (uint8_t)d.size();
    uint8_t i = 0;
    for (uint8_t b : d) f.data[i++] = b;
    return f;
}

static bool fakeSpeed(const CanFrame& f, uint16_t& v) {
    if (f.id != 0x100 || f.len < 2) return false;
    v = (uint16_t)(f.data[0] << 8 | f.data[1]);
    return true;
}

// Like the public DBC profiles: the reverse gear, and the ignition left at OFF because the source does not name it.
static bool fakeReverse(const CanFrame& f, vehicle::BodyState& out) {
    if (f.id != 0x200) return false;
    out = vehicle::BodyState();
    return true;
}

static void synthetic() {
    DecoderConfig cfg;
    cfg.decoderMode = true;
    static Decoder d;
    d.begin(cfg, noLog);
    check(d.motion(5000) == Motion::UNKNOWN, "no frame yet: unknown");
    d.onCanFrame(frame(0x0B6, {0x1A, 0x2B, 0, 0, 0, 0, 0, 0}), 5000, true);
    check(d.motion(5000) == Motion::STANDING, "engine speed only: standing");
    check(d.motion(7000) == Motion::STANDING && d.motion(7001) == Motion::UNKNOWN, "fresh for 2000 ms");
    d.onCanFrame(frame(0x0B6, {0x1A, 0x2B, 0, 1, 0, 0, 0, 0}), 8000, true);
    check(d.motion(8000) == Motion::MOVING, "lowest non-zero value: moving");
    d.onCanFrame(frame(0x0B6, {0x1A, 0x2B, 1, 0, 0, 0, 0, 0}), 8100, true);
    check(d.motion(8100) == Motion::MOVING, "high byte only: moving");
    d.onCanFrame(frame(0x0B6, {0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 0, 0}), 8200, true);
    check(d.motion(8200) == Motion::UNKNOWN, "FFFF: unknown, not standing");
    d.onCanFrame(frame(0x0B6, {0, 0, 0}), 8300, true);
    check(d.motion(8300) == Motion::UNKNOWN, "short frame: unknown");

    check(!d.ignitionOff(8300), "no ignition frame: not known to be off");
    d.onCanFrame(frame(0x0F6, {0x88, 0, 0, 0, 0, 0, 0, 0}), 8400, true);
    check(!d.ignitionOff(8400), "0F6 88: ignition on");
    d.onCanFrame(frame(0x0F6, {0x80, 0, 0, 0, 0, 0, 0, 0}), 9000, true);
    check(d.ignitionOff(9000) && !d.ignitionOff(10000), "0F6 80: off, for 1 s");

    vehicle::CarProfile own = kCarGeneric;
    DecoderConfig g;
    g.car = &own;
    static Decoder without;
    without.begin(g, noLog);
    without.onCanFrame(frame(0x0B6, {0, 0, 0, 0, 0, 0, 0, 0}), 1000, true);
    check(without.motion(1000) == Motion::UNKNOWN, "profile without a speed: 0B6 of another car means nothing");
    check(!without.ignitionOff(1000), "profile without an ignition: never known to be off");
    own.decodeBody = fakeReverse;
    static Decoder reverseOnly;
    reverseOnly.begin(g, noLog);
    reverseOnly.onCanFrame(frame(0x200, {0}), 1000, true);
    check(reverseOnly.ignitionFresh(1000) && !reverseOnly.ignitionOff(1000), "profile that decodes only the reverse: never known to be off");
    own.decodeSpeed = fakeSpeed;
    static Decoder with;
    with.begin(g, noLog);
    with.onCanFrame(frame(0x100, {0, 0}), 1000, true);
    check(with.motion(1000) == Motion::STANDING, "profile with a speed: 0 = standing");
    with.onCanFrame(frame(0x100, {0, 5}), 1100, true);
    check(with.motion(1100) == Motion::MOVING && with.motion(3101) == Motion::UNKNOWN, "non-zero = moving, then too old");
    with.onCanFrame(frame(0x100, {0xFF, 0xFF}), 5000, true);
    check(with.motion(5000) == Motion::UNKNOWN, "profile with a speed: FFFF = unknown, an upload stays possible");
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
    unsigned ms[3] = {0, 0, 0}, wrong = 0, ignUnknown = 0, offMoving = 0, held = 0, badHold = 0;
    int raw = -1;
    uint32_t rawMs = 0;
    size_t i = 0;
    const uint32_t end = recs.empty() ? 0 : recs.back().ms;
    for (uint32_t now = 1000; now <= end; now++) {
        for (; i < recs.size() && recs[i].ms <= now; i++) {
            const CanFrame& f = recs[i].f;
            d.onCanFrame(f, now, true);
            if (f.id == 0x0B6 && f.len >= 4) {
                raw = f.data[2] * 256 + f.data[3];
                rawMs = now;
            }
        }
        d.tick(now, false);
        const Motion want = raw < 0 || raw == 0xFFFF || now - rawMs > 2000 ? Motion::UNKNOWN
                            : raw == 0 ? Motion::STANDING : Motion::MOVING;
        const Motion got = d.motion(now);
        if (got != want) wrong++;
        // Upload of a program: refused in every ms of driving, and for the motion only then.
        const char* hold = restartrules::uploadHold(false, got);
        if (hold != nullptr) held++;
        if ((hold != nullptr) != (want == Motion::MOVING)) badHold++;
        ms[(int)got]++;
        if (d.ignitionOff(now) && got == Motion::MOVING) offMoving++;
        if (d.power().ignition && got == Motion::UNKNOWN) ignUnknown++;
    }
    std::printf("  ms unknown %u, standing %u, moving %u; unknown with the ignition on %u\n", ms[0], ms[1], ms[2], ignUnknown);
    std::printf("  ms moving with the ignition known to be off %u\n", offMoving);
    std::printf("  ms with an upload refused as not_parked %u\n", held);
    check(badHold == 0, "upload refused exactly while the 0B6 of the capture says moving");
    check(wrong == 0, "in every ms = the last 0B6 of the capture");
}

int main(int argc, char** argv) {
    if (argc > 1) capture(argv[1]);
    else synthetic();
    std::printf("failures: %d\n", failures);
    return failures == 0 ? 0 : 1;
}
