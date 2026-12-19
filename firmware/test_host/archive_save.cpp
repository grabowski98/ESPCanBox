// Host test: copy of the CAN archive on flash before sleep (lib/core/archive_save.h) with a fake flash.
// Without a capture: the save rule, the header (crc, magic), an empty archive, a short archive, an interrupted
// copy, a write error, a block overwritten during the copy. With a capture from the car: the archive is filled as
// in the main loop, copied to a small flash (the newest blocks only) and every copied record must equal the live
// archive's record.
//
// Run: bash tools/run_host_tests.sh (README.md, section on tests on recordings).
#include <cstdio>
#include <cstring>
#include <vector>

#include "archive_save.h"
#include "can_archive.h"
#include "candump.h"

using namespace canarch;

static int failures = 0;

static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "OK  " : "FAIL", what);
    if (!ok) failures++;
}

// NOR flash: erase sets 0xFF, a write can only clear bits (as the real chip), writes must be 16-byte multiples.
class FakeFlash : public Flash {
public:
    explicit FakeFlash(uint32_t n) : mem(n * BLOCK_SIZE, 0x00) {}
    uint32_t sectors() const override { return (uint32_t)(mem.size() / BLOCK_SIZE); }
    bool erase(uint32_t s) override {
        if (s >= sectors()) return false;
        std::memset(&mem[s * BLOCK_SIZE], 0xFF, BLOCK_SIZE);
        erases++;
        return true;
    }
    bool write(uint32_t s, const uint8_t* d, uint32_t len) override {
        if (s >= sectors() || len > BLOCK_SIZE || len % 16 != 0) return false;
        if (failAtWrite && writes + 1 == failAtWrite) return false;
        for (uint32_t i = 0; i < len; i++) mem[s * BLOCK_SIZE + i] &= d[i];
        writes++;
        return true;
    }
    bool read(uint32_t s, uint32_t off, uint8_t* out, uint32_t len) const override {
        if (s >= sectors() || off + len > BLOCK_SIZE) return false;
        std::memcpy(out, &mem[s * BLOCK_SIZE + off], len);
        return true;
    }
    std::vector<uint8_t> mem;
    uint32_t erases = 0, writes = 0, failAtWrite = 0;
};

static SaveInfo infoNow(uint32_t ms) {
    SaveInfo i;
    i.startMs = 500;
    i.savedMs = ms;
    i.firstFrameMs = 1000;
    i.lastFrameMs = ms - 1000;
    std::memcpy(i.version, "2.4.1", 5);
    return i;
}

// Runs the saver to the end; returns the number of steps.
static uint32_t runAll(Saver& s, const BlockSource& src, Flash& f) {
    std::vector<uint8_t> buf(BLOCK_SIZE);
    uint32_t steps = 0;
    while (s.state() == Saver::State::BUSY && steps < 100000) {
        s.step(src, f, buf.data());
        steps++;
    }
    return steps;
}

// Every block of the copy equals the live block with the same number (bytes up to 'used').
static bool sameBlocks(const BlockSource& live, const SavedSource& saved, uint32_t* compared) {
    std::vector<uint8_t> a(BLOCK_SIZE), b(BLOCK_SIZE);
    uint32_t n = 0;
    for (uint32_t s = saved.oldestSeq(); s != 0 && s <= saved.headSeq(); s++) {
        const uint32_t la = live.copyBlock(s, a.data());
        const uint32_t lb = saved.copyBlock(s, b.data());
        if (la == 0 || la != lb || std::memcmp(a.data(), b.data(), la) != 0) return false;
        n++;
    }
    if (compared) *compared = n;
    return true;
}

static void fill(Writer& w, uint32_t frames, uint32_t startMs) {
    for (uint32_t i = 0; i < frames; i++) {
        CanFrame f{};
        f.id = 0x100 + (i % 40);
        f.len = 8;
        for (int k = 0; k < 8; k++) f.data[k] = (uint8_t)(i * 7 + k);    // every frame a change
        w.onFrame(f, startMs + i);
    }
}

