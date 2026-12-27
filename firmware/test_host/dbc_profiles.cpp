// Host test: the DBC signal reader (lib/core/dbc_signal.h) and the experimental car profiles built on it
// (lib/car_dbc). Frames are written by hand, byte by byte, from the bit layout named in the source line
// (e.g. "SG_ SPEED : 47|16@0" = bytes 5..6, high byte first), so the test does not reuse the reader's algorithm.
//   dbc_profiles
#include <cstdio>
#include <cstring>

#include "dbc_signal.h"
#include "profile_choice.h"
#include "profiles_dbc.h"

namespace {

int g_bad = 0;

void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) g_bad++;
}

CanFrame frame(uint16_t id, uint8_t len, const uint8_t* d) {
    CanFrame f;
    f.id = id;
    f.len = len;
    std::memcpy(f.data, d, len);
    return f;
}

CanFrame frame8(uint16_t id, uint8_t b0 = 0, uint8_t b1 = 0, uint8_t b2 = 0, uint8_t b3 = 0, uint8_t b4 = 0,
                uint8_t b5 = 0, uint8_t b6 = 0, uint8_t b7 = 0) {
    const uint8_t d[8] = {b0, b1, b2, b3, b4, b5, b6, b7};
    return frame(id, 8, d);
}

// ---------- the reader ----------
void readerTests() {
    const CanFrame f = frame8(0x100, 0xAB, 0xCD, 0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC);
    // Intel 16 bits from bit 32: bytes 4, 5, low byte first.
    check(dbc::raw(f, DbcSignal{0x100, 32, 16, false}) == 0x7856, "intel 16 at 32 = bytes 4-5 little endian");
    // Motorola 16 bits, MSB at bit 23 (byte 2 bit 7): bytes 2, 3, high byte first.
    check(dbc::raw(f, DbcSignal{0x100, 23, 16, true}) == 0x1234, "motorola 16 at 23 = bytes 2-3 big endian");
    // Motorola 12 bits from bit 7: byte 0 and the high nibble of byte 1.
    check(dbc::raw(f, DbcSignal{0x100, 7, 12, true}) == 0xABC, "motorola 12 at 7 = byte 0 + high nibble of byte 1");
    // Intel 12 bits from bit 16: byte 2 and the low nibble of byte 3.
    check(dbc::raw(f, DbcSignal{0x100, 16, 12, false}) == 0x412, "intel 12 at 16 = byte 2 + low nibble of byte 3");
    // Motorola 6 bits, MSB at bit 13: byte 1 bits 5..0.
    check(dbc::raw(f, DbcSignal{0x100, 13, 6, true}) == (0xCD & 0x3F), "motorola 6 at 13 = byte 1 bits 5-0");
    // Intel 15 bits from bit 17: bytes 2..3 shifted right by one.
    check(dbc::raw(f, DbcSignal{0x100, 17, 15, false}) == (0x3412u >> 1), "intel 15 at 17");
    // One bit: both orders read the same bit.
    check(dbc::raw(f, DbcSignal{0x100, 63, 1, true}) == 1 && dbc::raw(f, DbcSignal{0x100, 62, 1, false}) == 0,
          "single bits 63 and 62 of byte 7 (BC)");
    // A signal across bytes 3..4, Motorola 9 bits from bit 24 (byte 3 bit 0, then byte 4 bits 7..0).
    check(dbc::raw(f, DbcSignal{0x100, 24, 9, true}) == ((0u << 8) | 0x56), "motorola 9 at 24 crosses into byte 4");
    // Absent, other frame, too short, malformed.
    check(!dbc::present(f, DbcSignal{}), "id 0 = no signal");
    check(!dbc::present(f, DbcSignal{0x101, 0, 8, false}), "other frame");
    check(!dbc::present(frame(0x100, 5, f.data), DbcSignal{0x100, 40, 8, false}), "frame too short (needs byte 5)");
    check(dbc::present(frame(0x100, 6, f.data), DbcSignal{0x100, 40, 8, false}), "frame just long enough");
    check(!dbc::present(f, DbcSignal{0x100, 56, 16, false}), "intel running past byte 7");
    check(!dbc::present(f, DbcSignal{0x100, 56, 16, true}), "motorola running past byte 7");
    check(!dbc::present(f, DbcSignal{0x100, 0, 33, false}), "longer than 32 bits");
    check(!dbc::present(f, DbcSignal{0x100, 0, 0, false}), "zero length");
    check(dbc::raw(frame(0x100, 2, f.data), DbcSignal{0x100, 32, 16, false}) == 0, "raw of a missing signal = 0");
}

