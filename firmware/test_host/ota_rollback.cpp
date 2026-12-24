// Host test: going back to the previous program (lib/core/ota_rollback.h): the decision rules of
// POST /api/ota/rollback (shared by Wi-Fi and the USB cable) and the slot scan in steps for the main loop.
// Synthetic images.
//
// Run: bash tools/run_host_tests.sh (README.md, section on tests on recordings).
#include <cstdio>
#include <cstring>
#include <vector>

#include "ota_confirm.h"
#include "ota_rollback.h"

static int failures = 0;
static int checks = 0;

static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "OK  " : "FAIL", what);
    checks++;
    if (!ok) failures++;
}

static FwIdent makeIdent(const char* version, uint8_t mode, uint8_t net, uint8_t canTx) {
    FwIdent id;
    std::memset(&id, 0, sizeof(id));
    std::memcpy(id.magic, FW_IDENT_MAGIC, sizeof(id.magic));
    std::strncpy(id.product, "test", sizeof(id.product) - 1);
    std::strncpy(id.version, version, sizeof(id.version) - 1);
    std::strncpy(id.build, "test build", sizeof(id.build) - 1);
    id.mode = mode;
    id.net = net;
    id.canTx = canTx;
    return id;
}

// Allowed baseline: parked, previous program of this project in the other slot, same mode, with the panel.
static rollback::Inputs base() {
    rollback::Inputs in;
    in.haveSnapshot = true;
    in.canRollback = true;
    in.otherImage = true;
    in.otherBootable = true;
    in.otherScanned = true;
    in.otherKnown = true;
    in.otherNet = 1;
    in.otherMode = 1;
    in.otherCanTx = 1;
    in.peerAp = true;
    return in;
}

static bool is(const rollback::Decision& d, uint16_t code, const char* err) {
    return d.code == code && std::strcmp(d.err, err) == 0;
}

static void testDecide() {
    std::printf("--- decision (same order as over Wi-Fi) ---\n");
    const FwIdent run = makeIdent("2.0.1", 1, 1, 1);
    rollback::Inputs in = base();
    rollback::Decision d = rollback::decide(in, run);
    check(d.code == 0 && !d.modeMark, "parked, previous program of the same mode: allowed, no mode marker");

    in = base(); in.haveSnapshot = false;
    check(is(rollback::decide(in, run), 503, "not_ready"), "no state snapshot: 503 not_ready");
    in = base(); in.carBusy = true;
    check(is(rollback::decide(in, run), 409, "car_busy"), "reverse / sensors: 409 car_busy");
    in = base(); in.carBusy = true; in.haveSnapshot = false;
    check(is(rollback::decide(in, run), 503, "not_ready"), "not_ready checked before car_busy");
    in = base(); in.restartPending = true;
    check(is(rollback::decide(in, run), 409, "restart_pending"), "restart scheduled: 409 restart_pending");
    in = base(); in.canRollback = false;
    check(is(rollback::decide(in, run), 409, "no_rollback"), "nothing to go back to: 409 no_rollback");
    in = base(); in.otherScanned = false; in.otherKnown = false;
    check(is(rollback::decide(in, run), 503, "busy"), "image in the other slot not scanned yet: 503 busy");
    in.canRollback = false;                  // what otaGetStatusQuick reports before the first scan
    check(is(rollback::decide(in, run), 503, "busy"), "first request over USB, slot not scanned: busy, not no_rollback");
    in.otherBootable = false;
    check(is(rollback::decide(in, run), 409, "no_rollback"), "slot overwritten or rejected image: no_rollback at once");
    in.canRollback = true; in.runningPending = true;
    check(is(rollback::decide(in, run), 503, "busy"), "... with the running program pending: 503 busy as before");
    in = base(); in.canRollback = false; in.otherImage = false; in.otherBootable = false; in.otherScanned = false;
    check(is(rollback::decide(in, run), 409, "no_rollback"), "empty slot: 409 no_rollback without waiting for a scan");
    in = base(); in.otherNet = 0;
    check(is(rollback::decide(in, run), 409, "no_net"), "previous image without the panel: 409 no_net");
    in.force = true;
    check(rollback::decide(in, run).code == 0, "... with force=1: allowed");
    in = base(); in.otherNet = 0; in.runningPending = true;
    check(rollback::decide(in, run).code == 0, "running program pending: no_net does not apply (rejecting it)");

    in = base(); in.otherMode = 0;
    check(is(rollback::decide(in, run), 409, "mode_change"), "other operating mode: 409 mode_change");
    in.modeOk = true;
    d = rollback::decide(in, run);
    check(d.code == 0 && d.modeMark, "... with mode=1: allowed, mode marker written");
    in.peerAp = false;
    check(is(rollback::decide(in, run), 403, "ap_only"), "... from the home network: 403 ap_only");
    in = base(); in.otherCanTx = 0; in.modeOk = true;
    d = rollback::decide(in, run);
    check(d.code == 0 && d.modeMark, "other CAN transmit capability counts as a mode change (mode=1, marker)");
    in = base(); in.otherCanTx = 0; in.modeOk = true; in.runningPending = true;
    d = rollback::decide(in, run);
    check(d.code == 0 && !d.modeMark, "pending program rejected: no mode marker");
    in = base(); in.otherKnown = false; in.otherMode = 0; in.otherNet = 0;
    check(rollback::decide(in, run).code == 0, "image without the marker (scanned): marker bytes not used");
}

