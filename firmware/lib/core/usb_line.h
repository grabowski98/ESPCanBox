// Whole lines on the USB port. The port works with a 0 ms timeout: a write that does not fit into the transmit buffer
// is cut, and the next line is glued to the rest ("... vbat=14.1#key 14 1"). The lines read by the tablet app
// ("#car", "#car2", "#key") are therefore sent whole or not at all, always from the start of a line.
// No hardware here; src/console.cpp owns the one instance. Test: test_host/tablet_lines.cpp.
#pragma once
#include <stddef.h>
#include <stdint.h>

// Remembers whether the last byte that really reached the transmit buffer ended a line.
class UsbLineTrack {
public:
    // After every write: p, and how many bytes the port accepted.
    void wrote(const char* p, size_t accepted) {
        if (accepted > 0) midLine_ = p[accepted - 1] != '\n';
    }
    bool midLine() const { return midLine_; }   // the next line needs a '\n' in front of it
    // Whether a ready line of n bytes fits now, including that '\n'. freeBytes = availableForWrite().
    bool fits(int freeBytes, size_t n) const { return freeBytes > 0 && (size_t)freeBytes >= n + (midLine_ ? 1 : 0); }

private:
    bool midLine_ = false;
};

// Whether somebody reads the USB port. A tablet whose app was closed stays the USB host, so the port looks connected
// but nothing leaves the transmit buffer: "car watch" lines then waited there and came out, minutes old, when the app
// opened the port again, old "#key" presses included (audit 23.12.2026). Reading = the buffer is empty, or room in it
// has grown within the last HOLD_MS. poll() on every main loop pass with the free bytes (availableForWrite()).
class UsbDrainWatch {
public:
    static const uint32_t HOLD_MS = 300;

    bool poll(int freeBytes, uint32_t nowMs) {
        if (freeBytes > most_) most_ = freeBytes;            // the largest room seen = an empty buffer
        if (freeBytes >= most_ || freeBytes > last_) {
            stampMs_ = nowMs;
            reading_ = true;
        } else if ((uint32_t)(nowMs - stampMs_) >= HOLD_MS) {
            reading_ = false;
        }
        if (freeBytes > 0) last_ = freeBytes;        // 0 also means "could not look now" (lock busy): never a new low mark
        return reading_;
    }
    bool reading() const { return reading_; }

private:
    int most_ = 0, last_ = 0;
    uint32_t stampMs_ = 0;
    bool reading_ = true;
};
