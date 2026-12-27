// Host test: when POST /api/restart is accepted (lib/core/restart_rules.h), over Wi-Fi and over the USB "api" line.
//
// Run: bash tools/run_host_tests.sh (README.md, section on tests on recordings).
#include <cstdio>
#include <cstring>

#include "restart_rules.h"

static int failures = 0;
static int checks = 0;

static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "OK  " : "FAIL", what);
    checks++;
    if (!ok) failures++;
}

using restartrules::Decision;
using restartrules::Inputs;
using restartrules::Motion;

static bool is(const Inputs& in, uint16_t code, const char* err, const char* detail = nullptr) {
    const Decision d = restartrules::decide(in);
    return d.code == code && std::strcmp(d.err, err) == 0 &&
           (detail == nullptr ? d.detail == nullptr : d.detail != nullptr && std::strcmp(d.detail, detail) == 0);
}

int main() {
    Inputs base;
    base.haveSnapshot = true;
    base.peerAp = true;
    base.parked = true;

    for (int usb = 0; usb < 2; usb++) {
        std::printf("--- %s: common refusals ---\n", usb ? "USB" : "Wi-Fi");
        Inputs in = base;
        in.usb = usb != 0;
        check(is(in, 0, ""), "parked, ignition off: allowed");
        in.carBusy = true;
        check(is(in, 409, "car_busy"), "reverse / sensors: car_busy");
        in.runningPending = true;
        check(is(in, 409, "ota_pending"), "new program not confirmed: ota_pending first");
        in.haveSnapshot = false;
        check(is(in, 503, "not_ready"), "no snapshot: not_ready first");
        in = base;
        in.usb = usb != 0;
        in.armsTx = true;
        check(is(in, 0, ""), "saved arming, own network: allowed");
        in.peerAp = false;
        check(is(in, 403, "ap_only"), "saved arming, home network: ap_only");
    }

    std::printf("--- USB: only while the car stands ---\n");
    Inputs u = base;
    u.usb = true;
    u.motion = Motion::MOVING;
    check(is(u, 409, "not_parked", "moving"), "moving wins over a parked state: refused");
    u.parked = false;
    check(is(u, 409, "not_parked", "moving"), "moving: refused");
    u.motion = Motion::UNKNOWN;
    check(is(u, 409, "not_parked", "unknown"), "not known to be parked, no speed (ignition on, or a profile without ignition): refused");
    u.motion = Motion::STANDING;
    check(is(u, 0, ""), "ignition on, standing: allowed (waits for the ignition off)");
    u.carBusy = true;
    u.motion = Motion::MOVING;
    check(is(u, 409, "car_busy"), "car_busy before not_parked");

    std::printf("--- Wi-Fi: no new refusal ---\n");
    Inputs w = base;
    w.parked = false;
    w.motion = Motion::MOVING;
    check(is(w, 0, ""), "moving: accepted as before (waits for the ignition off)");

    std::printf("--- upload of a program (Wi-Fi and USB) ---\n");
    using restartrules::holdDetail;
    using restartrules::uploadHold;
    const char* h = uploadHold(false, Motion::MOVING);
    check(h != nullptr && std::strcmp(h, "not_parked") == 0 && std::strcmp(holdDetail(h), "moving") == 0, "moving: not_parked, moving");
    h = uploadHold(true, Motion::MOVING);
    check(h != nullptr && std::strcmp(h, "car_busy") == 0 && holdDetail(h) == nullptr, "reverse / sensors: car_busy first");
    check(uploadHold(false, Motion::STANDING) == nullptr, "standing: allowed");
    check(uploadHold(false, Motion::UNKNOWN) == nullptr && holdDetail(nullptr) == nullptr, "not known: allowed (rescue upload, profile without a speed)");

    std::printf("\n%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