// ---------- slot scan ----------

static std::vector<uint8_t> makeSlot(size_t size, long markerAt, const FwIdent& id) {
    std::vector<uint8_t> s(size);
    uint32_t x = 777;
    for (size_t i = 0; i < size; i++) {
        x = x * 1103515245u + 12345u;
        s[i] = (uint8_t)(x >> 16);
        if (s[i] == 0x7F) s[i] = 0x7E;      // no stray pattern start
    }
    if (markerAt >= 0) std::memcpy(&s[(size_t)markerAt], &id, sizeof(id));
    return s;
}

struct Reader {
    const std::vector<uint8_t>* slot;
    int calls = 0;
    long failAt = -1;                         // offset whose read fails
    bool operator()(uint32_t off, uint8_t* buf, size_t n) {
        calls++;
        if (failAt >= 0 && (long)off == failAt) return false;
        std::memcpy(buf, slot->data() + off, n);
        return true;
    }
};

static int runScan(SlotScan& sc, Reader& r, uint8_t* buf, size_t cap) {
    int steps = 0;
    while (sc.state() == SlotScan::State::RUNNING && steps < 100000) {
        sc.step([&](uint32_t o, uint8_t* b, size_t n) { return r(o, b, n); }, buf, cap);
        steps++;
    }
    return steps;
}

