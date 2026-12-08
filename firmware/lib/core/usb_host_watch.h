// USB host came back (laptop woke up, cable plugged in): time to repeat the start banner, because the lines
// printed while nobody read the port are lost (the oldest bytes of the USB buffer are dropped, so the first line
// the host sees can be a cut-off one without '#'). Logic only: the caller passes the "host present" signal
// (src/main.cpp: HWCDC::isPlugged(), USB start-of-frame packets) and the time.
// The signal is known to flap for a few ms on a healthy link, so it counts only after ABSENT_MS of absence
// followed by PRESENT_MS of presence. At power-on the host is assumed present (the banner was just printed).
// Test: test_host/supply_usb.cpp.
#pragma once
#include <stdint.h>

class UsbHostWatch {
public:
    static const uint32_t ABSENT_MS = 1000;
    static const uint32_t PRESENT_MS = 500;

    // Returns true once per return of the host.
    bool update(bool present, uint32_t nowMs) {
        if (present != last_) {
            last_ = present;
            since_ = nowMs;
        }
        const uint32_t held = (uint32_t)(nowMs - since_);
        if (!present) {
            if (held >= ABSENT_MS) gone_ = true;
            return false;
        }
        if (gone_ && held >= PRESENT_MS) {
            gone_ = false;
            return true;
        }
        return false;
    }

private:
    bool last_ = true;
    bool gone_ = false;
    uint32_t since_ = 0;
};
