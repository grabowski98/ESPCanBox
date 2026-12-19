// CAN archive: hours of bus traffic in a ring kept in RAM (PSRAM on the device), downloadable from the panel.
// No hardware and no heap: the owner gives the memory (src/net/can_archive.cpp on the device, a vector in
// test_host/can_archive.cpp).
//
// What is stored (about 1.6 MB per hour at 218 frames/s, analysis 14.12.2026): a frame only when its data
// differ from the last frame of the same ID (or the ID is new), plus every SNAPSHOT_PERIOD_MS a snapshot:
// the last data of every known ID and the controller counters (received, lost). So every change of a value
// is in the archive, but not the period of the frames (a lost periodic frame is visible only in the counters).
//
// Layout: blocks of BLOCK_SIZE bytes (one flash sector, so a later copy to flash is sector by sector).
// Block = header (16 B) + records. A record never crosses a block. Little endian.
//   header: u32 magic "CNA1", u32 seq (1, 2, 3, ...; 0 = empty), u32 startMs, u16 used (bytes incl. header),
//           u16 reserved (0)
//   record: u16 dt (ms since the previous record of the block, the first one since startMs),
//           u16 head = id (bits 0-10) | len (bits 11-14) << 11 | repeat (bit 15) << 15,
//           len data bytes. len 0..8 = a CAN frame; len 15 = a special record, id = its type:
//           TYPE_COUNTERS: 8 data bytes, u32 frames received, u32 frames lost (controller, since start).
//           repeat = 1: the frame is part of a snapshot (its data did not change).
// The block with sequence number s is at index (s - 1) % blocks; when the ring is full the oldest block is
// overwritten whole.
//
// Tasks: one writer (main loop: onFrame, poll) and readers in other tasks (copyBlock). The reader never takes
// a lock: a block is read like a seqlock (sequence number before and after the copy, bytes only up to 'used').
// Appending to a block only adds bytes after 'used', so a copy of the block being written is consistent too.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "can_frame.h"

namespace canarch {

const uint32_t BLOCK_SIZE = 4096;
const uint32_t HEADER_SIZE = 16;
const uint32_t BLOCK_MAGIC = 0x31414E43u;       // bytes "CNA1"
const uint32_t SNAPSHOT_PERIOD_MS = 10000;
const uint32_t MIN_BLOCKS = 4;
const uint8_t LEN_SPECIAL = 15;
const uint16_t TYPE_COUNTERS = 1;
const uint8_t MAX_IDS = 128;                    // the car sends about 70 identifiers (measured 10.11.2026)

// Something blocks can be read from: the live ring (Writer) or its copy on flash (archive_save.h SavedSource).
class BlockSource {
public:
    virtual ~BlockSource() = default;
    virtual uint32_t headSeq() const = 0;       // the newest block (0 = none)
    virtual uint32_t oldestSeq() const = 0;     // the oldest block still there
    // Copies block 'seq' into out[BLOCK_SIZE]; returns its length (header included), 0 = not available.
    virtual uint32_t copyBlock(uint32_t seq, uint8_t* out) const = 0;
};

class Writer : public BlockSource {
public:
    // mem: at least MIN_BLOCKS * BLOCK_SIZE bytes (the rest after the last whole block is unused).
    // false = too little memory: the writer stays off (onFrame / poll do nothing).
    bool begin(uint8_t* mem, size_t bytes, uint32_t nowMs);
    bool on() const { return blocks_ != 0; }

    // Every frame received from the bus (main loop). Writes it only when it is new or its data changed.
    void onFrame(const CanFrame& f, uint32_t nowMs);
    // On every loop pass: a snapshot every SNAPSHOT_PERIOD_MS with the controller counters.
    void poll(uint32_t nowMs, uint32_t received, uint32_t lost);
    // true = the next poll() writes a snapshot (lets the caller read the counters only then).
    bool snapshotDue(uint32_t nowMs) const { return blocks_ != 0 && (uint32_t)(nowMs - snapMs_) >= SNAPSHOT_PERIOD_MS; }