static void testScan() {
    std::printf("--- slot scan in steps ---\n");
    const FwIdent id = makeIdent("2.0.0", 1, 1, 1);
    uint8_t buf[4096];
    {
        std::vector<uint8_t> slot = makeSlot(64 * 1024, 4096 * 3 - 20, id);   // marker across a chunk border
        Reader r{&slot};
        SlotScan sc(FW_IDENT_MAGIC);
        check(sc.state() == SlotScan::State::IDLE, "before start: IDLE");
        sc.start((uint32_t)slot.size());
        int steps = runScan(sc, r, buf, sizeof(buf));
        check(sc.state() == SlotScan::State::DONE && sc.found(), "marker across two chunks: found");
        check(steps == 4 && r.calls == 4, "stops at the chunk with the end of the marker (4 reads of 4096 B, not 16)");
        check(std::strcmp(sc.ident().version, "2.0.0") == 0 && sc.ident().net == 1, "marker fields read");
    }
    {
        std::vector<uint8_t> slot = makeSlot(10000, -1, id);   // size not a multiple of the chunk
        Reader r{&slot};
        SlotScan sc(FW_IDENT_MAGIC);
        sc.start((uint32_t)slot.size());
        int steps = runScan(sc, r, buf, sizeof(buf));
        check(sc.state() == SlotScan::State::DONE && !sc.found() && sc.offset() == 10000 && steps == 3,
              "no marker: whole slot read (4096 + 4096 + 1808 B), DONE without marker");
    }
    {
        std::vector<uint8_t> slot = makeSlot(32 * 1024, 20000, id);
        Reader r{&slot};
        r.failAt = 8192;
        SlotScan sc(FW_IDENT_MAGIC);
        sc.start((uint32_t)slot.size());
        runScan(sc, r, buf, sizeof(buf));
        check(sc.state() == SlotScan::State::FAILED && !sc.found(), "read error: FAILED, no marker");
        r.failAt = -1;
        r.calls = 0;
        sc.start((uint32_t)slot.size());
        runScan(sc, r, buf, sizeof(buf));
        check(sc.state() == SlotScan::State::DONE && sc.found() && r.calls == 5, "start again after a failure: found");
    }
    {
        std::vector<uint8_t> slot = makeSlot(16 * 1024, 100, id);
        Reader r{&slot};
        SlotScan sc(FW_IDENT_MAGIC);
        sc.start((uint32_t)slot.size());
        sc.cancel();
        sc.step([&](uint32_t o, uint8_t* b, size_t n) { return r(o, b, n); }, buf, sizeof(buf));
        check(sc.state() == SlotScan::State::IDLE && r.calls == 0, "cancelled: step reads nothing");
        sc.start(0);
        check(sc.state() == SlotScan::State::DONE && !sc.found(), "empty slot (size 0): DONE at once");
    }
}

// A small foreign image written over a longer program of this project: the marker behind it must not be found.
static void testImageLength() {
    std::printf("--- length of the image in a slot ---\n");
    auto image = [](std::vector<uint32_t> segs, bool sha) {
        std::vector<uint8_t> v(24, 0);
        v[0] = 0xE9; v[1] = (uint8_t)segs.size(); v[23] = sha ? 1 : 0;
        for (uint32_t n : segs) {
            v.insert(v.end(), {0, 0, 0, 0x3C, (uint8_t)n, (uint8_t)(n >> 8), (uint8_t)(n >> 16), (uint8_t)(n >> 24)});
            v.insert(v.end(), n, 0x11);
        }
        v.push_back(0);
        while (v.size() % 16) v.push_back(0);
        if (sha) v.insert(v.end(), 32, 0x22);
        return v;
    };
    auto length = [](const std::vector<uint8_t>& s) {
        return espImageLength([&](uint32_t o, uint8_t* b, size_t n) {
            if (o + n > s.size()) return false;
            std::memcpy(b, s.data() + o, n);
            return true;
        }, (uint32_t)s.size());
    };
    bool all = true;
    for (uint32_t n = 100; n < 140; n++)
        for (int sha = 0; sha < 2; sha++) {
            std::vector<uint8_t> v = image({n, 4000}, sha == 1);
            const uint32_t want = (uint32_t)v.size();
            v.resize(16384, 0xFF);
            all = all && length(v) == want;
        }
    check(all, "length = headers, segments, checksum block and SHA-256, every alignment");

    const FwIdent id = makeIdent("2.0.0", 1, 1, 1);
    std::vector<uint8_t> slot = makeSlot(64 * 1024, 40000, id);        // the older, longer program with its marker
    std::vector<uint8_t> small = image({3000, 8000}, true);
    std::memcpy(slot.data(), small.data(), small.size());
    Reader r{&slot};
    uint8_t buf[4096];
    SlotScan sc(FW_IDENT_MAGIC);
    sc.start((uint32_t)slot.size());
    runScan(sc, r, buf, sizeof(buf));
    check(sc.found(), "whole slot: the old marker behind the foreign image is found (the defect)");
    sc.start(length(slot));
    runScan(sc, r, buf, sizeof(buf));
    check(sc.state() == SlotScan::State::DONE && !sc.found(), "up to the end of the image: no marker, no way back to a foreign program");

    std::vector<uint8_t> bad = image({3000}, false);
    bad[28] = 0xFF; bad[31] = 0x7F;                                    // segment longer than the slot
    check(length(bad) == 0 && length(std::vector<uint8_t>(5000, 0xFF)) == 0 && length(std::vector<uint8_t>(10, 0xE9)) == 0,
          "broken headers, an erased slot, a slot too small: 0");
}

