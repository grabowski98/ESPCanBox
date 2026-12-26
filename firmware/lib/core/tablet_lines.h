// Lines for the tablet app on the USB port (console commands "car" and "car watch", src/console_cmds.cpp).
// Logic only, no hardware: the caller collects the values, these functions only format the text.
// The app parses these lines (android/centralka UsbCarLink.kt): the format must not change.
// Every line starts with '#', so tools reading "can0 ID#DATA" treat it as a comment.
//
//   #car ign=I acc=A rev=R ill=L doors=D vbat=V temp=T park=P s260=S pre=E
//        I A R L = 0/1; D = door mask as in the panel (vehicle::DOOR_*) or -1 (no door frame yet);
//        V = volts with 2 decimals or "-"; T = deg C with 1 decimal or "-";
//        P = six zones "rl,rc,rr,fl,fc,fr" (rear left, centre, right, front left, centre, right) or "-";
//        S = last vehicle settings frame (bytes without spaces) or "-";
//        E = 1: ACC is on because the car was unlocked, the ignition has not been on yet ("earlyacc", early_acc.h),
//        otherwise 0 (after 2.8.0). ign=0 acc=1 pre=0 = the 2.5 s after the ignition goes off. New fields only at the end.
//   #car2 t0=.. t1=.. t2=.. air=.. p126=.. l227=.. e3E1=.. h2AD=.. v1E8=.. v2A7=.. v267=.. v0B6=..
//        raw frames (bytes without spaces) or "-" when the frame never came or is older than the caller's limit.
//        New fields only at the end (v0B6 since 2.5.0): a parser reading fields by name keeps working.
//   #steer V   or   #steer -
//        steering angle for the lines over the rear camera picture, only while reverse is engaged (since 2.8.0):
//        V = signed decimal number, raw value of the car (vehicle::SteeringAngle, scale and direction not verified);
//        "-" = the car has not reported it, or not for STEER_FRESH_MS.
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
    uint8_t pre = 0;                 // ACC before the ignition (PowerOutputs::pre)
};

// The "#car" line with '\n'. Returns the snprintf result (length, or <= 0 on error; truncated when >= cap).
int formatCarLine(const CarLine& c, char* out, size_t cap);

// Bytes without spaces ("0A1B") or "-" when !valid or len == 0. len above 8 is cut to 8.
// Writes at most cap - 1 characters and always terminates (cap >= 2).
void hexField(const uint8_t* d, uint8_t len, bool valid, char* out, size_t cap);

// Field names of the "#car2" line, in order.
const size_t CAR2_FIELDS = 12;
extern const char* const CAR2_NAMES[CAR2_FIELDS];
// The "#car2" line with '\n' from the values in CAR2_NAMES order (each from hexField).
// Worst case: 12 fields of 16 characters + names = 263 characters with '\n', longer than CON_PRINTF_MAX (256):
// the caller builds it in a buffer of CAR2_LINE_MAX and writes it with conUsbLine.
const size_t CAR2_LINE_MAX = 288;
int formatCar2Line(const char* const values[CAR2_FIELDS], char* out, size_t cap);

// The "#steer V" line with '\n'; !known = "#steer -". Longest: "#steer -32768\n", 14 bytes.
int formatSteerLine(bool known, int16_t value, char* out, size_t cap);

// The "#key KK S" line with '\n'.
int formatKeyLine(uint8_t code, uint8_t state, char* out, size_t cap);

// "car watch": how often the "#car" line is built and compared with the last one sent.
const uint32_t CAR_CHECK_MS = 50;
// Whether "car watch" should build and compare the "#car" line now: every CAR_CHECK_MS, and at once when
// the reverse value (the "rev" field) differs from the one at the last check, so the rear camera app does
// not wait up to CAR_CHECK_MS. lastCheckMs / lastRev are the values of the last check.
bool carCheckDue(uint32_t nowMs, uint32_t lastCheckMs, uint8_t rev, uint8_t lastRev);

// "car watch": "#car2" (slowly changing data) at most every CAR2_MS.
const uint32_t CAR2_MS = 1000;
// State of one "car watch" pass, kept by the caller between calls (all zero at start).
struct CarWatchState {
    uint32_t checkMs = 0;   // time of the last "#car" check
    uint32_t car2Ms = 0;    // time of the last "#car2" line
    uint8_t rev = 0;        // reverse value at the last check
};
// What the caller does in this pass: when checkCar, first "#car2" if sendCar2, then build and compare "#car".
struct CarWatchStep {
    bool checkCar = false;
    bool sendCar2 = false;
};
// One "car watch" decision; updates st. "#car2" is never sent in the pass where reverse changed, so the
// "#car" line with the new "rev" goes out first; "#car2" follows at the next check (car2Ms unchanged).
CarWatchStep carWatchStep(uint32_t nowMs, uint8_t rev, CarWatchState& st);

// "#steer" lines: a value older than STEER_FRESH_MS is unknown; a change goes out at most every STEER_MIN_MS, an
// unchanged value every STEER_REPEAT_MS.
const uint32_t STEER_FRESH_MS = 500;
const uint32_t STEER_MIN_MS = 100;
const uint32_t STEER_REPEAT_MS = 1000;
struct SteerState {
    bool on = false;        // reverse engaged at the last call: a line was already sent for this reverse
    bool known = false;     // last line sent
    int16_t value = 0;
    uint32_t sentMs = 0;
};
// Whether a "#steer" line is due now; updates st. Nothing while reverse is off; the first line at once when it is
// engaged. The caller calls it AFTER the "#car" part of the pass, so "#car" with rev=1 always goes out first.
bool steerDue(uint32_t nowMs, uint8_t rev, bool known, int16_t value, SteerState& st);

// "car watch" has two consumers: USB (after "car watch") and the Wi-Fi stream GET /api/watch. Where the lines
// of one pass go. Key lines go to every active consumer. A new Wi-Fi client (gen differs from genSeen) gets the
// current "#car" and "#car2" at once (firstLines, Wi-Fi only); in that pass the periodic "#car" / "#car2" do
// not go to Wi-Fi again, so the client starts with exactly one of each. USB output never depends on Wi-Fi.
struct WatchRoute {
    bool run = false;           // some consumer is active; false: the caller only moves the key cursor to the end
    bool usb = false;           // lines of this pass go to USB
    bool wifiKeys = false;      // "#key" lines of this pass go to Wi-Fi
    bool firstLines = false;    // send the current "#car" and "#car2" to Wi-Fi now
    bool seedCarLast = false;   // that "#car" counts as the last sent one (only while USB is off: USB never loses
                                // a changed line)
    bool wifiPeriodic = false;  // the periodic "#car" / "#car2" of this pass go to Wi-Fi
};
// One routing decision; updates genSeen when a new Wi-Fi client is served (not while Wi-Fi is off).
WatchRoute watchRoute(bool usbOn, bool wifiOn, uint32_t gen, uint32_t& genSeen);

}  // namespace tablet