    // ---------- for readers (any task) ----------
    uint32_t blocks() const { return blocks_; }
    uint32_t headSeq() const override;          // sequence number of the block being written (0 = off)
    uint32_t oldestSeq() const override;        // the oldest block still in the ring
    // Copies block 'seq' into out[BLOCK_SIZE]. Returns its length in bytes (header included), 0 = the block
    // is not in the ring any more (overwritten) or does not exist yet.
    uint32_t copyBlock(uint32_t seq, uint8_t* out) const override;

    // Counters for "stat" and the panel (main loop only).
    uint32_t written() const { return written_; }       // frame records written
    uint32_t skipped() const { return skipped_; }       // frames not written (data unchanged)

private:
    struct Entry {
        uint16_t id;
        uint8_t len;
        uint8_t used;
        uint8_t data[8];
    };
    uint8_t* block(uint32_t seq) const { return mem_ + (size_t)((seq - 1) % blocks_) * BLOCK_SIZE; }
    void startBlock(uint32_t nowMs);
    bool append(uint32_t nowMs, uint16_t head, const uint8_t* data, uint8_t len);
    Entry* find(uint16_t id, bool& isNew);
    void snapshot(uint32_t nowMs, uint32_t received, uint32_t lost);

    uint8_t* mem_ = nullptr;
    uint32_t blocks_ = 0;
    uint32_t seq_ = 0;          // block being written
    uint32_t used_ = 0;         // bytes used in it (copy of the header field, main loop)
    uint32_t lastMs_ = 0;       // time of the last record in the block
    uint32_t snapMs_ = 0;
    uint32_t written_ = 0, skipped_ = 0;
    Entry ids_[MAX_IDS] = {};
};

// One decoded record.
struct Record {
    uint32_t ms = 0;
    uint16_t id = 0;            // CAN identifier, or the type of a special record
    uint8_t len = 0;            // 0..8; LEN_SPECIAL for a special record
    bool repeat = false;        // part of a snapshot
    uint8_t data[8] = {0};
};

// Reads the records of one block copied by copyBlock. Never trusts the content: a wrong magic, a length over
// the block or a record that does not fit ends the reading.
class BlockReader {
public:
    // false = not a valid block (wrong magic, length out of range).
    bool begin(const uint8_t* blk, uint32_t len);
    uint32_t seq() const { return seq_; }
    bool next(Record& r);

private:
    const uint8_t* p_ = nullptr;
    uint32_t len_ = 0, pos_ = 0, seq_ = 0, ms_ = 0;
};

// Counters of a TYPE_COUNTERS record.
inline uint32_t counterReceived(const Record& r) {
    return (uint32_t)r.data[0] | (uint32_t)r.data[1] << 8 | (uint32_t)r.data[2] << 16 | (uint32_t)r.data[3] << 24;
}
inline uint32_t counterLost(const Record& r) {
    return (uint32_t)r.data[4] | (uint32_t)r.data[5] << 8 | (uint32_t)r.data[6] << 16 | (uint32_t)r.data[7] << 24;
}

// One text line for the download, the format of trace.log and the sniffer logs (candump):
//   "(12.345) can0 0F6#8E....\n". A snapshot starts with its counters line
//   "# (12.345) snapshot: received N, lost M frames since start"; the frames after it with the same time are
//   the last data of every ID (repeat = 1). masked = true: a frame is written as "# masked" (the caller decides,
//   e.g. the VIN frames, as in trace.log). Returns the number of characters without the terminating zero; 0 = nothing
//   to write (unknown special record) or cap < TEXT_LINE_MAX.
const size_t TEXT_LINE_MAX = 96;
size_t formatRecord(const Record& r, bool masked, char* out, size_t cap);

}  // namespace canarch
