// Host test: CAN archive (lib/core/can_archive.h). With a capture from the car: every change of a value is in
// the archive with its exact time (nothing lost, nothing invented), the snapshots, the size per hour. Without a
// capture: ring wrap-around, copies of overwritten blocks, long pauses, a damaged block, a full ID table and
// the text lines (VIN masking).
//
// Run: bash tools/run_host_tests.sh (README.md, section on tests on recordings).
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

#include "can_archive.h"
#include "candump.h"

using namespace canarch;

static int failures = 0;

static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "OK  " : "FAIL", what);
    if (!ok) failures++;
}

struct Frame {
    uint32_t ms;
    CanFrame f;
};

// All records from the oldest block to the newest, in order. 'gaps' = blocks that could not be copied.
static std::vector<Record> readAll(const Writer& w, uint32_t* gaps = nullptr) {
    std::vector<Record> out;
    std::vector<uint8_t> buf(BLOCK_SIZE);
    uint32_t g = 0;
    for (uint32_t s = w.oldestSeq(); s != 0 && s <= w.headSeq(); s++) {
        const uint32_t n = w.copyBlock(s, buf.data());
        BlockReader rd;
        if (n == 0 || !rd.begin(buf.data(), n)) {
            g++;
            continue;
        }
        Record r;
        while (rd.next(r)) out.push_back(r);
    }
    if (gaps) *gaps = g;
    return out;
}

static bool sameData(const Record& r, const CanFrame& f) {
    return r.len == f.len && std::memcmp(r.data, f.data, f.len) == 0;
}

// ---------- with a capture ----------
static int runCapture(const char* path) {
    std::vector<Frame> frames;
    FILE* fp = std::fopen(path, "r");
    if (!fp) {
        std::printf("FAIL  cannot open %s\n", path);
        return 1;
    }
    char line[1024];
    while (std::fgets(line, sizeof(line), fp)) {
        Frame fr;
        double ts;
        if (parseCandumpLine(line, fr.f, &ts) && ts >= 0) {
            fr.ms = (uint32_t)(ts * 1000.0 + 0.5);
            frames.push_back(fr);
        }
    }
    std::fclose(fp);
    if (frames.empty()) {
        std::printf("FAIL  no frames\n");
        return 1;
    }
    // Times relative to the first frame (the device clock starts at 0 too).
    const uint32_t t0 = frames.front().ms;
    for (Frame& fr : frames) fr.ms -= t0;

    std::vector<uint8_t> mem(16u << 20);         // 16 MB: no wrap-around for these captures
    Writer w;
    check(w.begin(mem.data(), mem.size(), 0), "writer on");
    // Expected changes: per ID the frames whose data differ from the previous frame of the ID.
    std::vector<Frame> changes;
    std::map<uint16_t, CanFrame> last;
    uint32_t received = 0;
    size_t next = 0;
    const uint32_t end = frames.back().ms;
    for (uint32_t ms = 0; ms <= end; ms++) {     // main loop order: frames of this millisecond, then poll
        while (next < frames.size() && frames[next].ms <= ms) {
            const Frame& fr = frames[next++];
            received++;
            auto it = last.find((uint16_t)fr.f.id);
            if (it == last.end() || it->second.len != fr.f.len ||
                std::memcmp(it->second.data, fr.f.data, fr.f.len) != 0)
                changes.push_back({ms, fr.f});
            last[(uint16_t)fr.f.id] = fr.f;
            w.onFrame(fr.f, ms);
        }
        w.poll(ms, received, 0);
    }
    uint32_t gaps = 0;
    const std::vector<Record> recs = readAll(w, &gaps);
    check(gaps == 0, "every block copied and valid");

    std::vector<Record> got;
    size_t snaps = 0, repeats = 0;
    bool countersOk = true;
    uint32_t lastCounter = 0;
    for (const Record& r : recs) {
        if (r.len == LEN_SPECIAL) {
            snaps++;
            countersOk = countersOk && r.id == TYPE_COUNTERS && counterReceived(r) >= lastCounter &&
                         counterLost(r) == 0;
            lastCounter = counterReceived(r);
        } else if (r.repeat) {
            repeats++;
        } else {
            got.push_back(r);
        }
    }
    bool same = got.size() == changes.size();
    size_t firstBad = 0;
    for (size_t i = 0; same && i < got.size(); i++) {
        const bool ok = got[i].ms == changes[i].ms && got[i].id == changes[i].f.id && sameData(got[i], changes[i].f);
        if (!ok) {
            same = false;
            firstBad = i;
        }
    }
    if (!same) std::printf("      first difference at change %zu of %zu (archive has %zu)\n", firstBad,
                           changes.size(), got.size());
    check(same, "every change of a value is in the archive, with its time, in order");
    check(w.written() == changes.size() && w.skipped() == frames.size() - changes.size(),
          "counters: written = changes, skipped = the rest");
    check(snaps == end / SNAPSHOT_PERIOD_MS, "one snapshot every 10 s");
    check(countersOk, "snapshot counters: frames received, growing, none lost");
    check(repeats > 0 && repeats <= snaps * last.size(), "snapshots repeat the known IDs");

    const uint32_t blocks = w.headSeq();
    const double hours = end / 3600000.0;
    std::printf("      %zu frames, %u IDs, %.0f s: %zu changes (%.1f %%), %zu snapshots, %u blocks of 4 KB\n",
                frames.size(), (unsigned)last.size(), end / 1000.0, changes.size(),
                100.0 * changes.size() / frames.size(), snaps, (unsigned)blocks);
    std::printf("      about %.2f MB per hour; 6 MB hold about %.1f h\n", blocks * 4096.0 / 1e6 / hours,
                6.0 / (blocks * 4096.0 / 1e6 / hours));
    return failures ? 1 : 0;
}

