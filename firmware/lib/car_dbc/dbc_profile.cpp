#include "dbc_profile.h"

namespace dbccar {

namespace {

const uint8_t DOOR_BITS[DOOR_COUNT] = {
    vehicle::DOOR_DRIVER, vehicle::DOOR_PASSENGER, vehicle::DOOR_REAR_LEFT, vehicle::DOOR_REAR_RIGHT, vehicle::DOOR_BOOT,
};

}  // namespace

// Reverse only: these sources give no ignition signal, so the ignition stays OFF (as with the generic profile:
// ACC never on). The reverse state still reaches the panel's signal check and the "[car] reverse" line.
bool decodeBody(const DbcSpec& s, const CanFrame& f, vehicle::BodyState& out, bool& haveReverse) {
    bool r = false;
    if (!dbc::equals(f, s.reverse.sig, s.reverse.on, r)) return false;
    out = vehicle::BodyState();
    out.reverseGear = r;
    haveReverse = true;
    return true;
}

bool decodeDoors(const DbcSpec& s, const CanFrame& f, vehicle::DoorState& io) {
    bool any = false;
    for (uint8_t i = 0; i < DOOR_COUNT; i++) {
        bool open = false;
        if (!dbc::equals(f, s.doors[i].sig, s.doors[i].on, open)) continue;
        if (open) io.open = (uint8_t)(io.open | DOOR_BITS[i]);
        else io.open = (uint8_t)(io.open & ~DOOR_BITS[i]);
        any = true;
    }
    if (!any) return false;
    io.valid = true;
    io.anyOpen = io.open != 0;
    return true;
}

bool decodeLights(const DbcSpec& s, const CanFrame& f, bool& on) {
    return dbc::equals(f, s.lights.sig, s.lights.on, on);
}

bool decodeSpeed(const DbcSpec& s, const CanFrame& f, uint16_t& centiKmh) {
    if (!dbc::present(f, s.speed) || s.speedDiv == 0) return false;
    const uint32_t r = dbc::raw(f, s.speed);
    // All bits set = "no value" (the usual convention, and what frame 0B6 of the reference car does): not a speed.
    // Taken as one, it would mean "the car moves" for good and block every program upload.
    if (r == (s.speed.len >= 32 ? 0xFFFFFFFFu : (1u << s.speed.len) - 1)) return false;
    const uint64_t v = (uint64_t)r * s.speedMul / s.speedDiv;
    centiKmh = v > 0xFFFF ? 0xFFFF : (uint16_t)v;
    return true;
}

bool decodeOutsideTemp(const DbcSpec& s, const CanFrame& f, vehicle::OutsideTemp& out) {
    if (!dbc::present(f, s.temp) || s.tempDiv == 0) return false;
    const int32_t v = (int32_t)dbc::raw(f, s.temp) * s.tempMul / s.tempDiv + s.tempOffset;
    out.valid = true;
    out.halfDegC = (int16_t)v;
    return true;
}

}  // namespace dbccar