static int runSynthetic() {
    // save rule
    check(!shouldSave(false, 0, 600000), "rule: no frames = no copy");
    check(!shouldSave(true, 1000, 1000 + SAVE_MIN_BUS_MS - 1), "rule: bus active 1 ms under 2 min = no copy");
    check(shouldSave(true, 1000, 1000 + SAVE_MIN_BUS_MS), "rule: bus active 2 min = copy");
    check(shouldSave(true, 0xFFFFF000u, 0xFFFFF000u + SAVE_MIN_BUS_MS), "rule: across the millis() wrap");

    // header
    {
        uint8_t h[SAVE_HEADER_SIZE];
        SaveInfo in = infoNow(900000), out;
        in.count = 10;
        in.firstSeq = 33;
        check(encodeSaveHeader(in, h) == SAVE_HEADER_SIZE && decodeSaveHeader(h, out), "header: round trip");
        check(out.count == 10 && out.firstSeq == 33 && out.savedMs == 900000 && std::memcmp(out.version, "2.4.1", 6) == 0,
              "header: fields kept");
        h[20] ^= 1;
        check(!decodeSaveHeader(h, out), "header: one changed bit is rejected (crc)");
        uint8_t e[SAVE_HEADER_SIZE];
        std::memset(e, 0xFF, sizeof(e));
        check(!decodeSaveHeader(e, out), "header: erased flash is not a copy");
    }

    std::vector<uint8_t> mem(64 * BLOCK_SIZE);
    // empty flash, empty archive
    {
        FakeFlash f(16);
        SavedSource s;
        check(!s.open(f), "no copy on a new flash (zeros)");
        f.erase(0);
        check(!s.open(f), "no copy on an erased flash");
        Writer off;
        Saver sv;
        check(!sv.start(off, f, infoNow(1)), "archive off: nothing to copy");
        FakeFlash one(1);
        Writer w;
        w.begin(mem.data(), mem.size(), 0);
        check(!sv.start(w, one, infoNow(1)), "flash of one sector: nothing to copy");
    }
    // short archive: every block fits
    {
        Writer w;
        w.begin(mem.data(), mem.size(), 0);
        fill(w, 3000, 10);                       // about 12 bytes per record: 9 blocks
        FakeFlash f(32);
        Saver sv;
        check(sv.start(w, f, infoNow(200000)), "short archive: copy starts");
        const uint32_t steps = runAll(sv, w, f);
        check(sv.state() == Saver::State::DONE && steps == sv.total(), "short archive: done in count + 2 steps");
        SavedSource s;
        uint32_t n = 0;
        check(s.open(f) && s.oldestSeq() == w.oldestSeq() && s.headSeq() == w.headSeq(), "short archive: every block");
        check(sameBlocks(w, s, &n) && n == w.headSeq() - w.oldestSeq() + 1, "short archive: blocks equal the live ones");
        std::printf("      %u blocks, %u erases, %u writes\n", (unsigned)n, (unsigned)f.erases, (unsigned)f.writes);
    }
    // long archive, small flash: the newest blocks; then a second copy replaces the first
    {
        Writer w;
        w.begin(mem.data(), mem.size(), 0);
        fill(w, 30000, 10);                      // wraps the 64-block ring
        FakeFlash f(17);
        Saver sv;
        sv.start(w, f, infoNow(400000));
        runAll(sv, w, f);
        SavedSource s;
        check(s.open(f) && s.info().count == 16 && s.headSeq() == w.headSeq(), "small flash: the newest 16 blocks");
        check(sameBlocks(w, s, nullptr), "small flash: blocks equal the live ones");
        std::vector<uint8_t> out(BLOCK_SIZE);
        check(s.copyBlock(s.oldestSeq() - 1, out.data()) == 0 && s.copyBlock(s.headSeq() + 1, out.data()) == 0,
              "small flash: blocks outside the copy are not given");
        fill(w, 1000, 50000);
        sv.reset();
        sv.start(w, f, infoNow(500000));
        runAll(sv, w, f);
        check(s.open(f) && s.headSeq() == w.headSeq() && s.info().savedMs == 500000, "second copy replaces the first");
        // interrupted copy: the header is erased in the first step, so no half copy is offered
        sv.reset();
        sv.start(w, f, infoNow(600000));
        std::vector<uint8_t> buf(BLOCK_SIZE);
        sv.step(w, f, buf.data());
        sv.step(w, f, buf.data());
        sv.cancel();
        check(sv.state() == Saver::State::FAILED && !s.open(f), "interrupted copy: no copy offered");
        // write error
        FakeFlash g(17);
        g.failAtWrite = 5;
        sv.reset();
        sv.start(w, g, infoNow(700000));
        runAll(sv, w, g);
        check(sv.state() == Saver::State::FAILED && !s.open(g), "write error: copy failed, nothing offered");
        // a block overwritten while copying: its sector stays erased, the rest is readable
        FakeFlash h(17);
        sv.reset();
        sv.start(w, h, infoNow(800000));
        sv.step(w, h, buf.data());               // header erased
        sv.step(w, h, buf.data());               // first block copied
        fill(w, 30000, 60000);                   // the 64-block ring goes round: the planned blocks are gone
        runAll(sv, w, h);
        uint32_t missing = 0;
        check(sv.state() == Saver::State::DONE && s.open(h), "overwritten during the copy: copy still done");
        for (uint32_t q = s.oldestSeq(); q <= s.headSeq(); q++) missing += s.copyBlock(q, buf.data()) == 0;
        check(missing == 15 && s.copyBlock(s.oldestSeq(), buf.data()) != 0, "overwritten during the copy: those blocks missing");
    }
    return failures ? 1 : 0;
}

