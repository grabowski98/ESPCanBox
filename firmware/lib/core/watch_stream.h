// Live line stream for the panel API "GET /api/watch" (src/net/http_watch.cpp). Logic only, no hardware.
//
// The main loop produces the tablet lines ("#car", "#car2", "#key", lib/core/tablet_lines.h) and pushes each
// whole line into LineRing; a sender task takes whole lines out, frames them as HTTP chunks (ChunkSender) and
// writes them to the socket without waiting. The producer never waits and never overwrites unsent data: when
// the ring is full the NEW line is dropped and counted. The next line that fits is preceded by one comment
// line "# watch: dropped N lines\n" at the place of the gap, so the client knows lines are missing.
// Test on a PC: test_host/watch_stream.cpp.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace watchstream {

// Ring size in bytes. The car watch produces about 350 B/s ("#car2" up to 263 B every 1 s, "#car" about
// 90 B every 2 s or on a change, "#key" 10 B per key event), so 2 KB hold about 5 s of lines for a client
// that is slow for a moment.
const size_t RING_BYTES = 2048;
// Longest accepted line including '\n' ("#car2" is at most 263 bytes with '\n', tablet::CAR2_LINE_MAX 288).
const size_t LINE_BYTES_MAX = 288;
// Data bytes in one HTTP chunk (whole lines only; a line longer than this is never pushed).
const size_t CHUNK_DATA_MAX = 512;
// Room for the chunk framing: up to 3 hex digits + CRLF before the data, CRLF after it.
const size_t CHUNK_FRAME_MAX = CHUNK_DATA_MAX + 8;

// Formats the gap notice "# watch: dropped N lines\n". Returns the length (snprintf rules).
int formatDropLine(uint32_t n, char* out, size_t cap);

// Byte ring of whole lines, each ending with '\n'. Not thread-safe: the caller locks.
class LineRing {
public:
    // Empty ring, no pending gap, counters zero.
    void clear();
    // Adds one line: 1..LINE_BYTES_MAX bytes, the last one '\n' and no other '\n'. Returns true when stored.
    // A pending gap first stores the notice line; when the notice and the line do not both fit, the line is
    // dropped and the gap grows. A malformed line is refused (false) and not counted as dropped.
    bool push(const char* line, size_t len);
    // Takes as many whole lines from the oldest as fit in 'cap' bytes and copies them to 'out'.
    // Returns the number of bytes copied (0 = empty, or cap smaller than the oldest line).
    size_t popLines(char* out, size_t cap);
    size_t used() const { return used_; }
    uint32_t pendingGap() const { return gap_; }     // lines dropped and not yet announced
    uint32_t droppedTotal() const { return total_; } // lines dropped since clear()

private:
    bool put(const char* p, size_t n);
    char buf_[RING_BYTES];
    size_t head_ = 0;      // next write position
    size_t tail_ = 0;      // oldest byte
    size_t used_ = 0;
    uint32_t gap_ = 0;
    uint32_t total_ = 0;
};

// One pending piece of output (the response head or one chunk), sent in parts by non-blocking sends.
// Tracks progress for the dead client check: pending data and no byte accepted for 'limit' ms = stalled.
class ChunkSender {
public:
    void reset(uint32_t nowMs);
    bool idle() const { return off_ >= len_; }
    // Raw bytes (the response head). Only when idle; false = not idle or too long.
    bool loadRaw(const char* p, size_t n, uint32_t nowMs);
    // One chunk "<hex size>\r\n<data>\r\n" from 1..CHUNK_DATA_MAX bytes. Only when idle.
    bool loadChunk(const char* data, size_t n, uint32_t nowMs);
    // Bytes still to send.
    const char* pending(size_t& n) const;
    // 'n' bytes were accepted by the socket.
    void sent(size_t n, uint32_t nowMs);
    // Pending data and nothing accepted for limitMs (counted from the load or the last accepted byte).
    bool stalled(uint32_t nowMs, uint32_t limitMs) const;

private:
    char buf_[CHUNK_FRAME_MAX];
    size_t len_ = 0;
    size_t off_ = 0;
    uint32_t progressMs_ = 0;
};

}  // namespace watchstream
