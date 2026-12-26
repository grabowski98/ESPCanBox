// Host test on captures from the car: "parking sensors switched off" as the tablet app can tell it from the lines it
// already gets. "#car" park= stays 7,7,7,7,7,7 then (the same as "no obstacle"); "#car2" p126 = frame 126, whose
// byte 1 has bits 18 set while the sensors are off. Compared with the state in frame 0E1 (rear / front state 2 = off;
// valid only with the ignition on, with it off the state is always 6).
// The capture goes through the Decoder class, as in the device.
//
// Run: bash tools/run_host_tests.sh (README.md, section on tests on recordings).
#include <cstdio>

#include "candump.h"
#include "decoder.h"

static int failures = 0;

static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "OK  " : "FAIL", what);
    if (!ok) failures++;
}

static void noLog(const char*) {}

int main(int argc, char** argv) {
    FILE* fp = argc > 1 ? std::fopen(argv[1], "rb") : nullptr;
    if (!fp) {
        check(false, "capture opened");
        return 1;
    }
    DecoderConfig cfg;
    cfg.decoderMode = true;
    static Decoder d;
    d.begin(cfg, noLog);
    char buf[256];
    double t0 = -1;
    unsigned off = 0, offZones = 0, on = 0, mismatch = 0, stale = 0, switches = 0;
    uint32_t differ = 0, longest = 0;                 // how long 0E1 and 126 said different things
    bool last = false, have = false, differs = false;
    while (std::fgets(buf, sizeof(buf), fp)) {
        CanFrame f;
        double t = 0;
        if (!parseCandumpLine(buf, f, &t)) continue;
        if (t0 < 0) t0 = t;
        const uint32_t now = (uint32_t)((t - t0) * 1000.0 + 0.5) + 1000;
        d.onCanFrame(f, now, true);
        if (f.id != 0x0E1) continue;
        const RawFrame& r = d.car().f126;
        if (!r.seen) continue;
        if (now - r.ms > 3000) {                       // CAR2_FRESH_MS: the field would be "-"
            stale++;
            continue;
        }
        const bool p126Off = (r.d[0] & 0x18) == 0x18;
        const vehicle::ParkingState& p = d.beeper().last();
        if (have && p126Off != last) switches++;
        have = true;
        last = p126Off;
        const bool all7 = p.rearLeft == 7 && p.rearCenter == 7 && p.rearRight == 7 && p.frontLeft == 7 &&
                          p.frontCenter == 7 && p.frontRight == 7;
        if (p126Off) {
            off++;
            if (!all7) offZones++;
        } else on++;
        if (p.rearStatus == 6) {                       // ignition off: 0E1 says nothing about the switch
            differs = false;
            continue;
        }
        const bool s2 = p.rearStatus == 2 && p.frontStatus == 2;
        if (s2 != p126Off) {
            mismatch++;
            if (!differs) differ = now;
            if (now - differ > longest) longest = now - differ;
            differs = true;
        } else differs = false;
    }
    std::fclose(fp);
    std::printf("  0E1 frames with the sensors off %u, on %u, switched %u times; 126 too old %u\n", off, on, switches, stale);
    std::printf("  0E1 and 126 different: %u frames, longest %u ms\n", mismatch, (unsigned)longest);
    check(off > 0, "the capture has the sensors switched off");
    check(offZones == 0, "sensors off: all six zones are 7, never old ones");
    check(longest <= 500, "126 and 0E1 agree about on / off (at most 500 ms apart)");
    std::printf("failures: %d\n", failures);
    return failures == 0 ? 0 : 1;
}
