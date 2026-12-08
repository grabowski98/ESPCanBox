// Going back to the previous program (POST /api/ota/rollback), without hardware: the decision rules shared by the
// panel over Wi-Fi and the panel over the USB cable, and the scan of the other program slot in small steps.
// Tested on the PC: test_host/ota_rollback.cpp. Flash side: src/net/ota.cpp.
//
// Why the step scan: over Wi-Fi the web task scans the other slot for the FwIdent marker in one go (up to approx.
// 3.3 MB of flash reads, under 2 s). The panel over USB is served by the main loop, which must not stop for that
// (CAN reception, radio UART). So the main loop reads one chunk per pass (src/net/ota.cpp, otaScanPoll).
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "fw_ident.h"

namespace rollback {

// What the device knows when a rollback is requested.
struct Inputs {
    bool haveSnapshot = false;   // a state snapshot exists (otherwise it is unknown whether the car needs the device)
    bool carBusy = false;        // reverse gear or active parking sensors
    bool restartPending = false; // a restart is already scheduled
    bool canRollback = false;    // OtaStatus::canRollback
    bool runningPending = false; // the running program awaits confirmation (rollback = rejecting it)
    bool otherImage = false;     // the other slot holds some image (first byte 0xE9)
    bool otherScanned = false;   // the other slot has been scanned for the marker
    bool otherKnown = false;     // the marker of this project was found there
    uint8_t otherNet = 0;        // marker byte: the other image has the network panel
    uint8_t otherMode = 0;       // marker byte: operating mode of the other image
    uint8_t otherCanTx = 0;      // marker byte: the other image can transmit on CAN
    bool force = false;          // consent force=1 (going back to an image without the panel)
    bool modeOk = false;         // consent mode=1 (other operating mode or CAN transmit capability)
    bool peerAp = false;         // the client is on the device's own network (USB counts as such)
};

struct Decision {
    uint16_t code = 0;           // 0 = allowed; otherwise the HTTP code of the refusal
    const char* err = "";        // error word of the refusal ("car_busy", "no_rollback", ...)
    bool modeMark = false;       // allowed with a mode change: the main loop writes the mode marker ('M')
};

// The checks of POST /api/ota/rollback, in this order (docs/en/reference/panel-api.md):
// 503 not_ready, 409 car_busy, 409 restart_pending, 409 no_rollback, 503 busy (other slot not scanned yet),
// 409 no_net (without force=1), 409 mode_change (without mode=1), 403 ap_only (mode change from the home network).
// The claim (otaTryClaim, 409 restart_pending) is taken by the caller after an allowed decision.
Decision decide(const Inputs& in, const FwIdent& running);

}  // namespace rollback

// Scan of a program slot for the FwIdent marker, one chunk per step(). 'read(offset, buf, n)' reads n bytes of the
// slot; false = read error (the scan ends as FAILED). DONE: the whole slot was read or the marker was found.
class SlotScan {
public:
    enum class State : uint8_t { IDLE, RUNNING, DONE, FAILED };

    explicit SlotScan(const char* magic) : sc_(magic) {}

    void start(uint32_t size) {
        sc_.reset();
        size_ = size;
        off_ = 0;
        state_ = size > 0 ? State::RUNNING : State::DONE;
    }
    void cancel() { state_ = State::IDLE; }

    template <class Read>
    State step(Read read, uint8_t* buf, size_t cap) {
        if (state_ != State::RUNNING) return state_;
        const size_t n = (size_t)(size_ - off_) < cap ? (size_t)(size_ - off_) : cap;
        if (n == 0 || !read(off_, buf, n)) {
            state_ = n == 0 ? State::DONE : State::FAILED;
            return state_;
        }
        sc_.feed(buf, n);
        off_ += (uint32_t)n;
        if (sc_.found() || off_ >= size_) state_ = State::DONE;
        return state_;
    }

    State state() const { return state_; }
    uint32_t offset() const { return off_; }
    bool found() const { return sc_.found(); }
    const FwIdent& ident() const { return sc_.ident(); }

private:
    IdentScanner sc_;
    uint32_t size_ = 0;
    uint32_t off_ = 0;
    State state_ = State::IDLE;
};
