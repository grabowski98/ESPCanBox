#include "watch_stream.h"

#include <stdio.h>
#include <string.h>

namespace watchstream {

int formatDropLine(uint32_t n, char* out, size_t cap) {
    return snprintf(out, cap, "# watch: dropped %lu lines\n", (unsigned long)n);
}

void LineRing::clear() {
    head_ = tail_ = used_ = 0;
    gap_ = total_ = 0;
}

bool LineRing::put(const char* p, size_t n) {
    if (n > RING_BYTES - used_) return false;
    size_t first = RING_BYTES - head_;
    if (first > n) first = n;
    memcpy(buf_ + head_, p, first);
    memcpy(buf_, p + first, n - first);
    head_ = (head_ + n) % RING_BYTES;
    used_ += n;
    return true;
}

bool LineRing::push(const char* line, size_t len) {
    if (line == nullptr || len == 0 || len > LINE_BYTES_MAX || line[len - 1] != '\n') return false;
    if (memchr(line, '\n', len - 1) != nullptr) return false;
    if (gap_ > 0) {
        char note[48];
        int w = formatDropLine(gap_, note, sizeof(note));
        size_t nl = (w > 0 && (size_t)w < sizeof(note)) ? (size_t)w : 0;
        if (nl == 0 || nl + len > RING_BYTES - used_) {
            gap_++;
            total_++;
            return false;
        }
        put(note, nl);
        gap_ = 0;
    }
    if (!put(line, len)) {
        gap_++;
        total_++;
        return false;
    }
    return true;
}

size_t LineRing::popLines(char* out, size_t cap) {
    size_t copied = 0;
    while (used_ > 0) {
        // Length of the oldest line (every stored line ends with '\n').
        size_t n = 0;
        size_t i = tail_;
        while (n < used_) {
            n++;
            if (buf_[i] == '\n') break;
            i = (i + 1) % RING_BYTES;
        }
        if (copied + n > cap) break;
        for (size_t k = 0; k < n; k++) out[copied + k] = buf_[(tail_ + k) % RING_BYTES];
        copied += n;
        tail_ = (tail_ + n) % RING_BYTES;
        used_ -= n;
    }
    return copied;
}

void ChunkSender::reset(uint32_t nowMs) {
    len_ = off_ = 0;
    progressMs_ = nowMs;
}

bool ChunkSender::loadRaw(const char* p, size_t n, uint32_t nowMs) {
    if (!idle() || n == 0 || n > sizeof(buf_)) return false;
    memcpy(buf_, p, n);
    len_ = n;
    off_ = 0;
    progressMs_ = nowMs;
    return true;
}

bool ChunkSender::loadChunk(const char* data, size_t n, uint32_t nowMs) {
    if (!idle() || n == 0 || n > CHUNK_DATA_MAX) return false;
    int h = snprintf(buf_, sizeof(buf_), "%X\r\n", (unsigned)n);
    if (h <= 0) return false;
    memcpy(buf_ + h, data, n);
    buf_[h + n] = '\r';
    buf_[h + n + 1] = '\n';
    len_ = (size_t)h + n + 2;
    off_ = 0;
    progressMs_ = nowMs;
    return true;
}

const char* ChunkSender::pending(size_t& n) const {
    n = len_ - off_;
    return buf_ + off_;
}

void ChunkSender::sent(size_t n, uint32_t nowMs) {
    if (n == 0) return;
    if (n > len_ - off_) n = len_ - off_;
    off_ += n;
    progressMs_ = nowMs;
}

bool ChunkSender::stalled(uint32_t nowMs, uint32_t limitMs) const {
    return !idle() && (uint32_t)(nowMs - progressMs_) >= limitMs;
}

}  // namespace watchstream
