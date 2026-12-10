// Beep tone chosen by the user ("tone", NVS key "tone"): one frequency in Hz for the parking sensor beeps and the
// "test" beep, so that a driver can pick a pitch they hear well. 0 = nothing stored: the tone of the car profile
// (BeeperConfig::freqFrontHz / freqRearHz, the car's own buzzer, measured). Not part of the settings backup
// (an older firmware refuses an unknown backup field, so an export with it could not be imported there).
// Logic only, no hardware. Test: test_host/beep_tone.cpp.
#pragma once
#include <stdint.h>

namespace beeptone {

const uint16_t MIN_HZ = 300;     // below this a small speaker gives little sound
const uint16_t MAX_HZ = 2500;    // above this the beep gets shrill; the I2S tone generator handles more
const uint16_t STEP_HZ = 10;     // panel slider step (the console takes any whole number in range)

inline bool storedValid(uint16_t hz) { return hz >= MIN_HZ && hz <= MAX_HZ; }

// Tone to play: the stored one when valid, else the car profile tone 'carHz' (the beeper output or its config).
inline uint16_t effective(uint16_t storedHz, uint16_t carHz) { return storedValid(storedHz) ? storedHz : carHz; }

// Console argument: a whole number of Hz, digits only, MIN_HZ..MAX_HZ. false = refused (out stays unchanged).
inline bool parseHz(const char* s, uint16_t& out) {
    if (s == nullptr || *s == 0) return false;
    uint32_t v = 0;
    int n = 0;
    for (; *s; s++, n++) {
        if (*s < '0' || *s > '9' || n >= 5) return false;
        v = v * 10 + (uint32_t)(*s - '0');
    }
    if (v < MIN_HZ || v > MAX_HZ) return false;
    out = (uint16_t)v;
    return true;
}

}  // namespace beeptone
