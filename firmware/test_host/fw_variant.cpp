// Host test: firmware variant name from the FwIdent marker (lib/core/fw_variant.h). Every environment of
// platformio.ini must give its own name (the updater picks the release file "<env>-<version>.bin" by it), plus the
// experimental transmit builds and an image up to 2.1.0 (variant byte 0 = not known).
//
// Run: bash tools/run_host_tests.sh (README.md, section on tests on recordings).
#include <cstdio>
#include <cstring>

#include "fw_variant.h"

static int failures = 0;
static int checks = 0;

static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "OK  " : "FAIL", what);
    checks++;
    if (!ok) failures++;
}

struct Case {
    const char* env;
    bool decoder, net;
    uint8_t canTx, board, txExtra;
    bool generic, custom;
};

int main() {
    using namespace fwvariant;
    const Case cases[] = {
        {"listen", false, false, 0, BOARD_PROTO_V1, 0, false, false},
        {"decoder", true, false, 0, BOARD_PROTO_V1, 0, false, false},
        {"listen_wifi", false, true, 0, BOARD_PROTO_V1, 0, false, false},
        {"decoder_wifi", true, true, 0, BOARD_PROTO_V1, 0, false, false},
        {"decoder_tx_wifi", true, true, 1, BOARD_PROTO_V1, 0, false, false},
        {"listen_generic_wifi", false, true, 0, BOARD_PROTO_V1, 0, true, false},
        {"listen_wifi_v2", false, true, 0, BOARD_V2, 0, false, false},
        {"decoder_wifi_v2", true, true, 0, BOARD_V2, 0, false, false},
        {"decoder_tx_wifi_v2", true, true, 1, BOARD_V2, 0, false, false},
        {"decoder_tx1a9_wifi_v2", true, true, 1, BOARD_V2, TX_EXTRA_1A9, false, false},
        {"decoder_tx1a9r_wifi_v2", true, true, 1, BOARD_V2, TX_EXTRA_1A9_RELEASE, false, false},
        {"listen_custom_wifi_other", false, true, 0, BOARD_OTHER, 0, false, true},
    };
    std::printf("--- every environment has its own name ---\n");
    char out[40];
    for (const Case& c : cases) {
        const uint8_t v = pack(c.board, c.txExtra, c.generic, c.custom);
        const bool ok = name(c.decoder, c.net, c.canTx, v, out, sizeof(out)) && std::strcmp(out, c.env) == 0;
        char what[96];
        std::snprintf(what, sizeof(what), "%s (got \"%s\")", c.env, out);
        check(ok, what);
    }
    std::printf("--- edge cases ---\n");
    check(!name(true, true, 1, 0, out, sizeof(out)) && out[0] == 0, "variant byte 0 (image up to 2.1.0): not known, empty");
    check(name(true, true, 0, pack(BOARD_V2, TX_EXTRA_1A9, false, false), out, sizeof(out)) &&
              std::strcmp(out, "decoder_wifi_v2") == 0,
          "1A9 bits without canTx are ignored");
    check(!name(true, true, 1, pack(BOARD_V2, 0, false, false), out, 8) && out[0] == 0, "buffer too small: false, empty");
    check(std::strcmp(boardName(pack(BOARD_V2, 0, false, false)), "v2") == 0 &&
              std::strcmp(boardName(pack(BOARD_PROTO_V1, 0, false, false)), "proto_v1") == 0 && boardName(0)[0] == 0,
          "board names v2, proto_v1, empty when not known");
    std::printf("fw_variant: %d checks, %d errors\n", checks, failures);
    return failures ? 1 : 0;
}
