// Copy of the CAN archive on flash: description in archive_save.h.
#include "archive_save.h"

#include <string.h>

namespace canarch {

static void put32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}
static uint32_t get32(const uint8_t* p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

// CRC-32 (IEEE, reflected, as zlib), bit by bit: 44 bytes once per copy, speed does not matter.
static uint32_t crc32(const uint8_t* p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) {
        c ^= p[i];
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}

size_t encodeSaveHeader(const SaveInfo& in, uint8_t* out) {
    memset(out, 0, SAVE_HEADER_SIZE);
    put32(out, SAVE_MAGIC);
    put32(out + 4, in.count);
    put32(out + 8, in.firstSeq);
    put32(out + 12, in.startMs);
    put32(out + 16, in.savedMs);
    put32(out + 20, in.firstFrameMs);
    put32(out + 24, in.lastFrameMs);
    memcpy(out + 28, in.version, 16);
    put32(out + 44, crc32(out, 44));
    return SAVE_HEADER_SIZE;
}

bool decodeSaveHeader(const uint8_t* in, SaveInfo& out) {
    if (get32(in) != SAVE_MAGIC || get32(in + 44) != crc32(in, 44)) return false;
    SaveInfo s;
    s.count = get32(in + 4);
    s.firstSeq = get32(in + 8);
    s.startMs = get32(in + 12);
    s.savedMs = get32(in + 16);
    s.firstFrameMs = get32(in + 20);
    s.lastFrameMs = get32(in + 24);
    memcpy(s.version, in + 28, 16);
    if (s.count == 0 || s.firstSeq == 0 || s.firstSeq + s.count - 1 < s.firstSeq) return false;
    out = s;
    return true;
}

bool shouldSave(bool haveFrames, uint32_t firstFrameMs, uint32_t lastFrameMs) {
    return haveFrames && (uint32_t)(lastFrameMs - firstFrameMs) >= SAVE_MIN_BUS_MS;
}

// ---------- saver ----------

bool Saver::start(const BlockSource& src, const Flash& flash, const SaveInfo& info) {
    const uint32_t head = src.headSeq();
    const uint32_t oldest = src.oldestSeq();
    const uint32_t slots = flash.sectors();
    if (head == 0 || oldest == 0 || slots < 2) return false;
    uint32_t count = head - oldest + 1;
    if (count > slots - 1) count = slots - 1;
    info_ = info;
    info_.count = count;
    info_.firstSeq = head - count + 1;
    next_ = 0;
    st_ = State::BUSY;
    return true;
}

Saver::State Saver::step(const BlockSource& src, Flash& flash, uint8_t* buf) {
    if (st_ != State::BUSY) return st_;
    const uint32_t n = info_.count;
    bool ok = true;
    if (next_ == 0) {
        ok = flash.erase(0);                                    // the old copy stops being valid here
    } else if (next_ <= n) {
        const uint32_t sector = next_;
        ok = flash.erase(sector);
        if (ok) {
            const uint32_t len = src.copyBlock(info_.firstSeq + next_ - 1, buf);
            if (len != 0) {                                     // 0 = overwritten meanwhile: the sector stays erased
                const uint32_t padded = (len + 15u) & ~15u;
                if (padded > len) memset(buf + len, 0, padded - len);
                ok = flash.write(sector, buf, padded);
            }
        }
    } else {
        memset(buf, 0, 64);
        encodeSaveHeader(info_, buf);
        ok = flash.write(0, buf, 64);
    }
    if (!ok) {
        st_ = State::FAILED;
        return st_;
    }
    next_++;
    if (next_ == n + 2) st_ = State::DONE;
    return st_;
}

// ---------- saved copy ----------

bool SavedSource::open(const Flash& flash) {
    valid_ = false;
    flash_ = &flash;
    uint8_t h[SAVE_HEADER_SIZE];
    if (flash.sectors() < 2 || !flash.read(0, 0, h, sizeof(h))) return false;
    SaveInfo s;
    if (!decodeSaveHeader(h, s) || s.count > flash.sectors() - 1) return false;
    info_ = s;
    valid_ = true;
    return true;
}

uint32_t SavedSource::copyBlock(uint32_t seq, uint8_t* out) const {
    if (!valid_ || seq < oldestSeq() || seq > headSeq()) return 0;
    const uint32_t sector = seq - info_.firstSeq + 1;
    if (!flash_->read(sector, 0, out, HEADER_SIZE)) return 0;
    const uint32_t used = (uint32_t)out[12] | (uint32_t)out[13] << 8;
    if (get32(out) != BLOCK_MAGIC || get32(out + 4) != seq || used < HEADER_SIZE || used > BLOCK_SIZE) return 0;
    if (used > HEADER_SIZE && !flash_->read(sector, HEADER_SIZE, out + HEADER_SIZE, used - HEADER_SIZE)) return 0;
    return used;
}

}  // namespace canarch
