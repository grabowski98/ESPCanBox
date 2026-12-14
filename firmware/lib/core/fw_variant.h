// Firmware variant: which build of the firmware an image is, as one name equal to the PlatformIO environment
// (and so to the release file names "<env>-<version>.bin"): "decoder_wifi", "decoder_tx_wifi_v2", ...
// An updater (web panel, tablet app) picks the image of exactly the same variant as the running one: a board with
// the "full" transmit build is updated with the same full build, a basic one with the basic build.
//
// The data comes from the FwIdent marker (fw_ident.h): mode, net, canTx and the byte "variant" (until 2.1.0 a
// reserved byte, always 0 = not known). Bits of "variant":
//   0-1  board: 0 not known (image up to 2.1.0), 1 proto_v1, 2 v2, 3 another board (BOARD=CUSTOM)
//   2-3  transmit extras on top of 15B: 0 none, 1 frame 1A9 (CAN_TX_EXPERIMENTAL=1), 2 1A9 and the release frame
//        after a press (CAN_TX_1A9_RELEASE=1)
//   4    car profile "generic" (listen_generic_wifi)
//   5    own car profile or radio protocol (CUSTOM): never a release image
// Older firmware ignores the byte, so the marker stays compatible both ways. The web panel computes the same name
// in JavaScript (web/app.js, LOGIC.fwVariant); test_host/fw_variant.cpp and tools/test_panel_logic.js check both
// against the environment names of platformio.ini.
// Logic only, no hardware.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

namespace fwvariant {

const uint8_t BOARD_UNKNOWN = 0, BOARD_PROTO_V1 = 1, BOARD_V2 = 2, BOARD_OTHER = 3;
const uint8_t TX_EXTRA_NONE = 0, TX_EXTRA_1A9 = 1, TX_EXTRA_1A9_RELEASE = 2;

constexpr uint8_t pack(uint8_t board, uint8_t txExtra, bool generic, bool custom) {
    return (uint8_t)((board & 3) | ((txExtra & 3) << 2) | (generic ? 0x10 : 0) | (custom ? 0x20 : 0));
}
inline uint8_t board(uint8_t v) { return v & 3; }
inline uint8_t txExtra(uint8_t v) { return (v >> 2) & 3; }

inline const char* boardName(uint8_t v) {
    switch (board(v)) {
        case BOARD_PROTO_V1: return "proto_v1";
        case BOARD_V2: return "v2";
        case BOARD_OTHER: return "other";
        default: return "";
    }
}

// Environment name into out (zero-terminated). false = not known (image before the variant byte) or cap too small;
// out is then "".
inline bool name(bool decoder, bool net, uint8_t canTx, uint8_t variant, char* out, size_t cap) {
    if (cap == 0) return false;
    out[0] = 0;
    if (board(variant) == BOARD_UNKNOWN) return false;
    const uint8_t ex = txExtra(variant);
    const char* tx = canTx == 0 ? "" : ex == TX_EXTRA_1A9 ? "_tx1a9" : ex == TX_EXTRA_1A9_RELEASE ? "_tx1a9r" : "_tx";
    const char* bd = board(variant) == BOARD_V2 ? "_v2" : board(variant) == BOARD_OTHER ? "_other" : "";
    // Joined by hand, not with snprintf: g++ warns (-Wformat-truncation) about the deliberate small-cap call.
    const char* parts[] = {decoder ? "decoder" : "listen", tx,         (variant & 0x10) ? "_generic" : "",
                           (variant & 0x20) ? "_custom" : "", net ? "_wifi" : "", bd};
    size_t pos = 0;
    for (const char* s : parts) {
        for (; *s; s++) {
            if (pos + 1 >= cap) {
                out[0] = 0;
                return false;
            }
            out[pos++] = *s;
        }
    }
    out[pos] = 0;
    return true;
}

}  // namespace fwvariant