// Confirmation of a freshly uploaded program (lib/core/ota_confirm.h), with the limits of src/net/ota.h.
static void testConfirm() {
    using namespace otaconfirm;
    std::printf("--- confirmation of a new program ---\n");
    const uint32_t AFTER = 20000, TIMEOUT = 60000;

    // Runs the countdown every 10 ms for 'ms'; returns the first action other than WAIT and its time.
    struct Run { Action act; uint32_t at; };
    auto run = [&](uint32_t t0, uint32_t ms, bool net, bool busy, bool acc) {
        Countdown c(AFTER, TIMEOUT);
        c.start(t0);
        for (uint32_t t = 10; t <= ms; t += 10) {
            const Action a = c.poll(t0 + t, net, busy, acc);
            if (a != Action::WAIT) return Run{a, t};
        }
        return Run{Action::WAIT, ms};
    };
    Run r = run(1000, 300000, networkAccepted(true, true, false), false, false);
    check(r.act == Action::CONFIRM && r.at == AFTER, "network works: confirmed after 20 s");
    r = run(1000, 300000, networkAccepted(false, true, false), false, false);
    check(r.act == Action::ROLLBACK && r.at == TIMEOUT + 10, "network did not come up: back after 60 s");
    r = run(1000, 300000, networkAccepted(false, false, false), false, false);
    check(r.act == Action::CONFIRM && r.at == AFTER, "Wi-Fi switched off by the user: confirmed after 20 s");
    r = run(1000, 300000, networkAccepted(false, true, true), false, false);
    check(r.act == Action::CONFIRM && r.at == AFTER,
          "network held after crash restarts (repair over USB): confirmed after 20 s, never back");
    r = run(1000, 300000, false, false, true);
    check(r.act == Action::WAIT, "no network with ACC: no restart while driving");
    r = run(1000, 300000, true, true, false);
    check(r.act == Action::WAIT, "reverse or sensors: no flash write");
    r = run(0xFFFFFFFFu - 5000, 300000, true, false, false);
    check(r.act == Action::CONFIRM && r.at == AFTER, "millis() wraps during the countdown: still 20 s");
    {
        Countdown c(AFTER, TIMEOUT);
        c.start(0);
        uint32_t back = 0;
        for (uint32_t t = 10; t <= 300000 && back == 0; t += 10)
            if (c.poll(t, false, false, t <= 50000) == Action::ROLLBACK) back = t;
        check(back == 50000 + TIMEOUT + 10, "no network: 50 s with ACC do not count towards the 60 s");
    }

    check(atBoot(false, false, true) == Boot::NONE, "start of a confirmed program: nothing to decide");
    check(atBoot(true, false, true) == Boot::ROLLBACK, "drivers failed: back, also with the mode mark");
    check(atBoot(true, true, true) == Boot::CONFIRM, "mode mark: confirmed at once");
    check(atBoot(true, true, false) == Boot::COUNTDOWN, "no mark: countdown");
    check(markMatches("0123456789ABCDEF", "0123456789ABCDEF") && !markMatches("0123456789ABCDEF", "0123456789ABCDEE") &&
              !markMatches("", "") && !markMatches("0123", "0123") && !markMatches(nullptr, "0123456789ABCDEF"),
          "the stored mark counts only for the program with the same full hash");
}

int main() {
    testConfirm();
    testDecide();
    testScan();
    testImageLength();
    std::printf("ota_rollback: %d checks, %d errors\n", checks, failures);
    return failures ? 1 : 0;
}
