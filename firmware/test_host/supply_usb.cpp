// Host test: lowest supply voltage for "stat" (lib/core/supply_min.h) and the return of the USB host that
// repeats the start banner (lib/core/usb_host_watch.h). Synthetic values, no capture.
//
// Run: bash tools/run_host_tests.sh (README.md, section on tests on recordings).
#include <cstdio>

#include "supply_min.h"
#include "usb_host_watch.h"

static int failures = 0;
static int checks = 0;

static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "OK  " : "FAIL", what);
    checks++;
    if (!ok) failures++;
}

static bool near(float a, float b) { return a - b < 0.001f && b - a < 0.001f; }

int main() {
    const float VALID = 6.0f;
    std::printf("--- supply minimum ---\n");
    {
        SupplyMin m;
        m.sample(1.2f, VALID);
        m.sample(0.5f, VALID);
        check(!m.have(), "USB power only (divider noise below 6 V): no minimum");
        for (int i = 0; i < 3; i++) m.sample(13.9f, VALID);
        check(!m.have(), "3 samples: the mean of 4 is not full yet");
        m.sample(13.9f, VALID);
        check(m.have() && near(m.min(), 13.9f), "4 samples of 13.9 V: min 13.90");
        m.sample(9.0f, VALID);                         // one bad reading
        check(near(m.min(), (13.9f * 3 + 9.0f) / 4), "one 9.0 V reading among 13.9 V: only a quarter of it counts");
        SupplyMin c;
        const float crank[] = {13.9f, 13.9f, 13.9f, 13.9f, 10.2f, 9.8f, 9.6f, 9.9f, 10.5f, 12.8f, 14.4f, 14.4f, 14.4f, 14.4f};
        for (float v : crank) c.sample(v, VALID);
        char line[96];
        std::snprintf(line, sizeof(line), "cranking dip 9.6-10.2 V for 200 ms: min %.2f V, kept after the engine runs", c.min());
        check(near(c.min(), (10.2f + 9.8f + 9.6f + 9.9f) / 4), line);
        c.sample(0.4f, VALID);
        c.sample(14.4f, VALID);
        check(near(c.min(), (10.2f + 9.8f + 9.6f + 9.9f) / 4), "12 V gone for a moment: the mean starts again, no false minimum");
    }
    std::printf("--- shown voltage (mean of 16 samples) ---\n");
    {
        SupplyMin m;
        m.sample(0.3f, VALID);
        check(!m.haveMean(), "USB power only: no shown voltage");
        // noisy single readings around 12.00 V (+-0.16 V, as seen on board v2)
        for (int i = 0; i < 15; i++) m.sample(i % 2 ? 12.16f : 11.84f, VALID);
        check(!m.haveMean(), "15 samples: the mean of 16 is not full yet");
        m.sample(12.16f, VALID);
        check(m.haveMean() && near(m.mean(), 12.0f), "16 noisy samples +-0.16 V: shown 12.00 V");
        for (int i = 0; i < 16; i++) m.sample(13.5f, VALID);
        check(near(m.mean(), 13.5f), "after 16 new samples only the new voltage counts");
        m.sample(14.3f, VALID);
        check(near(m.mean(), (13.5f * 15 + 14.3f) / 16), "sliding window: one new sample is 1/16 of the mean");
        m.sample(0.4f, VALID);
        check(!m.haveMean(), "12 V gone: no shown voltage until 16 new samples");
        for (int i = 0; i < 16; i++) m.sample(12.5f, VALID);
        check(m.haveMean() && near(m.mean(), 12.5f), "12 V back: the mean starts from the new samples only");
    }
    std::printf("--- USB host return ---\n");
    {
        UsbHostWatch w;
        uint32_t t = 0;
        int fired = 0;
        for (; t < 3000; t += 10) fired += w.update(true, t);
        check(fired == 0, "host present from power-on: no repeat");
        for (int i = 0; i < 5; i++) {                  // flapping for 20 ms several times
            fired += w.update(false, t); t += 10;
            fired += w.update(false, t); t += 10;
            fired += w.update(true, t); t += 600;
            fired += w.update(true, t); t += 10;
        }
        check(fired == 0, "short gaps of 20 ms (known flapping of the signal): no repeat");
        const uint32_t gone = t;
        for (; t < gone + 30000; t += 10) fired += w.update(false, t);
        const uint32_t back = t;
        uint32_t firedAt = 0;
        for (; t < back + 2000; t += 10) {
            if (w.update(true, t)) { fired++; firedAt = t; }
        }
        char line[96];
        std::snprintf(line, sizeof(line), "host away 30 s, then back: one repeat, %lu ms after it came back",
                      (unsigned long)(firedAt - back));
        check(fired == 1 && firedAt - back >= UsbHostWatch::PRESENT_MS && firedAt - back < UsbHostWatch::PRESENT_MS + 20, line);
        const uint32_t g2 = t;
        for (; t < g2 + 1500; t += 10) w.update(false, t);
        fired = 0;
        for (int i = 0; i < 30; i++, t += 10) fired += w.update(true, t);   // back for 300 ms only
        for (int i = 0; i < 10; i++, t += 10) fired += w.update(false, t);
        for (int i = 0; i < 100; i++, t += 10) fired += w.update(true, t);
        check(fired == 1, "away 1.5 s, back with a short drop: still one repeat");
        uint32_t wrap = 0xFFFFFF00UL;
        UsbHostWatch x;
        x.update(true, wrap);
        for (int i = 0; i < 150; i++) { wrap += 10; x.update(false, wrap); }
        int f = 0;
        for (int i = 0; i < 60; i++) { wrap += 10; f += x.update(true, wrap); }
        check(f == 1, "across the millis() wrap: one repeat");
    }
    std::printf("supply_usb: %d checks, %d errors\n", checks, failures);
    return failures ? 1 : 0;
}
