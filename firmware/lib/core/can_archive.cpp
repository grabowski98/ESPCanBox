// CAN archive: description in can_archive.h.
#include "can_archive.h"

#include <stdio.h>
#include <string.h>

namespace canarch {

// ---------- little endian helpers ----------
static void put16(uint8_t* p, uint16_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}
static void put32(uint8_t* p, uint32_t v) {
    put16(p, (uint16_t)v);
    put16(p + 2, (uint16_t)(v >> 16));
}
static uint16_t get16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t get32(const uint8_t* p) { return (uint32_t)get16(p) | (uint32_t)get16(p + 2) << 16; }

// Header fields read by other tasks: 'seq' (offset 4) and 'used' (offset 12) are aligned 32-bit and 16-bit
// words of the block (a block starts at a multiple of BLOCK_SIZE), accessed with atomic loads and stores.
static uint32_t* seqField(uint8_t* b) { return (uint32_t*)(b + 4); }
static const uint32_t* seqField(const uint8_t* b) { return (const uint32_t*)(b + 4); }
static uint16_t* usedField(uint8_t* b) { return (uint16_t*)(b + 12); }
static const uint16_t* usedField(const uint8_t* b) { return (const uint16_t*)(b + 12); }

// ---------- writer ----------

bool Writer::begin(uint8_t* mem, size_t bytes, uint32_t nowMs) {
    blocks_ = 0;
    if (mem == nullptr || bytes / BLOCK_SIZE < MIN_BLOCKS) return false;
    mem_ = mem;
    const uint32_t n = (uint32_t)(bytes / BLOCK_SIZE);
    for (uint32_t i = 0; i < n; i++) {
        uint8_t* b = mem_ + (size_t)i * BLOCK_SIZE;
        memset(b, 0, HEADER_SIZE);              // seq 0 = empty
    }
    memset(ids_, 0, sizeof(ids_));
    seq_ = 0;
    written_ = skipped_ = 0;
    blocks_ = n;
    snapMs_ = nowMs;
    startBlock(nowMs);
    return true;
}

uint32_t Writer::headSeq() const {
    if (blocks_ == 0) return 0;
    return __atomic_load_n(&seq_, __ATOMIC_ACQUIRE);
}

uint32_t Writer::oldestSeq() const {
    const uint32_t h = headSeq();
    if (h == 0) return 0;
    return h > blocks_ - 1 ? h - (blocks_ - 1) : 1;
}

void Writer::startBlock(uint32_t nowMs) {
    const uint32_t s = seq_ + 1;
    uint8_t* b = block(s);
    // Seqlock order: first the new sequence number (a reader copying the old block sees the change after its
    // copy and drops it), then the rest of the header, then the records.
    __atomic_store_n(seqField(b), s, __ATOMIC_RELAXED);
    __atomic_thread_fence(__ATOMIC_RELEASE);
    __atomic_store_n(usedField(b), (uint16_t)HEADER_SIZE, __ATOMIC_RELAXED);
    put32(b, BLOCK_MAGIC);
    put32(b + 8, nowMs);
    put16(b + 14, 0);
    used_ = HEADER_SIZE;
    lastMs_ = nowMs;
    __atomic_store_n(&seq_, s, __ATOMIC_RELEASE);
}

bool Writer::append(uint32_t nowMs, uint16_t head, const uint8_t* data, uint8_t len) {
    if (blocks_ == 0) return false;
    // Unsigned difference: a pause over 65.5 s and the clock wrap (millis after 49.7 days) both start a block.
    uint32_t dt = nowMs - lastMs_;
    if (used_ + 4 + len > BLOCK_SIZE || dt > 0xFFFF) {
        startBlock(nowMs);
        dt = 0;
    }
    uint8_t* b = block(seq_);
    uint8_t* p = b + used_;
    put16(p, (uint16_t)dt);
    put16(p + 2, head);
    if (len) memcpy(p + 4, data, len);
    used_ += 4u + len;
    lastMs_ = nowMs;
    // The record bytes first, then the length that makes them visible to a reader.
    __atomic_store_n(usedField(b), (uint16_t)used_, __ATOMIC_RELEASE);
    return true;
}

Writer::Entry* Writer::find(uint16_t id, bool& isNew) {
    isNew = false;
    uint32_t i = ((uint32_t)id * 31u) % MAX_IDS;
    for (uint8_t k = 0; k < MAX_IDS; k++, i = (i + 1) % MAX_IDS) {
        Entry& e = ids_[i];
        if (e.used && e.id == id) return &e;
        if (!e.used) {
            e.used = 1;
            e.id = id;
            e.len = 0xFF;                       // never equal to a real length: the first frame is written
            isNew = true;
            return &e;
        }
    }
    return nullptr;                             // table full: frames of this ID are always written
}

void Writer::onFrame(const CanFrame& f, uint32_t nowMs) {
    if (blocks_ == 0) return;
    const uint16_t id = (uint16_t)(f.id & 0x7FF);
    const uint8_t len = f.len <= 8 ? f.len : 8;
    bool isNew = false;
    Entry* e = find(id, isNew);
    if (e != nullptr && !isNew && e->len == len && memcmp(e->data, f.data, len) == 0) {
        skipped_++;
        return;
    }
    if (e != nullptr) {
        e->len = len;
        memcpy(e->data, f.data, len);
    }
    if (append(nowMs, (uint16_t)(id | (uint16_t)len << 11), f.data, len)) written_++;
}

void Writer::snapshot(uint32_t nowMs, uint32_t received, uint32_t lost) {
    uint8_t c[8];
    put32(c, received);
    put32(c + 4, lost);
    append(nowMs, (uint16_t)(TYPE_COUNTERS | (uint16_t)LEN_SPECIAL << 11 | 0x8000), c, 8);
    for (uint8_t i = 0; i < MAX_IDS; i++) {
        const Entry& e = ids_[i];
        if (!e.used || e.len > 8) continue;
        append(nowMs, (uint16_t)(e.id | (uint16_t)e.len << 11 | 0x8000), e.data, e.len);
    }
}

void Writer::poll(uint32_t nowMs, uint32_t received, uint32_t lost) {
    if (!snapshotDue(nowMs)) return;
    snapMs_ = nowMs;
    snapshot(nowMs, received, lost);
}

uint32_t Writer::copyBlock(uint32_t seq, uint8_t* out) const {
    if (blocks_ == 0 || seq == 0) return 0;
    const uint32_t h = headSeq();
    if (seq > h || seq < oldestSeq()) return 0;
    const uint8_t* b = block(seq);
    if (__atomic_load_n(seqField(b), __ATOMIC_ACQUIRE) != seq) return 0;
    uint32_t used = __atomic_load_n(usedField(b), __ATOMIC_ACQUIRE);
    if (used < HEADER_SIZE || used > BLOCK_SIZE) return 0;
    memcpy(out, b, used);
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    if (__atomic_load_n(seqField(b), __ATOMIC_RELAXED) != seq) return 0;   // overwritten during the copy
    put16(out + 12, (uint16_t)used);            // the copy says how much of it is valid
    return used;
}

// ---------- reader ----------

bool BlockReader::begin(const uint8_t* blk, uint32_t len) {
    p_ = nullptr;
    if (blk == nullptr || len < HEADER_SIZE || len > BLOCK_SIZE) return false;
    if (get32(blk) != BLOCK_MAGIC) return false;
    const uint32_t used = get16(blk + 12);
    if (used < HEADER_SIZE || used > len) return false;
    p_ = blk;
    len_ = used;
    pos_ = HEADER_SIZE;
    seq_ = get32(blk + 4);
    ms_ = get32(blk + 8);
    return true;
}

bool BlockReader::next(Record& r) {
    if (p_ == nullptr || pos_ + 4 > len_) return false;
    const uint16_t dt = get16(p_ + pos_);
    const uint16_t head = get16(p_ + pos_ + 2);
    uint8_t len = (uint8_t)((head >> 11) & 0x0F);
    const uint8_t dataLen = len == LEN_SPECIAL ? 8 : len;
    if (len > 8 && len != LEN_SPECIAL) {
        p_ = nullptr;                           // damaged block: stop here
        return false;
    }
    if (pos_ + 4 + dataLen > len_) {
        p_ = nullptr;
        return false;
    }
    ms_ += dt;
    r.ms = ms_;
    r.id = (uint16_t)(head & 0x7FF);
    r.len = len;
    r.repeat = (head & 0x8000) != 0;
    memset(r.data, 0, sizeof(r.data));
    memcpy(r.data, p_ + pos_ + 4, dataLen);
    pos_ += 4u + dataLen;
    return true;
}

// ---------- text ----------

size_t formatRecord(const Record& r, bool masked, char* out, size_t cap) {
    if (cap < TEXT_LINE_MAX) return 0;
    int w;
    const unsigned long s = (unsigned long)(r.ms / 1000), ms = (unsigned long)(r.ms % 1000);
    if (r.len == LEN_SPECIAL) {
        if (r.id != TYPE_COUNTERS) return 0;    // unknown type (newer format): nothing
        w = snprintf(out, cap, "# (%lu.%03lu) snapshot: received %lu, lost %lu frames since start\n", s, ms,
                     (unsigned long)counterReceived(r), (unsigned long)counterLost(r));
        return w > 0 ? (size_t)w : 0;
    }
    if (masked) {
        w = snprintf(out, cap, "# masked\n");
    } else {
        char hex[17];
        static const char digits[] = "0123456789ABCDEF";
        const uint8_t len = r.len <= 8 ? r.len : 8;
        for (uint8_t i = 0; i < len; i++) {
            hex[2 * i] = digits[r.data[i] >> 4];
            hex[2 * i + 1] = digits[r.data[i] & 0x0F];
        }
        hex[2 * len] = 0;
        w = snprintf(out, cap, "(%lu.%03lu) can0 %03X#%s\n", s, ms, (unsigned)r.id, hex);
    }
    return w > 0 ? (size_t)w : 0;
}

}  // namespace canarch
