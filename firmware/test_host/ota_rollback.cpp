// Host test: going back to the previous program (lib/core/ota_rollback.h): the decision rules of
// POST /api/ota/rollback (shared by Wi-Fi and the USB cable) and the slot scan in steps for the main loop.
// Synthetic images.
//
// Run: bash tools/run_host_tests.sh (README.md, section on tests on recordings).
#include <cstdio>
#include <cstring>
#include <vector>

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

int main() {
    testDecide();
    testScan();
    std::printf("ota_rollback: %d checks, %d errors\n", checks, failures);
    return failures ? 1 : 0;
}
