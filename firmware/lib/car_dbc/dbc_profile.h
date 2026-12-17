// Car profiles built from public signal databases: one table of DBC signals per car family (DbcSpec) and the
// generic decode functions that read such a table. Every profile here is EXPERIMENTAL: the frame layout comes
// from the named public source and has not been checked with this firmware in such a car. All of them are
// listen only (no transmit allow list) and never drive the 12 V outputs (powerOutputs = false).
//
// Where the profiles and their sources are listed: profiles_dbc.cpp (one block per car family, with the .dbc /
// .yml file and line of every signal) and THIRD_PARTY.md (licences). How to check one in your car and report a
// correction: docs/en/guides/make-it-yours.md.
#pragma once
#include <stdint.h>

#include "car_profile.h"
#include "dbc_signal.h"

namespace dbccar {

// A condition on one signal: true when its raw value equals 'on' (a 1-bit flag: on = 1; a gear: the value of
// "R" in the source's value table). sig.id = 0 = the source does not give this signal.
struct Flag {
    DbcSignal sig;
    uint32_t on;
};

// Index of the doors in DbcSpec::doors. Left-hand drive is assumed, as in the sources: front left = driver.
// For a right-hand drive car swap the sides for the radio with the console command "doorswap".
enum DoorIndex : uint8_t { DOOR_FL = 0, DOOR_FR, DOOR_RL, DOOR_RR, DOOR_TRUNK, DOOR_COUNT };

struct DbcSpec {
    Flag reverse;                 // reverse gear engaged
    Flag doors[DOOR_COUNT];       // door open (each may come from a different frame)
    Flag lights;                  // lights on (low beam or side lights, as the source names it)
    // Speed in 0.01 km/h = raw * speedMul / speedDiv (e.g. a DBC factor 0.01 km/h: 1 / 1).
    DbcSignal speed;
    uint32_t speedMul;
    uint32_t speedDiv;
    // Outside temperature in half degrees C = raw * tempMul / tempDiv + tempOffset
    // (e.g. DBC factor 0.5, offset -40: 1 / 1, -80).
    DbcSignal temp;
    int16_t tempMul;
    int16_t tempDiv;
    int16_t tempOffset;
};

// Generic decoders over one DbcSpec. Each returns false when the frame carries none of its signals (or is too short).
bool decodeBody(const DbcSpec& s, const CanFrame& f, vehicle::BodyState& out, bool& haveReverse);
bool decodeDoors(const DbcSpec& s, const CanFrame& f, vehicle::DoorState& io);
bool decodeLights(const DbcSpec& s, const CanFrame& f, bool& on);
bool decodeSpeed(const DbcSpec& s, const CanFrame& f, uint16_t& centiKmh);
bool decodeOutsideTemp(const DbcSpec& s, const CanFrame& f, vehicle::OutsideTemp& out);

// The CarProfile function pointers take no context: these templates bind one DbcSpec to them
// (template<const DbcSpec& S> = one function per profile, no state).
template <const DbcSpec& S>
bool bodyOf(const CanFrame& f, vehicle::BodyState& out) {
    bool have = false;
    return decodeBody(S, f, out, have);
}
template <const DbcSpec& S>
bool doorsOf(const CanFrame& f, vehicle::DoorState& io) { return decodeDoors(S, f, io); }
template <const DbcSpec& S>
bool lightsOf(const CanFrame& f, bool& on) { return decodeLights(S, f, on); }
template <const DbcSpec& S>
bool speedOf(const CanFrame& f, uint16_t& v) { return decodeSpeed(S, f, v); }
template <const DbcSpec& S>
bool tempOf(const CanFrame& f, vehicle::OutsideTemp& out) { return decodeOutsideTemp(S, f, out); }

}  // namespace dbccar
