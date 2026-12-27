// Host test: which received program may be switched to (lib/core/ota_accept.h), over Wi-Fi with consents and over
// USB without any. The table goes through every pair of variants, so a pair that is let through by mistake shows up.
//
// Run: bash tools/run_host_tests.sh (README.md, section on tests on recordings).
#include <cstdio>
#include <cstring>

#include "ota_accept.h"

static int failures = 0;
static int checks = 0;

static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "OK  " : "FAIL", what);
    checks++;
    if (!ok) failures++;
}

static FwIdent ident(uint8_t mode, uint8_t net, uint8_t canTx, uint8_t variant) {
    FwIdent id;
    std::memset(&id, 0, sizeof(id));
    std::strncpy(id.product, "test", sizeof(id.product) - 1);
    std::strncpy(id.version, "2.10.0", sizeof(id.version) - 1);
    id.mode = mode;
    id.net = net;
    id.canTx = canTx;
    id.variant = variant;
    return id;
}

using namespace fwvariant;
using otaaccept::Consents;
using otaaccept::Verdict;

static bool is(const Verdict& v, uint16_t code, const char* err, const char* detail = nullptr) {
    return v.code == code && std::strcmp(v.err, err) == 0 &&
           (detail == nullptr ? v.detail == nullptr : v.detail != nullptr && std::strcmp(v.detail, detail) == 0);
}

int main() {
    const uint8_t V2 = pack(BOARD_V2, TX_EXTRA_NONE, false, false);
    const uint8_t V2_1A9 = pack(BOARD_V2, TX_EXTRA_1A9, false, false);
    const uint8_t V2_1A9R = pack(BOARD_V2, TX_EXTRA_1A9_RELEASE, false, false);
    const uint8_t V1_1A9R = pack(BOARD_PROTO_V1, TX_EXTRA_1A9_RELEASE, false, false);
    const FwIdent run = ident(1, 1, 1, V2_1A9R);
    Consents none, ap, lan;
    ap.peerAp = true;
    ap.mode = true;
    lan.mode = true;
    auto to = [&run](const FwIdent& f, const Consents& c) { return otaaccept::check(run, &f, "test", c); };

    std::printf("--- the same build ---\n");
    check(to(ident(1, 1, 1, V2_1A9R), none).code == 0 && !to(ident(1, 1, 1, V2_1A9R), none).modeMark,
          "same variant: accepted without consents, automatic rollback kept");

    std::printf("--- another set of transmitted frames ---\n");
    check(is(to(ident(1, 1, 1, V2), none), 409, "mode_change", "frames"), "1A9r -> 15B only: mode_change");
    check(is(to(ident(1, 1, 1, V2_1A9), none), 409, "mode_change", "frames"), "1A9r -> 1A9: mode_change");
    check(is(to(ident(1, 1, 1, V2), lan), 403, "ap_only", "frames"), "mode=1 from the home network: ap_only");
    check(to(ident(1, 1, 1, V2), ap).code == 0, "mode=1 from the device's own network: accepted");
    check(!to(ident(1, 1, 1, V2), ap).modeMark, "accepted, and the automatic rollback stays");
    check(is(to(ident(1, 1, 1, pack(BOARD_V2, TX_EXTRA_1A9_RELEASE, false, true)), none), 409, "mode_change", "frames"),
          "own profile: mode_change");
    check(is(to(ident(1, 1, 1, pack(BOARD_V2, 3, false, false)), none), 409, "mode_change", "frames"),
          "unknown extras value 3: mode_change");
    const FwIdent basic = ident(1, 1, 1, V2);
    const FwIdent fullFile = ident(1, 1, 1, V2_1A9R);
    check(is(otaaccept::check(basic, &fullFile, "test", none), 409, "mode_change", "frames"), "15B only -> 1A9r: mode_change");

    std::printf("--- mode and canTx, as before ---\n");
    check(is(to(ident(1, 1, 0, V2), none), 409, "mode_change"), "to a program without transmit: mode_change");
    check(is(to(ident(0, 1, 1, V2_1A9R), none), 409, "mode_change"), "other mode: mode_change");
    check(is(to(ident(0, 1, 1, V2_1A9R), lan), 403, "ap_only"), "other mode from the home network: ap_only");
    check(to(ident(1, 1, 0, V2), ap).code == 0 && to(ident(1, 1, 0, V2), ap).modeMark, "with mode=1: accepted, confirms at once");
    const FwIdent quiet = ident(1, 1, 0, V2);
    const FwIdent quietExtras = ident(1, 1, 0, V2_1A9);
    check(otaaccept::check(quiet, &quietExtras, "test", none).code == 0, "extras bits without canTx on both sides: ignored");

    std::printf("--- another board ---\n");
    check(is(to(ident(1, 1, 1, V1_1A9R), none), 409, "wrong_board"), "proto_v1 file on v2: wrong_board");
    check(is(to(ident(1, 1, 1, V1_1A9R), ap), 409, "wrong_board"), "mode=1 is not a consent for the board");
    Consents b = none;
    b.board = true;
    check(to(ident(1, 1, 1, V1_1A9R), b).code == 0, "board=1: accepted");
    check(is(to(ident(1, 1, 1, pack(BOARD_PROTO_V1, 0, false, false)), b), 409, "mode_change", "frames"),
          "board=1 is not a consent for other frames");
    check(is(otaaccept::check(quiet, &fullFile, "test", b), 409, "mode_change"), "board=1 is not a consent for transmitting");

    std::printf("--- images up to 2.1.0 (variant 0): nothing new is asked ---\n");
    check(to(ident(1, 1, 1, 0), none).code == 0, "old file: accepted as before");
    check(is(to(ident(1, 1, 0, 0), none), 409, "mode_change"), "old file without transmit: mode_change as before");

    std::printf("--- order ---\n");
    check(is(otaaccept::check(run, nullptr, "test", ap), 400, "wrong_product"), "no marker: wrong_product");
    FwIdent other = ident(0, 0, 0, V1_1A9R);
    std::strncpy(other.product, "other", sizeof(other.product) - 1);
    check(is(to(other, ap), 400, "wrong_product"), "other product first");
    check(is(to(ident(0, 0, 0, V1_1A9R), none), 409, "no_net"), "no panel before the board");
    check(is(to(ident(0, 1, 0, V1_1A9R), none), 409, "wrong_board"), "board before the mode");

    std::printf("--- every pair of transmitting variants without consents ---\n");
    int accepted = 0, wrong = 0;
    for (int r = 0; r < 64; r++) {
        for (int f = 0; f < 64; f++) {
            const FwIdent a = ident(1, 1, 1, (uint8_t)r), c = ident(1, 1, 1, (uint8_t)f);
            const bool ok = otaaccept::check(a, &c, "test", none).code == 0;
            const bool want = r == f || (r & 3) == 0 || (f & 3) == 0;
            accepted += ok;
            wrong += ok != want;
        }
    }
    std::printf("accepted %d of 4096\n", accepted);
    check(wrong == 0, "accepted only when equal, or when one side does not know its variant");

    std::printf("\n%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
