// Host test: lines for the tablet app on USB (lib/core/tablet_lines.h): "#car", "#car2", "#key".
// The expected texts are the format of version 1.0.0 (firmware/centralka console_cmds.cpp) and the
// examples parsed by the app (android/centralka UsbCarLink.kt, tests CarLineTest / Car2LineTest).
//
// Run: bash tools/run_host_tests.sh (README.md, section on tests on recordings).
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#include "tablet_lines.h"
#include "usb_line.h"
#include "watch_stream.h"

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
    char line[tablet::CAR2_LINE_MAX];

    std::printf("== #car ==\n");
    tablet::CarLine c;
    tablet::formatCarLine(c, line, sizeof(line));
    checkLine(line, "#car ign=0 acc=0 rev=0 ill=0 doors=-1 vbat=- temp=- park=- s260=- pre=0\n", "nothing known");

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
    checkLine(line, "#car ign=1 acc=1 rev=0 ill=1 doors=64 vbat=13.90 temp=6.0 park=7,7,7,7,3,7 s260=A41C8FBBC55000 pre=0\n",
              "all fields");

    c.doors = 0; c.tempC = -12.5f;
    c.s260Len = 0;                                         // frame seen with length 0: "-"
    tablet::formatCarLine(c, line, sizeof(line));
    checkLine(line, "#car ign=1 acc=1 rev=0 ill=1 doors=0 vbat=13.90 temp=-12.5 park=7,7,7,7,3,7 s260=- pre=0\n",
              "doors closed, negative temperature, empty 260");

    const uint8_t long260[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    c.s260 = long260; c.s260Len = 200;                     // the length is not trusted: cut to 8
    tablet::formatCarLine(c, line, sizeof(line));
    check(std::strstr(line, " s260=0102030405060708 pre=0\n") != nullptr, "260 with length 200 cut to 8 bytes");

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
                                          "00000040", "20", "-", "-", "-", "-"};
    tablet::formatCar2Line(v, line, sizeof(line));
    checkLine(line,
              "#car2 t0=0012AB34CD56EF00 t1=- t2=- air=0800001E1E40 p126=00B000 l227=40001100 e3E1=00000040 h2AD=20 "
              "v1E8=- v2A7=- v267=- v0B6=-\n",
              "example from Car2LineTest (v0B6 last)");
    const char* v2[tablet::CAR2_FIELDS] = {"-", "-", "-", "-", "-", "-", "-", "-", "-", "-", "-", "199E00000006C2D0"};
    tablet::formatCar2Line(v2, line, sizeof(line));
    checkLine(line, "#car2 t0=- t1=- t2=- air=- p126=- l227=- e3E1=- h2AD=- v1E8=- v2A7=- v267=- v0B6=199E00000006C2D0\n",
              "v0B6 with a frame from the capture can_20261110_190421.log");
    const char* full = "0011223344556677";
    const char* w[tablet::CAR2_FIELDS];
    for (size_t i = 0; i < tablet::CAR2_FIELDS; i++) w[i] = full;
    n = tablet::formatCar2Line(w, line, sizeof(line));
    std::printf("  longest line: %d characters\n", n);
    check(n == 263 && line[n - 1] == '\n', "longest #car2: 263 bytes with the line end");
    check((size_t)n < tablet::CAR2_LINE_MAX && (size_t)n <= watchstream::LINE_BYTES_MAX,
          "longest #car2 fits CAR2_LINE_MAX and the watch ring line limit (USB: conUsbWrite, no printf buffer)");

    std::printf("== #key ==\n");
    tablet::formatKeyLine(0x14, 1, line, sizeof(line));
    checkLine(line, "#key 14 1\n", "pressed");
    tablet::formatKeyLine(0x9E, 0, line, sizeof(line));
    checkLine(line, "#key 9E 0\n", "released");
    tablet::formatKeyLine(0x05, 2, line, sizeof(line));
    checkLine(line, "#key 05 2\n", "held");

    std::printf("== car watch check ==\n");
    check(!tablet::carCheckDue(1010, 1000, 0, 0), "10 ms after the check, reverse unchanged: wait");
    check(tablet::carCheckDue(1050, 1000, 0, 0), "50 ms after the check: check");
    check(tablet::carCheckDue(1001, 1000, 1, 0), "reverse engaged 1 ms after the check: at once");
    check(tablet::carCheckDue(1001, 1000, 0, 1), "reverse released 1 ms after the check: at once");
    check(!tablet::carCheckDue(1002, 1001, 1, 1), "right after the immediate check: wait again");
    check(!tablet::carCheckDue(20, 0xFFFFFFF0u, 0, 0), "millis() wrap: 36 ms counted, wait");
    check(tablet::carCheckDue(40, 0xFFFFFFF0u, 0, 0), "millis() wrap: 56 ms counted, check");

    std::printf("== car watch step ==\n");
    {
        tablet::CarWatchState st;
        st.checkMs = 1000; st.car2Ms = 1000; st.rev = 0;
        tablet::CarWatchStep r = tablet::carWatchStep(1010, 0, st);
        check(!r.checkCar && !r.sendCar2 && st.checkMs == 1000, "10 ms, no change: nothing, state kept");
        r = tablet::carWatchStep(1050, 0, st);
        check(r.checkCar && !r.sendCar2 && st.checkMs == 1050, "50 ms: #car check, #car2 not yet due");
        r = tablet::carWatchStep(2000, 1, st);
        check(r.checkCar && !r.sendCar2 && st.rev == 1 && st.car2Ms == 1000,
              "reverse change with #car2 due: #car only, #car2 time kept");
        r = tablet::carWatchStep(2001, 1, st);
        check(!r.checkCar && !r.sendCar2, "1 ms after the reverse check: wait");
        r = tablet::carWatchStep(2050, 1, st);
        check(r.checkCar && r.sendCar2 && st.car2Ms == 2050, "next check: the skipped #car2 goes out");
        r = tablet::carWatchStep(2051, 0, st);
        check(r.checkCar && !r.sendCar2 && st.rev == 0, "reverse released: #car at once");
        tablet::CarWatchState w;
        w.checkMs = 0xFFFFFFF0u; w.car2Ms = 0xFFFFFC00u; w.rev = 0;
        r = tablet::carWatchStep(40, 0, w);
        check(r.checkCar && r.sendCar2, "millis() wrap: 56 ms check, 1040 ms #car2");
    }

    std::printf("== watch route (USB and Wi-Fi consumers) ==\n");
    {
        uint32_t seen = 0;
        tablet::WatchRoute r = tablet::watchRoute(false, false, 5, seen);
        check(!r.run && !r.usb && !r.wifiKeys && !r.firstLines && seen == 0,
              "no consumer: nothing runs, the new client is not marked served");
        r = tablet::watchRoute(true, false, 5, seen);
        check(r.run && r.usb && !r.wifiKeys && !r.firstLines && !r.wifiPeriodic && seen == 0,
              "USB only: USB lines, nothing to Wi-Fi");
        r = tablet::watchRoute(false, true, 5, seen);
        check(r.run && !r.usb && r.wifiKeys && r.firstLines && r.seedCarLast && !r.wifiPeriodic && seen == 5,
              "new Wi-Fi client, USB off: first lines, no periodic lines in this pass, #car seeded");
        r = tablet::watchRoute(false, true, 5, seen);
        check(r.run && !r.usb && r.wifiKeys && !r.firstLines && r.wifiPeriodic, "next pass: periodic lines to Wi-Fi");
        r = tablet::watchRoute(true, true, 6, seen);
        check(r.run && r.usb && r.wifiKeys && r.firstLines && !r.seedCarLast && !r.wifiPeriodic && seen == 6,
              "new Wi-Fi client, USB on: first lines, #car not seeded (USB never loses a changed line)");
        r = tablet::watchRoute(true, true, 6, seen);
        check(r.usb && r.wifiKeys && !r.firstLines && r.wifiPeriodic, "both consumers: every line to both");
        for (int w = 0; w < 2; w++) {
            uint32_t s2 = 0;
            const tablet::WatchRoute u = tablet::watchRoute(true, w == 1, 1, s2);
            check(u.run && u.usb, "USB output does not depend on Wi-Fi");
        }
        uint32_t wrap = 0xFFFFFFFFu;
        r = tablet::watchRoute(false, true, 0, wrap);
        check(r.firstLines && wrap == 0, "client counter wrap: still a new client");
    }

    // Whole USB lines: a transmit buffer drained slowly, long texts between the lines (cut by the port), and the
    // Host reading or not (UsbDrainWatch): 1024 B buffer, app closed while the tablet stays the USB host.
    {
        UsbDrainWatch w;
        bool ok = true;
        for (uint32_t t = 0; t < 5000; t++) ok = ok && w.poll(1024, t);
        check(ok, "drain watch: empty buffer = the host reads (also when nothing is sent)");
        ok = true;
        for (uint32_t t = 5000; t < 8000; t++) ok = ok && w.poll(t % 100 < 50 ? 900 : 760 + (int)(t % 50), t);
        check(ok, "drain watch: lines leave the buffer = the host reads");
        for (uint32_t t = 8000; t < 8290; t++) w.poll(700, t);
        check(w.reading() == true, "drain watch: a pause below 300 ms is not a stop");
        for (uint32_t t = 8290; t < 9000; t++) w.poll(700, t);
        check(!w.reading(), "drain watch: nothing leaves for 300 ms = nobody reads, no line is queued");
        w.poll(0, 9000);
        check(!w.poll(700, 9000), "drain watch: a single 0 (buffer lock busy) is not taken for progress");
        check(w.poll(764, 9001), "drain watch: the host takes a packet = reads again at once");
        UsbDrainWatch z;
        z.poll(1024, 0xFFFFFF00u);
        z.poll(500, 0xFFFFFF10u);
        check(z.poll(500, 0x00000010u) && !z.poll(500, 0x00000100u), "drain watch: through the wrap of the counter");
    }

    // "#car" / "#key" lines through UsbLineTrack as in src/console.cpp conUsbLine.
    {
        const size_t CAP = 300;
        std::string buf, host;
        UsbLineTrack track;
        auto write = [&](const std::string& s) {           // the port accepts what fits, the rest is lost
            const size_t n = std::min(s.size(), CAP - buf.size());
            buf += s.substr(0, n);
            track.wrote(s.data(), n);
        };
        unsigned sent = 0, dropped = 0;
        for (int i = 0; i < 2000; i++) {
            if (i % 3 == 0) write("#api 7 200 1/4 " + std::string((size_t)(i % 170), 'A') + "\r\n");
            const std::string line = i % 2 ? "#key 14 1\n" : "#car ign=1 acc=1 rev=1 ill=0 doors=0 vbat=14.1 temp=11.0 park=- s260=-\n";
            if (track.fits((int)(CAP - buf.size()), line.size())) {
                if (track.midLine()) write("\n");
                write(line);
                sent++;
            } else {
                dropped++;
            }
            const size_t out = std::min<size_t>(buf.size(), (size_t)(i * 7 % 90));
            host += buf.substr(0, out);
            buf.erase(0, out);
        }
        host += buf;
        unsigned whole = 0, broken = 0;
        size_t from = 0;
        while (from < host.size()) {
            size_t to = host.find('\n', from);
            if (to == std::string::npos) to = host.size();
            const std::string l = host.substr(from, to - from);
            if (l == "#key 14 1" || l == "#car ign=1 acc=1 rev=1 ill=0 doors=0 vbat=14.1 temp=11.0 park=- s260=-") whole++;
            else if (l.find("#car") != std::string::npos || l.find("#key") != std::string::npos) broken++;
            from = to + 1;
        }
        check(sent > 100 && dropped > 100 && whole == sent && broken == 0,
              "busy USB port: every #car / #key line arrives whole or not at all, none glued to a cut line");
        UsbLineTrack t;
        check(t.fits(10, 10) && !t.fits(9, 10) && !t.fits(0, 0) && !t.fits(-1, 1), "room: exactly the line length is enough");
        t.wrote("abc", 3);
        check(t.midLine() && !t.fits(10, 10) && t.fits(11, 10), "after a cut line: one more byte for the line end");
        t.wrote("\r\n", 0);
        check(t.midLine(), "a line end the port did not accept does not count");
        t.wrote("\r\n", 2);
        check(!t.midLine(), "an accepted line end does");
    }

    std::printf("failures: %d\n", failures);
    return failures == 0 ? 0 : 1;
}
