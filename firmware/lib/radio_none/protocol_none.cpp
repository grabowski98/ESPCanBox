#include "protocol_none.h"

const RadioProtocol kRadioNone = {
    "none",
    0,          // no UART
    nullptr,    // no key codes
    // no car data for a radio
    nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
    nullptr, nullptr, false, 0, 0,                    // line: none
    nullptr, nullptr, nullptr, 0, nullptr, nullptr,   // session frames: none
    nullptr, nullptr,                                 // nothing from a radio
    nullptr, 0, nullptr, 0, 0, false,                 // tables: none
    "No radio (no UART, nothing sent)",
    false,
};