// ---------- profiles ----------
struct Expect {
    bool reverse;                 // the frame must give reverse = true
    uint8_t doors;                // expected DOOR_* bits after the door frames
    bool lights;
    uint16_t centiKmh;
    int16_t halfDegC;
};

void doorsFrom(const vehicle::CarProfile& p, const CanFrame& f, vehicle::DoorState& d, bool& any) {
    if (p.decodeDoors && p.decodeDoors(f, d)) any = true;
}

void common(const vehicle::CarProfile& p) {
    char what[160];
    std::snprintf(what, sizeof(what), "%s: experimental, listen only, no 12 V outputs, described", p.id);
    check(p.experimental && !p.powerOutputs && p.txAllow == nullptr && p.txAllowCount == 0 && p.title && p.bus &&
              p.source && profchoice::validId(p.id, std::strlen(p.id)) && profchoice::bitrateAllowed(p.canBitrate) &&
              p.decodeParking == nullptr && p.keyRemapDefaultCount == 0,
          what);
}

void reverseOn(const vehicle::CarProfile& p, const CanFrame& on, const CanFrame& off) {
    char what[160];
    vehicle::BodyState b;
    const bool a = p.decodeBody && p.decodeBody(on, b) && b.reverseGear;
    vehicle::BodyState c;
    const bool z = p.decodeBody && p.decodeBody(off, c) && !c.reverseGear;
    std::snprintf(what, sizeof(what), "%s: reverse on %03X, off with the other value", p.id, (unsigned)on.id);
    check(a && z, what);
}

void lightsOn(const vehicle::CarProfile& p, const CanFrame& on) {
    char what[160];
    bool l = false;
    std::snprintf(what, sizeof(what), "%s: lights on from %03X", p.id, (unsigned)on.id);
    check(p.decodeLights && p.decodeLights(on, l) && l, what);
    CanFrame off = on;
    std::memset(off.data, 0, sizeof(off.data));
    bool l2 = true;
    std::snprintf(what, sizeof(what), "%s: lights off with zeros", p.id);
    check(p.decodeLights(off, l2) && !l2, what);
}

void speedIs(const vehicle::CarProfile& p, const CanFrame& f, uint16_t centi) {
    char what[160];
    uint16_t v = 0;
    std::snprintf(what, sizeof(what), "%s: speed %u.%02u km/h from %03X", p.id, centi / 100, centi % 100, (unsigned)f.id);
    check(p.decodeSpeed && p.decodeSpeed(f, v) && v == centi, what);
    CanFrame none = f;                       // all bits set: no value, the last speed is left alone
    std::memset(none.data, 0xFF, sizeof(none.data));
    v = 1234;
    std::snprintf(what, sizeof(what), "%s: speed with all bits set = no value", p.id);
    check(!p.decodeSpeed(none, v) && v == 1234, what);
}

void tempIs(const vehicle::CarProfile& p, const CanFrame& f, int16_t half) {
    char what[160];
    vehicle::OutsideTemp t;
    std::snprintf(what, sizeof(what), "%s: outside temperature %d half degrees from %03X", p.id, half, (unsigned)f.id);
    check(p.decodeOutsideTemp && p.decodeOutsideTemp(f, t) && t.valid && t.halfDegC == half, what);
}

