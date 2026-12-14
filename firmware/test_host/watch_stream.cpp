// Host test: line ring, drop accounting and chunk framing of GET /api/watch (lib/core/watch_stream.h).
#include <cstdio>
#include <cstring>
#include <string>

#include "watch_stream.h"

using namespace watchstream;

static int failures = 0;

static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "OK  " : "FAIL", what);
    if (!ok) failures++;
}

static LineRing ring;

static bool pushStr(const std::string& s) { return ring.push(s.data(), s.size()); }

static std::string popAll(size_t cap = 4096) {
    static char out[4096];
    std::string r;
    for (;;) {
        size_t n = ring.popLines(out, cap);
        if (n == 0) break;
        r.append(out, n);
    }
    return r;
}

static std::string line(int i, size_t len) {
    // "#key NN 1" padded with 'x' to len - 1 characters, then '\n'
    char head[16];
    std::snprintf(head, sizeof(head), "#l%04d ", i);
    std::string s = head;
    while (s.size() < len - 1) s += 'x';
    s += '\n';
    return s;
}

static void testRing() {
    ring.clear();
    check(ring.used() == 0 && popAll().empty(), "ring: empty after clear");
    check(pushStr("#key 9F 1\n") && pushStr("#key 9F 0\n"), "ring: two lines stored");
    check(popAll() == "#key 9F 1\n#key 9F 0\n", "ring: lines come out in order, byte for byte");

    check(!pushStr("") && !pushStr("#car no end") && !pushStr("#car a\nb\n"), "ring: malformed lines refused");
    check(ring.droppedTotal() == 0 && ring.pendingGap() == 0, "ring: refused lines are not counted as dropped");
    check(!pushStr(std::string(LINE_BYTES_MAX, 'x') + "\n"), "ring: line longer than LINE_BYTES_MAX refused");
    check(pushStr(std::string(LINE_BYTES_MAX - 1, 'x') + "\n"), "ring: line of exactly LINE_BYTES_MAX stored");
    popAll();

    // Wrap-around: lines of 100 bytes, read in between.
    ring.clear();
    std::string want, got;
    for (int i = 0; i < 100; i++) {
        std::string l = line(i, 100);
        if (pushStr(l)) want += l;
        if (i % 3 == 2) got += popAll(250);   // two lines per pop at most
    }
    got += popAll();
    check(got == want && ring.droppedTotal() == 0, "ring: 100 lines through the wrap-around, nothing lost");

    // popLines: whole lines only.
    ring.clear();
    pushStr(line(1, 100));
    pushStr(line(2, 100));
    static char out[512];
    check(ring.popLines(out, 99) == 0, "pop: buffer smaller than the oldest line gives nothing");
    check(ring.popLines(out, 150) == 100 && ring.used() == 100, "pop: one whole line when the second does not fit");
    popAll();
}

static void testDrops() {
    ring.clear();
    // Fill: 2048 / 128 = 16 lines of 128 bytes.
    int stored = 0;
    for (int i = 0; i < 16; i++) stored += pushStr(line(i, 128)) ? 1 : 0;
    check(stored == 16 && ring.used() == RING_BYTES, "drop: ring full with 16 lines of 128 bytes");
    check(!pushStr(line(16, 128)) && !pushStr(line(17, 128)) && !pushStr(line(18, 128)),
          "drop: three more lines dropped (producer never waits)");
    check(ring.pendingGap() == 3 && ring.droppedTotal() == 3, "drop: gap 3 counted");
    // Client takes one line: 128 bytes free, the notice (27 B) and a 128-byte line do not both fit.
    static char out[4096];
    ring.popLines(out, 128);
    check(!pushStr(line(19, 128)) && ring.pendingGap() == 4, "drop: no room for notice + line, gap 4");
    // Short line fits together with the notice.
    check(pushStr("#key 9F 1\n") && ring.pendingGap() == 0 && ring.droppedTotal() == 4,
          "drop: notice and line stored once there is room");
    std::string all = popAll();
    const std::string tail = "# watch: dropped 4 lines\n#key 9F 1\n";
    check(all.size() >= tail.size() && all.compare(all.size() - tail.size(), tail.size(), tail) == 0,
          "drop: one notice line at the place of the gap, then the new line");
    check(all.find("#l0016") == std::string::npos && all.find("#l0001 ") != std::string::npos,
          "drop: the newest lines were dropped, the oldest kept");
    check(pushStr("#key 9F 0\n") && popAll() == "#key 9F 0\n", "drop: no second notice after the gap is announced");

    char note[48];
    formatDropLine(1, note, sizeof(note));
    check(std::strcmp(note, "# watch: dropped 1 lines\n") == 0, "drop: notice text");
}

static void testChunk() {
    ChunkSender s;
    s.reset(1000);
    size_t n = 0;
    check(s.idle() && (s.pending(n), n == 0) && !s.stalled(99999, 10000), "chunk: idle after reset, never stalled");
    const char* data = "#key 9F 1\n";
    check(s.loadChunk(data, 10, 1000), "chunk: loaded");
    const char* p = s.pending(n);
    check(n == 15 && std::memcmp(p, "A\r\n#key 9F 1\n\r\n", 15) == 0, "chunk: framing \"A\\r\\n<data>\\r\\n\"");
    check(!s.loadChunk(data, 10, 1000), "chunk: no second load while data is pending");
    s.sent(4, 1500);
    p = s.pending(n);
    check(n == 11 && std::memcmp(p, "key 9F 1\n\r\n", 11) == 0, "chunk: partial send continues where it stopped");
    check(!s.stalled(11499, 10000) && s.stalled(11500, 10000), "chunk: stalled 10 s after the last accepted byte");
    s.sent(11, 12000);
    check(s.idle() && !s.stalled(50000, 10000), "chunk: all sent, idle");
    static char big[CHUNK_DATA_MAX + 1];
    std::memset(big, 'x', sizeof(big));
    check(s.loadChunk(big, CHUNK_DATA_MAX, 0) && (s.pending(n), n == 3 + 2 + CHUNK_DATA_MAX + 2),
          "chunk: largest chunk \"200\\r\\n\" + 512 + CRLF");
    s.sent(n, 1);
    check(!s.loadChunk(big, CHUNK_DATA_MAX + 1, 0) && !s.loadChunk(big, 0, 0), "chunk: 0 or too long refused");
    const char head[] = "HTTP/1.1 200 OK\r\n\r\n";
    check(s.loadRaw(head, sizeof(head) - 1, 5) && (p = s.pending(n), n == sizeof(head) - 1 && std::memcmp(p, head, n) == 0),
          "chunk: raw head sent as is");
}

int main() {
    testRing();
    testDrops();
    testChunk();
    std::printf("%s (%d failures)\n", failures == 0 ? "ALL OK" : "FAILURES", failures);
    return failures == 0 ? 0 : 1;
}
