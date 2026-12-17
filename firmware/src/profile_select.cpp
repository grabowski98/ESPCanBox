#include "profile_select.h"

#include <string.h>

#include "config.h"
#include "settings.h"

#if CAN_TX_MODE == CAN_TX_OFF
#include "profile_generic.h"
#include "profile_psa_aee2010.h"
#include "profiles_dbc.h"
#include "protocol_none.h"
#include "protocol_raise.h"
#include "protocol_xp.h"
#endif

namespace {

#if CAN_TX_MODE == CAN_TX_OFF
// Listen-only build: everything compiled in. The build's own pair (CAR_PROFILE_SELECTED ...) is first; a name
// that appears twice (the build's pair is one of the named ones) is listed once (dedup in profileCarCount ...).
const vehicle::CarProfile* const CARS[] = {
    &CAR_PROFILE_SELECTED, &kCarPsaAee2010, &kCarGeneric, &kCarPsaAee2004, &kCarPsaAee2010Hs, &kCarVwMqb, &kCarVwPq,
    &kCarHyundaiKia, &kCarToyota2017, &kCarHonda, &kCarMazda2017, &kCarSubaruGlobal, &kCarStellantisUs,
    &kCarFordCgea12, &kCarMercedesE350,
};
const RadioProtocol* const RADIOS[] = {&RADIO_PROTOCOL_SELECTED, &kRadioXp, &kRadioRaise, &kRadioNone};
const bool LOCKED = false;
#else
// Transmitting build: only the build's pair (its allow list is checked at compile time in config.h).
const vehicle::CarProfile* const CARS[] = {&CAR_PROFILE_SELECTED};
const RadioProtocol* const RADIOS[] = {&RADIO_PROTOCOL_SELECTED};
const bool LOCKED = true;
#endif
const size_t CAR_N = sizeof(CARS) / sizeof(CARS[0]);
const size_t RADIO_N = sizeof(RADIOS) / sizeof(RADIOS[0]);

// Unique entries (the build's pair may repeat a named one), filled once.
const vehicle::CarProfile* s_cars[CAR_N];
const RadioProtocol* s_radios[RADIO_N];
size_t s_carCount = 0, s_radioCount = 0;

const vehicle::CarProfile* s_car = &CAR_PROFILE_SELECTED;
const RadioProtocol* s_radio = &RADIO_PROTOCOL_SELECTED;
uint32_t s_bitrate = 0;
ProfileFallback s_fallback = ProfileFallback::NONE;

void buildLists() {
    if (s_carCount) return;
    for (size_t i = 0; i < CAR_N; i++) {
        bool dup = false;
        for (size_t j = 0; j < s_carCount; j++) dup = dup || strcmp(s_cars[j]->id, CARS[i]->id) == 0;
        if (!dup) s_cars[s_carCount++] = CARS[i];
    }
    for (size_t i = 0; i < RADIO_N; i++) {
        bool dup = false;
        for (size_t j = 0; j < s_radioCount; j++) dup = dup || strcmp(s_radios[j]->id, RADIOS[i]->id) == 0;
        if (!dup) s_radios[s_radioCount++] = RADIOS[i];
    }
}

}  // namespace

void profileSelectBegin() {
    buildLists();
    s_car = &CAR_PROFILE_SELECTED;
    s_radio = &RADIO_PROTOCOL_SELECTED;
    s_bitrate = s_car->canBitrate;
    s_fallback = ProfileFallback::NONE;
    static char text[profchoice::TEXT_MAX];
    profchoice::Choice c;
    if (!settingsGetProfile(text, sizeof(text)) || !profchoice::parse(text, c)) return;
    if (LOCKED) {
        s_fallback = ProfileFallback::LOCKED;
        return;
    }
    const vehicle::CarProfile* car = profileFindCar(c.car);
    const RadioProtocol* radio = profileFindRadio(c.radio);
    if (!car) {
        s_fallback = ProfileFallback::UNKNOWN_CAR;      // e.g. stored by a newer image: the build's pair
        return;
    }
    if (!radio) {
        s_fallback = ProfileFallback::UNKNOWN_RADIO;
        return;
    }
    s_car = car;
    s_radio = radio;
    s_bitrate = c.bitrate ? c.bitrate : car->canBitrate;
}

const vehicle::CarProfile& activeCar() { return *s_car; }
const RadioProtocol& activeRadio() { return *s_radio; }
uint32_t activeBitrate() { return s_bitrate ? s_bitrate : s_car->canBitrate; }
ProfileFallback profileFallback() { return s_fallback; }

const char* profileFallbackName(ProfileFallback f) {
    switch (f) {
        case ProfileFallback::LOCKED: return "locked";
        case ProfileFallback::UNKNOWN_CAR: return "unknown_car";
        case ProfileFallback::UNKNOWN_RADIO: return "unknown_radio";
        default: return "none";
    }
}

bool profileLocked() { return LOCKED; }
size_t profileCarCount() { buildLists(); return s_carCount; }
const vehicle::CarProfile& profileCarAt(size_t i) { buildLists(); return *s_cars[i < s_carCount ? i : 0]; }
size_t profileRadioCount() { buildLists(); return s_radioCount; }
const RadioProtocol& profileRadioAt(size_t i) { buildLists(); return *s_radios[i < s_radioCount ? i : 0]; }

const vehicle::CarProfile* profileFindCar(const char* id) {
    buildLists();
    for (size_t i = 0; i < s_carCount; i++)
        if (strcmp(s_cars[i]->id, id) == 0) return s_cars[i];
    return nullptr;
}

const RadioProtocol* profileFindRadio(const char* id) {
    buildLists();
    for (size_t i = 0; i < s_radioCount; i++)
        if (strcmp(s_radios[i]->id, id) == 0) return s_radios[i];
    return nullptr;
}

const char* profileCheck(const profchoice::Choice& c) {
    if (LOCKED) return "locked";
    if (!profileFindCar(c.car)) return "car";
    if (!profileFindRadio(c.radio)) return "radio";
    if (c.bitrate && !profchoice::bitrateAllowed(c.bitrate)) return "bitrate";
    return nullptr;
}
