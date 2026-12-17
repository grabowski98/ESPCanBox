// Run-time choice of the car profile, the radio protocol and the CAN bus speed (panel "Car and radio",
// POST /api/profile, console "profile"): the stored text and its checks. Logic only: which profiles exist is
// decided by the build (src/profile_select.cpp), the text is stored in NVS (src/settings.h, key "profile").
//
// Stored text:  <car>/<radio>          e.g. "vw_mqb/raise"
//               <car>/<radio>/<bit/s>  with a bus speed other than the profile's own, e.g. "vw_mqb/raise/125000"
// An identifier: 1..ID_MAX-1 characters a-z, 0-9, '_'. A bus speed: one of BITRATES. The choice takes effect at
// the next start (the CAN controller and the radio UART are set up once). Test: test_host/profile_choice.cpp.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace profchoice {

const size_t ID_MAX = 24;            // including the terminating zero
const size_t TEXT_MAX = 2 * ID_MAX + 9;   // "<car>/<radio>/1000000" + zero

// Bus speeds the CAN controller is set up for (src/can_bus.cpp, canTimingFor).
const uint32_t BITRATES[] = {50000, 100000, 125000, 250000, 500000, 1000000};
const size_t BITRATE_COUNT = sizeof(BITRATES) / sizeof(BITRATES[0]);

struct Choice {
    char car[ID_MAX] = {0};
    char radio[ID_MAX] = {0};
    uint32_t bitrate = 0;            // 0 = the car profile's own speed
};

// 'n' characters of an identifier (not zero terminated) are well formed.
bool validId(const char* s, size_t n);
bool bitrateAllowed(uint32_t b);

// Text -> choice. false = malformed (nothing written to 'out').
bool parse(const char* text, Choice& out);
// Choice -> text (zero terminated). Returns the length, 0 = malformed choice or 'cap' too small.
size_t format(const Choice& c, char* out, size_t cap);

}  // namespace profchoice