// ---------- without a capture ----------
static CanFrame mk(uint16_t id, uint8_t b0, uint8_t len = 8) {
    CanFrame f;
    f.id = id;
    f.len = len;
    for (uint8_t i = 0; i < len; i++) f.data[i] = (uint8_t)(b0 + i);
    return f;
}

static int runSynthetic() {
    std::printf("--- too little memory ---\n");
    {
        std::vector<uint8_t> m(BLOCK_SIZE * (MIN_BLOCKS - 1));
        Writer w;
        check(!w.begin(m.data(), m.size(), 0) && !w.on(), "less than MIN_BLOCKS blocks: off");
        w.onFrame(mk(0x100, 1), 1);
        w.poll(20000, 1, 0);
        check(w.headSeq() == 0 && w.copyBlock(1, m.data()) == 0, "off: nothing written, nothing to copy");
    }

    std::printf("--- ring wrap-around: 4 blocks ---\n");
    {
        std::vector<uint8_t> m(BLOCK_SIZE * 4 + 100);   // the tail after the last whole block is not used
        std::memset(m.data(), 0x5A, m.size());
        Writer w;
        check(w.begin(m.data(), m.size(), 0) && w.blocks() == 4, "4 blocks");
        uint32_t ms = 0;
        for (uint32_t i = 0; i < 3000; i++) w.onFrame(mk(0x100 + (i % 3), (uint8_t)i), ms += 2);   // all changes
        check(m[BLOCK_SIZE * 4] == 0x5A && m[BLOCK_SIZE * 4 + 99] == 0x5A, "nothing written after the last block");
        check(w.headSeq() > 4 && w.oldestSeq() == w.headSeq() - 3, "oldest = head - 3");
        std::vector<uint8_t> b(BLOCK_SIZE);
        check(w.copyBlock(w.oldestSeq() - 1, b.data()) == 0, "an overwritten block cannot be copied");
        check(w.copyBlock(w.headSeq() + 1, b.data()) == 0, "a future block cannot be copied");
        uint32_t gaps = 1;
        const std::vector<Record> r = readAll(w, &gaps);
        check(gaps == 0 && !r.empty(), "the 4 blocks in the ring are valid");
        bool tail = r.back().ms == ms && r.back().id == 0x100 + (2999 % 3) && r.back().data[0] == (uint8_t)2999;
        check(tail, "the newest record is the last frame");
        bool ordered = true;
        for (size_t i = 1; i < r.size(); i++) ordered = ordered && r[i].ms >= r[i - 1].ms;
        check(ordered, "records in time order across blocks");

        std::printf("--- seqlock: the block is overwritten while a reader holds its number ---\n");
        const uint32_t s = w.oldestSeq();
        for (uint32_t i = 0; i < 400; i++) w.onFrame(mk(0x200, (uint8_t)i), ms += 1);
        check(w.copyBlock(s, b.data()) == 0, "the old number now gives 0 (block reused)");
        const uint32_t h = w.headSeq();
        const uint32_t n1 = w.copyBlock(h, b.data());
        w.onFrame(mk(0x200, 0xEE), ms += 1);
        const uint32_t n2 = w.copyBlock(h, b.data());
        check(n1 >= HEADER_SIZE && (n2 == n1 + 12 || w.headSeq() != h), "the block being written grows by one record");
    }

    std::printf("--- a pause longer than 65.5 s starts a new block ---\n");
    {
        std::vector<uint8_t> m(BLOCK_SIZE * 8);
        Writer w;
        w.begin(m.data(), m.size(), 1000);
        w.onFrame(mk(0x0F6, 1), 1500);
        w.onFrame(mk(0x0F6, 2), 1500 + 70000);
        w.onFrame(mk(0x0F6, 3), 4000000000u);
        const std::vector<Record> r = readAll(w);
        check(r.size() == 3 && r[0].ms == 1500 && r[1].ms == 71500 && r[2].ms == 4000000000u,
              "times kept exactly over long pauses");
        check(w.headSeq() == 3, "two pauses = two new blocks");
    }

    std::printf("--- unchanged data, lengths, snapshot ---\n");
    {
        std::vector<uint8_t> m(BLOCK_SIZE * 8);
        Writer w;
        w.begin(m.data(), m.size(), 0);
        w.onFrame(mk(0x0F6, 1), 10);
        w.onFrame(mk(0x0F6, 1), 20);                 // same: skipped
        w.onFrame(mk(0x0F6, 1, 7), 30);              // shorter: a change
        w.onFrame(mk(0x123, 0, 0), 40);              // zero length
        w.onFrame(mk(0x123, 0, 0), 50);              // same: skipped
        w.poll(9999, 5, 0);
        w.poll(10000, 5, 2);
        w.poll(15000, 6, 2);                         // too early for the next one
        const std::vector<Record> r = readAll(w);
        check(w.written() == 3 && w.skipped() == 2, "3 written, 2 skipped");
        check(r.size() == 6, "3 frames + counters + 2 repeated IDs");
        if (r.size() == 6) {
            check(r[1].len == 7 && r[2].len == 0 && r[2].id == 0x123, "lengths 7 and 0 kept");
            check(r[3].len == LEN_SPECIAL && r[3].ms == 10000 && counterReceived(r[3]) == 5 && counterLost(r[3]) == 2,
                  "counters record at 10 s: received 5, lost 2");
            check(r[4].repeat && r[5].repeat && r[4].ms == 10000, "snapshot frames marked as repeats");
        }
    }

    std::printf("--- more IDs than the table: the rest is always written ---\n");
    {
        std::vector<uint8_t> m(BLOCK_SIZE * 64);
        Writer w;
        w.begin(m.data(), m.size(), 0);
        for (int round = 0; round < 2; round++)
            for (uint16_t id = 0; id < 200; id++) w.onFrame(mk(id, 7), 1 + round);
        check(w.written() == 200 + (200 - MAX_IDS) && w.skipped() == MAX_IDS,
              "second round: 128 known IDs skipped, 72 others written again");
    }

    std::printf("--- damaged blocks ---\n");
    {
        std::vector<uint8_t> m(BLOCK_SIZE * 4);
        Writer w;
        w.begin(m.data(), m.size(), 0);
        w.onFrame(mk(0x100, 1), 5);
        w.onFrame(mk(0x101, 1), 6);
        std::vector<uint8_t> b(BLOCK_SIZE);
        const uint32_t n = w.copyBlock(1, b.data());
        BlockReader rd;
        Record r;
        b[0] ^= 1;
        check(!rd.begin(b.data(), n), "wrong magic: rejected");
        b[0] ^= 1;
        check(!rd.begin(b.data(), HEADER_SIZE - 1), "shorter than a header: rejected");
        b[16 + 3] = (uint8_t)((b[16 + 3] & 0x87) | (9 << 3));   // first record: length 9
        check(rd.begin(b.data(), n) && !rd.next(r), "length 9: reading stops");
        b[16 + 3] = (uint8_t)((b[16 + 3] & 0x87) | (8 << 3));
        b[12] = (uint8_t)(n - 2);                    // 'used' cuts the second record
        int count = 0;
        if (rd.begin(b.data(), n)) while (rd.next(r)) count++;
        check(count == 1, "a record cut by the length is not read");
    }

    std::printf("--- text lines ---\n");
    {
        char out[TEXT_LINE_MAX];
        Record r;
        r.ms = 12345;
        r.id = 0x0F6;
        r.len = 8;
        for (int i = 0; i < 8; i++) r.data[i] = (uint8_t)(0xA0 + i);
        size_t n = formatRecord(r, false, out, sizeof(out));
        std::printf("%s", out);
        check(n == std::strlen(out) && std::strcmp(out, "(12.345) can0 0F6#A0A1A2A3A4A5A6A7\n") == 0, "frame line");
        CanFrame f;
        double ts = 0;
        check(parseCandumpLine(out, f, &ts) && f.id == 0x0F6 && f.len == 8 && ts > 12.3, "the line reads back as a capture line");
        // USB "dump" line (src/main.cpp): the same text with "\r\n", built in one buffer.
        CanFrame d;
        d.id = 0x0E1;
        d.len = 3;
        d.data[0] = 0x0B; d.data[1] = 0xF0; d.data[2] = 0x1C;
        char dl[CANDUMP_LINE_MAX + 1];
        unsigned dn = formatCandumpLine(dl, CANDUMP_LINE_MAX, d, 917299);
        dl[dn] = 0;
        check(dn == 27 && std::strcmp(dl, "(917.299) can0 0E1#0BF01C\r\n") == 0, "dump line: format as before, one buffer");
        d.id = 0x7FF;
        d.len = 8;
        for (int i = 0; i < 8; i++) d.data[i] = 0xFF;
        dn = formatCandumpLine(dl, CANDUMP_LINE_MAX, d, 0xFFFFFFFFu);
        dl[dn] = 0;
        check(dn == 41 && dn <= CANDUMP_LINE_MAX && parseCandumpLine(dl, f, &ts) && f.id == 0x7FF && f.len == 8,
              "dump line: the longest line fits CANDUMP_LINE_MAX and reads back");
        check(formatCandumpLine(dl, 30, d, 0xFFFFFFFFu) == 0, "dump line: a buffer too small = nothing written");
        r.id = 0x336;
        formatRecord(r, true, out, sizeof(out));
        check(std::strcmp(out, "# masked\n") == 0, "masked = true: \"# masked\"");
        formatRecord(r, false, out, sizeof(out));
        check(std::strncmp(out, "(12.345) can0 336#", 18) == 0, "masked = false: the frame is written");
        r.len = 0;
        r.id = 0x7FF;
        formatRecord(r, false, out, sizeof(out));
        check(std::strcmp(out, "(12.345) can0 7FF#\n") == 0, "zero length");
        r.len = LEN_SPECIAL;
        r.id = TYPE_COUNTERS;
        r.data[0] = 0x10; r.data[1] = 0x27; r.data[2] = 0; r.data[3] = 0; r.data[4] = 3; r.data[5] = r.data[6] = r.data[7] = 0;
        formatRecord(r, false, out, sizeof(out));
        std::printf("%s", out);
        check(std::strcmp(out, "# (12.345) snapshot: received 10000, lost 3 frames since start\n") == 0, "counters line");
        check(!parseCandumpLine(out, f, &ts), "the counters line is a comment for capture readers");
        r.id = 9;
        check(formatRecord(r, false, out, sizeof(out)) == 0, "unknown special record: nothing");
        r.id = 0x100;
        r.len = 8;
        check(formatRecord(r, false, out, TEXT_LINE_MAX - 1) == 0, "buffer shorter than TEXT_LINE_MAX: nothing");
    }
    return failures ? 1 : 0;
}

int main(int argc, char** argv) {
    const int rc = argc > 1 ? runCapture(argv[1]) : runSynthetic();
    std::printf("%s (%d failed)\n", rc ? "FAIL" : "OK", failures);
    return rc;
}
