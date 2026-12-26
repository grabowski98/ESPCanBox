// "earlyacc": ACC to the radio already when the car is unlocked, so that the radio (and the phone link in it) is
// ready before the ignition comes on. Off by default (console "earlyacc", src/console_cmds.cpp).
//
// Logic only, no hardware: the Decoder feeds it with the lock state of the car profile (CarProfile::decodeLocked),
// the ignition and the supply voltage, and adds the result to the ACC output next to PowerPolicy. The 2.5 s after the
// ignition goes off stay in PowerPolicy and are not touched. Sends nothing.
//
// Rules:
//   - armed: the lock goes from open to locked while the ignition is off. A car locked from inside with the engine
//     running and then switched off is NOT armed: opening the door to get out must not start the radio again
//     (seen in a capture: test_host/early_acc.cpp). Kept in RTC memory, because the device sleeps in between.
//     The ignition clears it. Power-on without a valid record: not armed.
//   - start: armed, ignition off, unlocked, enough voltage. Arming is used up at once: one start per unlocking,
//     also when the device restarts in the middle. A bus wake-up with the car still locked starts nothing.
//   - end: ignition (ACC then goes on without a gap through PowerPolicy), the car locked again, MAX_MS, low battery.
//     Silence on the bus does not end it: the car may go back to sleep before MAX_MS.
// Test: test_host/early_acc.cpp.
#pragma once
#include <stdint.h>

namespace earlyacc {

// Plain data, no constructor: it lives in RTC memory (src/main.cpp), random after power-on; begin() checks it.
struct Record {
    uint32_t magic;
    uint8_t armed;          // 1 = locked with the ignition off, waits for the unlocking
    uint8_t lock;           // last settled lock state (LOCK_*)
    uint8_t check;          // over the two fields above: a half-written record is not trusted
    uint8_t reserved;
};

enum : uint8_t { LOCK_UNKNOWN = 0, LOCK_OPEN = 1, LOCK_LOCKED = 2 };

struct Config {
    uint32_t maxMs = 180000;        // longest time without the ignition
    float startMinV = 12.0f;        // at the measuring point of the board (the caller sets both)
    float runMinV = 11.8f;
    uint32_t lowMs = 5000;          // below runMinV (or no reading) for this long = end
};

struct Inputs {
    bool enabled = false;           // setting on, decoder mode, a profile that drives ACC and knows the lock
    bool ignitionOn = false;
    bool ignitionOff = false;       // a fresh frame says "off"; both false = not known now
    bool haveVolts = false;
    float volts = 0.0f;
};

enum class Event : uint8_t { NONE, STARTED, SKIPPED_LOW, END_IGNITION, END_LOCKED, END_TIME, END_LOW, END_DISABLED };

class EarlyAcc {
public:
    static const uint32_t MAGIC = 0x45414331UL;   // "EAC1"

    // rec = record in RTC memory; nullptr = own record in RAM (host tests, before the device hands over its own).
    void begin(Record* rec) {
        r_ = rec ? rec : &own_;
        if (!valid(*r_)) store(false, LOCK_UNKNOWN);
        active_ = false;
        prev_ = LOCK_UNKNOWN;
        settled_ = LOCK_UNKNOWN;
        lockedNow_ = false;
    }
    void setConfig(const Config& c) { cfg_ = c; }

    // Every lock state frame of the car. A state counts after two equal frames in a row; only the end of a running
    // start does not wait for the second one.
    void onLock(bool locked) {
        const uint8_t s = locked ? LOCK_LOCKED : LOCK_OPEN;
        if (s == prev_) settled_ = s;
        prev_ = s;
        lockedNow_ = locked;
    }

    // Once per loop pass. 'what' of the pass is for one console line.
    Event update(const Inputs& in, uint32_t nowMs) {
        Event ev = Event::NONE;
        if (active_) {
            const bool low = !in.haveVolts || in.volts < cfg_.runMinV;
            if (!low) lowSince_ = nowMs;
            if (in.ignitionOn) ev = Event::END_IGNITION;
            else if (!in.enabled) ev = Event::END_DISABLED;
            else if (lockedNow_) ev = Event::END_LOCKED;
            else if ((uint32_t)(nowMs - startMs_) >= cfg_.maxMs) ev = Event::END_TIME;
            else if ((uint32_t)(nowMs - lowSince_) >= cfg_.lowMs) ev = Event::END_LOW;
            if (ev != Event::NONE) active_ = false;
        }
        // The lock is followed also with the option off, so that switching it on does not start from an old state.
        if (in.ignitionOn) {
            store(false, settled_ != LOCK_UNKNOWN ? settled_ : r_->lock);
            return ev;
        }
        if (!in.ignitionOff || settled_ == LOCK_UNKNOWN) return ev;
        if (settled_ == LOCK_LOCKED) {
            store(r_->armed || r_->lock == LOCK_OPEN, LOCK_LOCKED);
            return ev;
        }
        if (!r_->armed || !in.enabled) {
            store(false, LOCK_OPEN);
            return ev;
        }
        if (!in.haveVolts) return ev;            // no reading yet (just after the start): wait, still armed
        store(false, LOCK_OPEN);
        if (in.volts < cfg_.startMinV) return Event::SKIPPED_LOW;
        active_ = true;
        startMs_ = nowMs;
        lowSince_ = nowMs;
        return Event::STARTED;
    }

    bool active() const { return active_; }
    bool armed() const { return r_->armed != 0; }
    uint8_t lock() const { return settled_; }
    uint32_t leftMs(uint32_t nowMs) const {
        const uint32_t run = nowMs - startMs_;
        return active_ && run < cfg_.maxMs ? cfg_.maxMs - run : 0;
    }

private:
    static uint8_t sum(const Record& r) { return (uint8_t)(0x5A ^ (r.armed << 4) ^ r.lock); }
    static bool valid(const Record& r) {
        return r.magic == MAGIC && r.armed <= 1 && r.lock <= LOCK_LOCKED && r.check == sum(r);
    }
    void store(bool armed, uint8_t lock) {
        if (r_->magic == MAGIC && r_->armed == (armed ? 1 : 0) && r_->lock == lock && r_->check == sum(*r_)) return;
        r_->magic = MAGIC;
        r_->armed = armed ? 1 : 0;
        r_->lock = lock;
        r_->reserved = 0;
        r_->check = sum(*r_);
    }

    Config cfg_;
    Record own_ = {};
    Record* r_ = &own_;
    bool active_ = false;
    bool lockedNow_ = false;        // the very last frame said "locked"
    uint8_t prev_ = LOCK_UNKNOWN;
    uint8_t settled_ = LOCK_UNKNOWN;
    uint32_t startMs_ = 0;
    uint32_t lowSince_ = 0;
};

}  // namespace earlyacc
