// Which car profile, radio protocol and CAN bus speed this start uses: the build's own pair (-DCAR_PROFILE,
// -DRADIO_PROTOCOL, src/config.h) or the one chosen at run time and stored in NVS ("profile", src/settings.h).
// Read ONCE in setup(), before the CAN controller, the radio UART and the Decoder start; a new choice takes effect
// at the next start (console "profile set", POST /api/profile, then a restart).
//
// Lists: every profile and protocol compiled into this image (one image for every car). In the transmitting
// builds (decoder_tx_wifi*) the list has only the build's pair and the choice is locked: the transmit allow list
// and its compile-time checks belong to that profile (src/config.h); a stored choice is ignored there.
// Every other profile is listen only (no transmit allow list), so a wrong choice can at most decode nothing.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "car_profile.h"
#include "profile_choice.h"
#include "radio_protocol.h"

// Why the stored choice was not used (profileFallback); NONE = it was used or nothing is stored.
enum class ProfileFallback : uint8_t { NONE, LOCKED, UNKNOWN_CAR, UNKNOWN_RADIO };

void profileSelectBegin();                       // setup(): reads the stored choice (settingsBegin() first)

const vehicle::CarProfile& activeCar();
const RadioProtocol& activeRadio();
uint32_t activeBitrate();                        // bus speed of this start (the choice or the profile's own)
ProfileFallback profileFallback();
const char* profileFallbackName(ProfileFallback f);   // "none", "locked", "unknown_car", "unknown_radio"

bool profileLocked();                            // transmitting build: no choice
size_t profileCarCount();
const vehicle::CarProfile& profileCarAt(size_t i);
size_t profileRadioCount();
const RadioProtocol& profileRadioAt(size_t i);
const vehicle::CarProfile* profileFindCar(const char* id);
const RadioProtocol* profileFindRadio(const char* id);

// Checks a choice against this image: both names exist, bus speed allowed, not locked. Returns nullptr when
// acceptable, otherwise the error name for the panel / console ("locked", "car", "radio", "bitrate").
const char* profileCheck(const profchoice::Choice& c);
