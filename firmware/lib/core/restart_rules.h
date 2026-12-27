// POST /api/restart without hardware: when the device accepts it, and when an upload is held back because of the car.
// Shared by the panel over Wi-Fi and the USB "api"
// line (src/net/api_handlers.cpp). Tested: test_host/restart_rules.cpp.
//
// Accepting only schedules the restart: it still waits until the radio has no ACC and the car does not need the
// device (net.cpp, netRestartDue). Over USB there is one more rule: only while the car stands. The caller of the USB
// line says that it is the tablet app (api_line.h, RESTART_BODY); that is a guard against forwarding a panel
// request by mistake, not a login.
#pragma once
#include <stdint.h>

namespace restartrules {

enum class Motion : uint8_t { UNKNOWN, STANDING, MOVING };   // from a fresh speed frame of the car

struct Inputs {
    bool haveSnapshot = false;    // a state snapshot exists
    bool runningPending = false;  // the running program awaits confirmation: a restart would roll it back
    bool armsTx = false;          // CAN transmit arming saved but not active: this restart would activate it
    bool peerAp = false;          // the client is on the device's own network (USB counts as such)
    bool carBusy = false;         // reverse gear or active parking sensors
    bool usb = false;             // asked over the USB "api" line
    bool parked = false;          // known to be parked without a speed: ignition OFF from a fresh frame, or a silent bus
    Motion motion = Motion::UNKNOWN;
};

struct Decision {
    uint16_t code = 0;            // 0 = allowed (the caller then takes the update claim: 409 restart_pending)
    const char* err = "";
    const char* detail = nullptr;
};

inline Decision decide(const Inputs& in) {
    if (!in.haveSnapshot) return {503, "not_ready", nullptr};
    if (in.runningPending) return {409, "ota_pending", nullptr};
    if (in.armsTx && !in.peerAp) return {403, "ap_only", nullptr};
    if (in.carBusy) return {409, "car_busy", nullptr};
    if (in.usb && in.motion == Motion::MOVING) return {409, "not_parked", "moving"};
    // No speed: only a known parked state counts. "No ignition signal" is not "ignition off": many car profiles
    // do not decode the ignition at all.
    if (in.usb && !in.parked && in.motion != Motion::STANDING) return {409, "not_parked", "unknown"};
    return {};
}

// Upload of a program (Wi-Fi and USB), at its start and while it is written: why it may not go on now, nullptr = it
// may. Only a car known to be moving is refused. An unknown motion is not: the car profile may have no speed, and a
// rescue upload must stay possible (the tablet app asks the driver then).
inline const char* uploadHold(bool carBusy, Motion motion) {
    return carBusy ? "car_busy" : motion == Motion::MOVING ? "not_parked" : nullptr;
}
// "detail" of a refusal by uploadHold: only not_parked has one.
inline const char* holdDetail(const char* hold) { return hold != nullptr && hold[0] == 'n' ? "moving" : nullptr; }

}  // namespace restartrules
