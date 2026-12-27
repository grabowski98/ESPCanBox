// Whether a received program may be switched to: the checks of the FwIdent marker, one place for the upload over
// Wi-Fi (src/net/ota.cpp, step E) and over the USB console (usb_ota.cpp). Tested: test_host/ota_accept.cpp.
//
// The order decides which refusal is reported: wrong_product -> no_net -> wrong_board -> mode_change -> ap_only.
// Over USB there are no consents: every difference below is refused.
//
// This guards against a mistake (the wrong file), not against a crafted file: the marker is not signed. It does not
// decide which frames may be sent either: that is the allow list of the program (tx_allowlist), and every accepted
// program starts with CAN transmit disarmed.
#pragma once
#include <stdint.h>

#include "fw_ident.h"
#include "fw_variant.h"

namespace otaaccept {

// Both programs can transmit on CAN, but not the same set of frames (15B only / with 1A9 / with the release frame, or
// an own profile). A different canTx is a mode change already (fwIdentModeChange). Not known (variant byte 0, images
// up to 2.1.0) = no difference reported, as before.
inline bool otherFrames(const FwIdent& running, const FwIdent& file) {
    if (running.canTx == 0 || file.canTx == 0) return false;
    if (fwvariant::board(running.variant) == fwvariant::BOARD_UNKNOWN ||
        fwvariant::board(file.variant) == fwvariant::BOARD_UNKNOWN) return false;
    const uint8_t FRAMES = 0x3C;   // transmit extras, generic and own profile (fw_variant.h)
    return (running.variant & FRAMES) != (file.variant & FRAMES);
}

// Built for another board (other pins). Not known on either side = no difference reported.
inline bool otherBoard(const FwIdent& running, const FwIdent& file) {
    const uint8_t a = fwvariant::board(running.variant), b = fwvariant::board(file.variant);
    return a != fwvariant::BOARD_UNKNOWN && b != fwvariant::BOARD_UNKNOWN && a != b;
}

struct Consents {
    bool force = false;    // force=1: an image without the network panel
    bool board = false;    // board=1: an image for another board
    bool mode = false;     // mode=1: another operating mode, CAN transmit capability or set of transmitted frames
    bool peerAp = false;   // the client is on the device's own network
};

struct Verdict {
    uint16_t code = 0;             // 0 = accepted; otherwise the HTTP code of the refusal
    const char* err = "";          // error word; over USB "#ota err <word>"
    const char* detail = nullptr;  // "frames" when only the set of transmitted frames differs
    bool modeMark = false;         // accepted with a change of mode or canTx: the program confirms itself at once
};

// 'file' = the marker found in the image, nullptr = none.
inline Verdict check(const FwIdent& running, const FwIdent* file, const char* product, const Consents& c) {
    Verdict v;
    auto refuse = [&v](uint16_t code, const char* err, const char* detail) {
        v.code = code;
        v.err = err;
        v.detail = detail;
        return v;
    };
    if (file == nullptr || !fwIdentAcceptable(*file, product, false)) return refuse(400, "wrong_product", nullptr);
    if (file->net == 0 && !c.force) return refuse(409, "no_net", nullptr);
    if (otherBoard(running, *file) && !c.board) return refuse(409, "wrong_board", nullptr);
    const bool modeChange = fwIdentModeChange(running, file->mode, file->canTx);
    const bool frames = otherFrames(running, *file);
    const char* detail = !modeChange && frames ? "frames" : nullptr;
    if ((modeChange || frames) && !c.mode) return refuse(409, "mode_change", detail);
    // Only from the device's own network, like "cantx on" (even after "wifi lan on"; review 19.11.2026).
    if ((modeChange || frames) && !c.peerAp) return refuse(403, "ap_only", detail);
    // Another set of frames alone keeps the automatic rollback: going back to the previous set is harmless
    // (disarmed), while an operating mode must not come back by itself after the wiring was changed.
    v.modeMark = modeChange;
    return v;
}

}  // namespace otaaccept
