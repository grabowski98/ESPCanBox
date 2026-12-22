// Whole lines on the USB port. The port works with a 0 ms timeout: a write that does not fit into the transmit buffer
// is cut, and the next line is glued to the rest ("... vbat=14.1#key 14 1"). The lines read by the tablet app
// ("#car", "#car2", "#key") are therefore sent whole or not at all, always from the start of a line.
// No hardware here; src/console.cpp owns the one instance. Test: test_host/tablet_lines.cpp.
#pragma once
#include <stddef.h>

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
