// Copy of the CAN archive on flash, made before deep sleep (BUGFIX 35, step 1b). The archive itself lives in PSRAM
// (can_archive.h) and deep sleep clears it; this copy keeps the newest part of it until the next copy.
// No hardware here: the flash is an interface (Flash), the device gives a partition (src/net/archive.cpp), the
// host test a vector (test_host/archive_save.cpp).
//
// Layout on flash, one sector (BLOCK_SIZE = 4096 B) per block:
//   sector 0: the save header (below), written LAST, so a copy interrupted part way has no header and is not offered;
//   sector 1 + i: archive block firstSeq + i, byte for byte as copyBlock gives it (header 'used' = valid length),
//              the rest of the sector is padding. An erased sector (0xFF) = a block that could not be copied.
//   save header: u32 magic "CNS1", u32 count, u32 firstSeq, u32 startMs, u32 savedMs, u32 firstFrameMs,
//                u32 lastFrameMs, char version[16], u32 crc32 (of the 44 bytes before it). Little endian.
// The times are milliseconds of the device clock of the run that made the copy (it starts again from 0 after
// the wake-up), the same clock as the times in the archive lines.
//
// Work is split into steps of one sector (an erase of 4 KB and a write of up to 4 KB, tens of milliseconds), so the
// caller (the main loop before sleep) runs between steps and can give up when the car wakes up.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "can_archive.h"

namespace canarch {

const uint32_t SAVE_MAGIC = 0x31534E43u;         // bytes "CNS1"
const uint32_t SAVE_HEADER_SIZE = 48;
// A copy is made only when the bus was active for at least this long in this run (first to last frame). A short
// wake-up (unlocking the doors, the car checking itself) would otherwise replace the copy of a whole drive.
const uint32_t SAVE_MIN_BUS_MS = 120000;

struct SaveInfo {
    uint32_t count = 0;          // blocks in the copy
    uint32_t firstSeq = 0;       // sequence number of the first block
    uint32_t startMs = 0;        // when the archive started
    uint32_t savedMs = 0;        // when the copy started
    uint32_t firstFrameMs = 0;   // first and last frame from the bus in that run
    uint32_t lastFrameMs = 0;
    char version[16] = {0};      // firmware version that made the copy (not always zero terminated)
};

size_t encodeSaveHeader(const SaveInfo& in, uint8_t* out);    // writes SAVE_HEADER_SIZE bytes
bool decodeSaveHeader(const uint8_t* in, SaveInfo& out);      // false = no valid header (magic, crc, count)

// The rule above: frames were seen and the bus was active for at least SAVE_MIN_BUS_MS.
bool shouldSave(bool haveFrames, uint32_t firstFrameMs, uint32_t lastFrameMs);

// Sector-sized flash area. erase and write may take tens of milliseconds (the caller's step).
class Flash {
public:
    virtual ~Flash() = default;
    virtual uint32_t sectors() const = 0;
    virtual bool erase(uint32_t sector) = 0;
    virtual bool write(uint32_t sector, const uint8_t* data, uint32_t len) = 0;   // len multiple of 16
    virtual bool read(uint32_t sector, uint32_t offset, uint8_t* out, uint32_t len) const = 0;
};

class Saver {
public:
    enum class State { IDLE, BUSY, DONE, FAILED };
    // Plans a copy of the newest blocks of src (at most flash.sectors() - 1). info: every field except count and
    // firstSeq, which the plan sets. false = nothing to copy (empty archive, flash under 2 sectors); state stays.
    bool start(const BlockSource& src, const Flash& flash, const SaveInfo& info);
    // One sector of work: first the header sector is erased (the old copy is gone from here on), then one block per
    // call, last the header. buf: BLOCK_SIZE bytes. Returns the state after the step.
    State step(const BlockSource& src, Flash& flash, uint8_t* buf);
    void cancel() { if (st_ == State::BUSY) st_ = State::FAILED; }
    void reset() { st_ = State::IDLE; }
    State state() const { return st_; }
    uint32_t done() const { return next_; }            // steps done
    uint32_t total() const { return info_.count + 2; } // header erase + blocks + header write
    const SaveInfo& info() const { return info_; }

private:
    State st_ = State::IDLE;
    SaveInfo info_;
    uint32_t next_ = 0;
};

// The copy on flash as a block source for the download (the same reader and text as the live archive).
class SavedSource : public BlockSource {
public:
    bool open(const Flash& flash);                      // false = no valid copy
    const SaveInfo& info() const { return info_; }
    uint32_t headSeq() const override { return valid_ ? info_.firstSeq + info_.count - 1 : 0; }
    uint32_t oldestSeq() const override { return valid_ ? info_.firstSeq : 0; }
    uint32_t copyBlock(uint32_t seq, uint8_t* out) const override;

private:
    const Flash* flash_ = nullptr;
    SaveInfo info_;
    bool valid_ = false;
};

}  // namespace canarch
