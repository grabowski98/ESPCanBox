// "wifi auto": the device's own Wi-Fi goes off while the tablet app talks to the device over the USB cable, and comes
// back when the app is gone. Why: a car radio that shows CarPlay over 5 GHz Wi-Fi and is joined to the device's
// 2.4 GHz network at the same time loses picture and sound packets (seen in a car 23.12.2026; the exact cause is not
// measured). Logic only, no hardware. Used by src/net/net.cpp; the result is NetInputs::autoOff (net_policy.h).
// Test on a PC: test_host/net_policy.cpp.
//
// The app counts only while it sends "car watch" and reads the answers. A cable that only powers the device, a closed
// app or an open terminal does not switch anything off, so a dead app never locks the user out.
#pragma once
#include <stdint.h>

struct WifiAutoConfig {
    uint32_t startWaitMs = 20000;     // after a start: wait this long for the app before Wi-Fi comes up, otherwise the
                                      // radio joins the network in the seconds before the app connects
    uint32_t steadyMs = 10000;        // app present this long = Wi-Fi off
    uint32_t gapMs = 3000;            // a shorter gap does not restart the steady time
    uint32_t lostMs = 25000;          // app absent this long = Wi-Fi back (the caller adds up to 5 s: age of the last line)
    uint32_t clientMaxMs = 600000;    // a panel client delays switching off at most this long
    uint32_t openMs = 600000;         // "wifi auto open"
};

struct WifiAutoInputs {
    bool autoOn = false;         // the setting "wifi auto" (and the network is not switched off)
    bool appOnUsb = false;       // the app sends "car watch" and reads, or a firmware upload over USB is running
    bool clientActive = false;   // a logged-in panel client over Wi-Fi asked for something recently
    bool uploadBusy = false;     // firmware upload over Wi-Fi
    bool confirmPending = false; // a new program waits for confirmation, which needs a working network
};

class WifiAuto {
public:
    explicit WifiAuto(const WifiAutoConfig& cfg = WifiAutoConfig()) : cfg_(cfg) {}

    // Every loop pass. true = Wi-Fi has to stay off now.
    bool update(const WifiAutoInputs& in, uint32_t nowMs) {
        if (!started_) {
            started_ = true;
            starting_ = true;
            startMs_ = nowMs;
        }
        if (!in.autoOn) {
            starting_ = off_ = open_ = link_ = false;
            return false;
        }
        if (in.appOnUsb) {
            if (!link_ || (uint32_t)(nowMs - lastMs_) >= cfg_.gapMs) sinceMs_ = nowMs;
            link_ = true;
            lastMs_ = nowMs;
        } else if (link_ && (uint32_t)(nowMs - lastMs_) >= cfg_.lostMs) {
            link_ = false;
        }
        if (open_ && (uint32_t)(nowMs - openMs_) >= cfg_.openMs) open_ = false;

        if (open_ || in.confirmPending) {
            starting_ = off_ = false;
            return false;
        }
        if (starting_) {
            if (link_) {
                starting_ = false;
                off_ = true;             // Wi-Fi has not come up yet and does not have to
            } else if ((uint32_t)(nowMs - startMs_) >= cfg_.startWaitMs) {
                starting_ = false;
            } else {
                return true;
            }
        }
        if (off_) {
            if (!link_) off_ = false;
        } else if (link_ && in.appOnUsb && !in.uploadBusy) {
            const uint32_t held = (uint32_t)(nowMs - sinceMs_);
            if (held >= cfg_.steadyMs && (!in.clientActive || held >= cfg_.clientMaxMs)) off_ = true;
        }
        return off_;
    }

    // "wifi auto open" / "wifi auto close": the network for a while although the app is connected. RAM only.
    void open(uint32_t nowMs) {
        open_ = true;
        openMs_ = nowMs;
    }
    void close() { open_ = false; }

    // Seconds left of "open", rounded up; 0 = not open.
    uint32_t openLeftS(uint32_t nowMs) const {
        const uint32_t gone = (uint32_t)(nowMs - openMs_);
        return open_ && gone < cfg_.openMs ? (cfg_.openMs - gone + 999) / 1000 : 0;
    }

private:
    WifiAutoConfig cfg_;
    bool started_ = false, starting_ = false, off_ = false, open_ = false, link_ = false;
    uint32_t startMs_ = 0, sinceMs_ = 0, lastMs_ = 0, openMs_ = 0;
};