static int runCapture(const char* path) {
    FILE* fp = std::fopen(path, "r");
    if (!fp) {
        std::printf("FAIL  cannot open %s\n", path);
        return 1;
    }
    std::vector<uint8_t> mem(8u << 20);
    Writer w;
    w.begin(mem.data(), mem.size(), 0);
    char line[1024];
    double t0 = -1;
    uint32_t last = 0, first = 0, n = 0, received = 0;
    while (std::fgets(line, sizeof(line), fp)) {
        CanFrame f;
        double ts;
        if (!parseCandumpLine(line, f, &ts) || ts < 0) continue;
        if (t0 < 0) t0 = ts;
        const uint32_t ms = (uint32_t)((ts - t0) * 1000.0 + 0.5);
        if (w.snapshotDue(ms)) w.poll(ms, received, 0);
        w.onFrame(f, ms);
        received++;
        if (n++ == 0) first = ms;
        last = ms;
    }
    std::fclose(fp);
    std::printf("      %u frames, %u s, %u blocks in the archive\n", (unsigned)n, (unsigned)(last / 1000),
                (unsigned)(w.headSeq() - w.oldestSeq() + 1));
    check(shouldSave(n > 0, first, last) == (last - first >= SAVE_MIN_BUS_MS), "rule follows the bus time");
    FakeFlash f(384);                            // the device partition: 1.5 MB = 384 sectors
    Saver sv;
    check(sv.start(w, f, infoNow(last + 1)), "copy starts");
    runAll(sv, w, f);
    SavedSource s;
    uint32_t blocks = 0;
    check(sv.state() == Saver::State::DONE && s.open(f), "copy done");
    check(sameBlocks(w, s, &blocks), "every copied block equals the live one");
    // records of the copy: the same as the live archive from the copy's first block on
    std::vector<uint8_t> a(BLOCK_SIZE);
    uint32_t recs = 0;
    for (uint32_t q = s.oldestSeq(); q <= s.headSeq(); q++) {
        BlockReader rd;
        const uint32_t len = s.copyBlock(q, a.data());
        if (len && rd.begin(a.data(), len)) {
            Record r;
            while (rd.next(r)) recs++;
        }
    }
    std::printf("      copy: %u blocks, %u records\n", (unsigned)blocks, (unsigned)recs);
    check(recs > 0, "the copy has records");
    return failures ? 1 : 0;
}

int main(int argc, char** argv) {
    const int rc = argc > 1 ? runCapture(argv[1]) : runSynthetic();
    std::printf("%s (%d failed)\n", rc ? "FAIL" : "OK", failures);
    return rc;
}