void doorsAre(const vehicle::CarProfile& p, const CanFrame* fs, size_t n, uint8_t bits) {
    char what[160];
    vehicle::DoorState d;
    bool any = false;
    for (size_t i = 0; i < n; i++) doorsFrom(p, fs[i], d, any);
    std::snprintf(what, sizeof(what), "%s: doors 0x%02X", p.id, bits);
    check(any && d.valid && d.open == bits && d.anyOpen == (bits != 0), what);
    // Closing all again (zeros in the same frames).
    vehicle::DoorState z = d;
    for (size_t i = 0; i < n; i++) {
        CanFrame c = fs[i];
        std::memset(c.data, 0, sizeof(c.data));
        p.decodeDoors(c, z);
    }
    std::snprintf(what, sizeof(what), "%s: doors closed again", p.id);
    check(z.valid && z.open == 0 && !z.anyOpen, what);
}

const uint8_t ALL4 = vehicle::DOOR_DRIVER | vehicle::DOOR_PASSENGER | vehicle::DOOR_REAR_LEFT | vehicle::DOOR_REAR_RIGHT;
const uint8_t ALL5 = ALL4 | vehicle::DOOR_BOOT;

void profileTests() {
    // PSA AEE2004 (PSA-RE LS.CONF): 0F6 byte 8 bit 7 reverse, byte 1 bits 4-3 MAIN_STATUS, bits 1-0 POWERTRAIN,
    // byte 7 filtered temperature x0.5 -40; 220 byte 1 bits 7..3 doors; 128 byte 5 bit 6 low beam; 0B6 bytes 3-4 speed.
    {
        const vehicle::CarProfile& p = kCarPsaAee2004;
        common(p);
        check(std::strcmp(p.id, "psa_aee2004") == 0 && p.canBitrate == 125000, "psa_aee2004: LS 125 kbit/s");
        reverseOn(p, frame8(0x0F6, 0x08, 0, 0, 0, 0, 0, 0, 0x80), frame8(0x0F6, 0x08, 0, 0, 0, 0, 0, 0, 0x00));
        vehicle::BodyState b;
        check(p.decodeBody(frame8(0x0F6, 0x0A, 0, 0, 0, 0, 0, 0, 0), b) && b.ignition == vehicle::Ignition::ENGINE &&
                  b.ignitionRaw == 0x0A,
              "psa_aee2004: MAIN_STATUS 1 + POWERTRAIN 2 = engine");
        check(p.decodeBody(frame8(0x0F6, 0x08, 0, 0, 0, 0, 0, 0, 0), b) && b.ignition == vehicle::Ignition::ON,
              "psa_aee2004: MAIN_STATUS 1 = ignition on");
        check(p.decodeBody(frame8(0x0F6, 0x00, 0, 0, 0, 0, 0, 0, 0), b) && b.ignition == vehicle::Ignition::OFF,
              "psa_aee2004: MAIN_STATUS 0 = off");
        check(p.decodeBody(frame8(0x0F6, 0x10, 0, 0, 0, 0, 0, 0, 0), b) && b.ignition == vehicle::Ignition::TRANSITION,
              "psa_aee2004: MAIN_STATUS 2 (starter) = transition");
        const uint8_t d220[2] = {0xF8, 0x00};
        const CanFrame doors[1] = {frame(0x220, 2, d220)};
        doorsAre(p, doors, 1, ALL5);
        lightsOn(p, frame8(0x128, 0, 0, 0, 0, 0x40));
        speedIs(p, frame8(0x0B6, 0, 0, 0x27, 0x10), 10000);
        tempIs(p, frame8(0x0F6, 0, 0, 0, 0, 0, 0, 0x5A, 0), (int16_t)(0x5A - 80));   // 45 * 0.5 - 40 = 5 C
        check(p.keyCount == 6 && p.keys[0].canId == 0x21F, "psa_aee2004: 6 keys in 21F");
    }
    // PSA AEE2010 HS (opendbc psa_aee2010_r3): 412 bit 2 reverse (Intel), bits 51 / 52 doors.
    {
        const vehicle::CarProfile& p = kCarPsaAee2010Hs;
        common(p);
        reverseOn(p, frame8(0x412, 0x04), frame8(0x412, 0x00));
        const CanFrame doors[1] = {frame8(0x412, 0, 0, 0, 0, 0, 0, 0x18)};   // bits 51, 52 = byte 6 bits 3, 4
        doorsAre(p, doors, 1, vehicle::DOOR_DRIVER | vehicle::DOOR_PASSENGER);
        speedIs(p, frame8(0x38D, 0x27, 0x10), 10000);                        // 38D bytes 0-1 x0.01
        tempIs(p, frame8(0x5B2, 0, 0, 0x5A), 10);                            // 5B2 byte 2: 90 x0.5 - 40 = 5 C
    }
    // VW MQB: 65A bit 30 reverse light switch; 3DB bits 26 24 20 21 30; 3D5 bit 15; 0FD bytes 4-5 LE; 6B7 byte 7.
    {
        const vehicle::CarProfile& p = kCarVwMqb;
        common(p);
        reverseOn(p, frame8(0x65A, 0, 0, 0, 0x40), frame8(0x65A));
        const CanFrame doors[1] = {frame8(0x3DB, 0, 0, 0x30, 0x45)};   // bits 20, 21 (byte 2), 24, 26, 30 (byte 3)
        doorsAre(p, doors, 1, ALL5);
        lightsOn(p, frame8(0x3D5, 0, 0x80));
        speedIs(p, frame8(0x0FD, 0, 0, 0, 0, 0x10, 0x27), 10000);
        tempIs(p, frame8(0x6B7, 0, 0, 0, 0, 0, 0, 0, 0x6E), 10);     // 110 * 0.5 - 50 = 5 C
    }
    // VW PQ: 390 bit 28 reverse, bit 48 low beam; 470 bits 8..11 doors; 1A0 bits 17..31 speed; 420 byte 1 temp.
    {
        const vehicle::CarProfile& p = kCarVwPq;
        common(p);
        reverseOn(p, frame8(0x390, 0, 0, 0, 0x10), frame8(0x390));
        const CanFrame doors[1] = {frame8(0x470, 0, 0x2F)};                 // bits 8..11 doors, 13 boot
        doorsAre(p, doors, 1, ALL5);
        lightsOn(p, frame8(0x390, 0, 0, 0, 0, 0, 0, 0x01));
        speedIs(p, frame8(0x1A0, 0, 0, 0x20, 0x4E), 10000);           // 10000 << 1 = 0x4E20 in bytes 2-3
        tempIs(p, frame8(0x420, 0, 0x6E), 10);
    }
    // Hyundai / Kia: 367 byte 4 low nibble = 7 reverse; 541 bit 31 low beam; 52A byte 0 km/h.
    {
        const vehicle::CarProfile& p = kCarHyundaiKia;
        common(p);
        reverseOn(p, frame8(0x367, 0, 0, 0, 0, 0x07), frame8(0x367, 0, 0, 0, 0, 0x05));
        lightsOn(p, frame8(0x541, 0, 0, 0, 0x80));
        speedIs(p, frame8(0x52A, 100), 10000);
        check(p.decodeDoors == nullptr, "hyundai_kia: no door signal, no door decoder (panel lists no doors)");
    }
    // Toyota 2017: 3BC GEAR = byte 1 bits 5..0, 16 = R (32 = P); 620 bits 45 44 42 43 doors; 622 bit 29; 0B4 bytes 5-6.
    {
        const vehicle::CarProfile& p = kCarToyota2017;
        common(p);
        reverseOn(p, frame8(0x3BC, 0, 0x10), frame8(0x3BC, 0, 0x20));
        const CanFrame doors[1] = {frame8(0x620, 0, 0, 0, 0, 0, 0x3C)};
        doorsAre(p, doors, 1, ALL4);
        lightsOn(p, frame8(0x622, 0, 0, 0, 0x20));
        speedIs(p, frame8(0x0B4, 0, 0, 0, 0, 0, 0x27, 0x10), 10000);
    }
    // Honda: 405 bits 37..41 doors; 37B bit 35; 309 bytes 0-1.
    {
        const vehicle::CarProfile& p = kCarHonda;
        common(p);
        check(p.decodeBody == nullptr, "honda: no reverse signal");
        const CanFrame doors[1] = {frame8(0x405, 0, 0, 0, 0, 0xE0, 0x03)};
        doorsAre(p, doors, 1, ALL5);
        lightsOn(p, frame8(0x37B, 0, 0, 0, 0, 0x08));
        speedIs(p, frame8(0x309, 0x27, 0x10), 10000);
    }
    // Mazda 2017: 43E byte 4 bits 5 4 3 2 0; 202 bytes 2-3; 420 byte 7 x0.25 -63.
    {
        const vehicle::CarProfile& p = kCarMazda2017;
        common(p);
        reverseOn(p, frame8(0x228, 0x02), frame8(0x228, 0x01));              // GEAR bits 2..0: 2 = R, 1 = P
        const CanFrame doors[1] = {frame8(0x43E, 0, 0, 0, 0, 0x3D)};
        doorsAre(p, doors, 1, ALL5);
        speedIs(p, frame8(0x202, 0, 0, 0x27, 0x10), 10000);
        tempIs(p, frame8(0x420, 0, 0, 0, 0, 0, 0, 0, 0x50), -86);   // 80 x 0.25 - 63 = -43 C = -86 half degrees
    }
    // Subaru: 3AC bits 32..36 doors, bit 57 low beam; 139 bits 16..27 x0.05625.
    {
        const vehicle::CarProfile& p = kCarSubaruGlobal;
        common(p);
        const CanFrame doors[1] = {frame8(0x3AC, 0, 0, 0, 0, 0x1F)};
        doorsAre(p, doors, 1, ALL5);
        lightsOn(p, frame8(0x3AC, 0, 0, 0, 0, 0, 0, 0, 0x02));
        speedIs(p, frame8(0x139, 0, 0, 0x80, 0x06), (uint16_t)(0x680 * 45 / 8));   // raw 1664 = 93.6 km/h
    }
    // Stellantis US: 170 bits 2..4 = 1 reverse; 334 bits 17 18 19 20 22.
    {
        const vehicle::CarProfile& p = kCarStellantisUs;
        common(p);
        reverseOn(p, frame8(0x170, 0x04), frame8(0x170, 0x10));
        const CanFrame doors[1] = {frame8(0x334, 0, 0, 0x5E)};
        doorsAre(p, doors, 1, ALL5);
        speedIs(p, frame8(0x11C, 0, 0, 0, 0, 0x32, 0x00), 10000);           // bytes 4-5: 12800 / 128 = 100 km/h
    }
    // Ford CGEA 1.2: 3B1 byte 0 bits 7 6 5 4 1; 3C3 bit 2; 41A byte 2 x0.5 -40.
    {
        const vehicle::CarProfile& p = kCarFordCgea12;
        common(p);
        check(p.canBitrate == 125000, "ford_cgea12: 125 kbit/s assumed");
        const CanFrame doors[1] = {frame8(0x3B1, 0xF2)};
        doorsAre(p, doors, 1, ALL5);
        lightsOn(p, frame8(0x3C3, 0x04));
        speedIs(p, frame8(0x425, 0, 0x27, 0x10), 10000);                     // bytes 1-2 x0.01
        tempIs(p, frame8(0x41A, 0, 0, 0x5A), 10);
    }
    // Mercedes E 350 2010: 283 bits 1 3 5 7.
    {
        const vehicle::CarProfile& p = kCarMercedesE350;
        common(p);
        const CanFrame doors[1] = {frame8(0x283, 0xAA)};
        doorsAre(p, doors, 1, ALL4);
    }
}

}  // namespace

int main() {
    readerTests();
    profileTests();
    std::printf("%d failures\n", g_bad);
    return g_bad ? 1 : 0;
}
