// Lines for the tablet app on the USB port (console commands "car" and "car watch", src/console_cmds.cpp).
// Logic only, no hardware: the caller collects the values, these functions only format the text.
// The app parses these lines (android/centralka UsbCarLink.kt): the format must not change.
// Every line starts with '#', so tools reading "can0 ID#DATA" treat it as a comment.
//
//   #car ign=I acc=A rev=R ill=L doors=D vbat=V temp=T park=P s260=S
//        I A R L = 0/1; D = door mask as in the panel (vehicle::DOOR_*) or -1 (no door frame yet);
//        V = volts with 2 decimals or "-"; T = deg C with 1 decimal or "-";
//        P = six zones "rl,rc,rr,fl,fc,fr" (rear left, centre, right, front left, centre, right) or "-";
//        S = last vehicle settings frame (bytes without spaces) or "-".
//   #car2 t0=.. t1=.. t2=.. air=.. p126=.. l227=.. e3E1=.. h2AD=.. v1E8=.. v2A7=.. v267=..
//        raw frames (bytes without spaces) or "-" when the frame never came or is older than the caller's limit.
//   #key KK S
//        one key event: KK = key code (2 hex digits), S = 1 pressed, 2 held, 0 released.
// Test: test_host/tablet_lines.cpp.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace tablet {

struct CarLine {
    uint8_t ign = 0, acc = 0, rev = 0, ill = 0;
    bool doorsKnown = false;
    uint8_t doors = 0;
    bool haveVbat = false;           // the voltage is a valid reading (otherwise "-")
    float vbat = 0.0f;
    bool haveTemp = false;           // fresh outside temperature (otherwise "-")
    float tempC = 0.0f;
    bool havePark = false;           // fresh parking sensors frame (otherwise "-")
    uint8_t park[6] = {0};           // rear left, centre, right, front left, centre, right
    const uint8_t* s260 = nullptr;   // nullptr = the settings frame never came
    uint8_t s260Len = 0;             // more than 8 is cut to 8; 0 = "-"
};

// The "#car" line with '\n'. Returns the snprintf result (length, or <= 0 on error; truncated when >= cap).
int formatCarLine(const CarLine& c, char* out, size_t cap);

// Bytes without spaces ("0A1B") or "-" when !valid or len == 0. len above 8 is cut to 8.
// Writes at most cap - 1 characters and always terminates (cap >= 2).
void hexField(const uint8_t* d, uint8_t len, bool valid, char* out, size_t cap);

// Field names of the "#car2" line, in order.
const size_t CAR2_FIELDS = 11;
extern const char* const CAR2_NAMES[CAR2_FIELDS];
// The "#car2" line with '\n' from the values in CAR2_NAMES order (each from hexField).
// Worst case: 11 fields of 16 characters + names = 241 characters + zero (CON_PRINTF_MAX is 256).
int formatCar2Line(const char* const values[CAR2_FIELDS], char* out, size_t cap);

// The "#key KK S" line with '\n'.
int formatKeyLine(uint8_t code, uint8_t state, char* out, size_t cap);

}  // namespace tablet
