// Small main-loop decisions, no hardware:
//   - SaveDeferral: when a setting may be written to flash memory (NVS);
//   - Deadline: a deadline with an "active" flag (test beep, keeping the amplifier awake).
// Test on a PC: test_host/loop_policy.cpp.
#pragma once
#include <stdint.h>

// A write to flash memory stops CAN reception for a few ms (time not measured). When the car needs
// the unit (reverse or active parking sensors: Decoder::carBusy), a write from the USB console is
// deferred and executed when that state ends. The class remembers only the KIND of write; the value (volume,
// button table) is kept and written by src/console_cmds.cpp.
class SaveDeferral {
public:
    enum : uint8_t {
        VOLUME = 0x01,         // volume (command "vol")
        KEYMAP_SAVE = 0x02,    // button swap table in its current form (command "map Z NA")
        KEYMAP_CLEAR = 0x04,   // removal of the table from the settings (command "map reset")
    };

    // Request to write one kind. true = write now; false = deferred (carBusy).
    // A new request replaces a pending one of the same kind; KEYMAP_SAVE and KEYMAP_CLEAR replace each
    // other (the last command counts). A write executed immediately also cancels the pending one.
    bool request(uint8_t what, bool carBusy);

    // Once per loop pass. Returns ONE kind of write to execute now (and stops remembering it)
    // or 0: nothing pending or the car still needs the unit. One per pass, so that two writes
    // do not stop CAN reception one after the other.
    uint8_t takeDue(bool carBusy);

    uint8_t pending() const { return pending_; }       // mask of pending writes
    uint32_t deferred() const { return deferred_; }    // how many requests were deferred since startup

private:
    uint8_t pending_ = 0;
    uint32_t deferred_ = 0;
};

// An "until when" deadline counted with the millisecond counter, which wraps every 49.7 days. The bare comparison
// (int32_t)(untilMs - now) > 0 gives "running" again about 24.9 days after the deadline was set
// (found in a code review). That is why the deadline has an "active" flag: after the deadline passes poll()
// clears it and the deadline does not come back until someone calls start().
struct Deadline {
    bool active = false;
    uint32_t untilMs = 0;

    void start(uint32_t nowMs, uint32_t durationMs) {
        active = true;
        untilMs = nowMs + durationMs;
    }
    // Call on every loop pass: clears the flag after the deadline passes.
    void poll(uint32_t nowMs) {
        if (active && (int32_t)(untilMs - nowMs) <= 0) active = false;
    }
    bool running(uint32_t nowMs) const { return active && (int32_t)(untilMs - nowMs) > 0; }
    // How much time is left (0 when the deadline is not running).
    uint32_t leftMs(uint32_t nowMs) const { return running(nowMs) ? (uint32_t)(untilMs - nowMs) : 0; }
};

// How long a task waits for the diagnostic hub lock (src/net/diag_hub.cpp). The main loop also serves the panel over
// USB ("api" lines), so it must use its own short limit there as well: CAN, the radio and the beeps go first.
inline uint32_t hubLockWaitMs(bool mainLoop, uint32_t mainMs, uint32_t otherMs) { return mainLoop ? mainMs : otherMs; }

// Flash write in progress, for the CAN transmit gate (refusal FLASH_BUSY) and the longer 0F6 freshness limit: a
// firmware update, or the CAN archive copy started with "archive save" (one sector per loop pass).
inline bool flashWriteBusy(bool updateBusy, bool archiveCopy) { return updateBusy || archiveCopy; }

// Driver start results from setup() and what they allow the main loop to switch on. CLAUDE.md: after a driver
// error the device stays in the safe state (12 V outputs off, amplifier asleep, nothing sent to the radio).
// Found in a code review: before, the outputs followed only the CAN result and the amplifier none, and the red
// LED from setup() was overwritten on the first loop pass.
struct DriverInit {
    bool can = false, audio = false, radio = false;
    bool allOk() const { return can && audio && radio; }
};

// 12 V radio outputs (ACC, lights, reverse): decoder mode, every driver up, and the car profile allows them.
inline bool outputsAllowed(bool decoderMode, const DriverInit& d, bool profileAllows) {
    return decoderMode && d.allOk() && profileAllows;
}

// Bus activity for the deep sleep decision (src/sleep_ctrl.cpp). Deep sleep wakes up on the CAN RX pin (ext0).
// That pin is driven by the transceiver, not by the CAN driver. With a working driver, activity = frames received
// (busAlive). With a failed CAN driver no frame is ever received: going by busAlive alone, the device would fall
// asleep and wake up again on the first dominant bit, every ~30 s for the whole drive (review 19.11.2026), and
// never sleeping at all drains the battery while parked (permanent +12 V). So without the driver the caller samples
// the RX pin once per pass (rxPinLow = the sample was LOW = a dominant bit at that moment) and a LOW sample counts
// as activity. With the car bus running, part of the bits is dominant, so LOW samples keep coming; a silent bus
// keeps the pin HIGH (recessive, plus the pull-up). Result: awake in the safe state while the bus is active,
// asleep while it is silent, one wake-up per period of bus activity (as with a working driver).
// rxPinLow is ignored with a working driver (its frames are the better source).
inline bool sleepBusActivity(const DriverInit& d, bool busAlive, bool rxPinLow) {
    return busAlive || (!d.can && rxPinLow);
}

// Deep sleep only with 12 V present. Powered from USB alone (bench, or a tablet as the USB host) sleeping makes no
// sense: the board vanishes from USB, and with no car bus nothing (ext0 on CAN RX) would wake it again. A PC keeps
// the device awake through HWCDC::isPlugged() (USB start-of-frame packets), but an Android tablet as the host may
// send no SOF until an app opens the port, or suspend an unused device (bench 05.12.2026: the board was not seen
// by the tablet; cause not verified). So the supply measurement decides: below validMinV (no 12 V, divider noise
// 0..1.5 V on USB power) = no sleep. In the car (+12 V permanent, 11-14.8 V) nothing changes. A board without
// the divider cannot tell, so it sleeps as before (haveDivider = false).
// Read once, only when the sleep timer has run out (src/sleep_ctrl.cpp), not on every pass.
inline bool sleepPowerAllows(bool haveDivider, float supplyV, float validMinV) {
    return !haveDivider || supplyV >= validMinV;
}

// Amplifier (pin SD): may be woken only when every driver is up.
inline bool ampAllowed(const DriverInit& d) { return d.allOk(); }

// Status LED. Priority from the top: red (a driver failed at startup, or the CAN controller is not running),
// yellow (sound), then bus frames and the app link:
//   frames + app = green, frames without the app = blue, app without frames = dim green, neither = off.
// (Variant "C" chosen 05.12.2026; before 2.0.1 green meant frames alone.) src/main.cpp maps the values to colours.
enum : uint8_t { LED_OFF = 0, LED_GREEN = 1, LED_YELLOW = 2, LED_RED = 3, LED_BLUE = 4, LED_DIM_GREEN = 5 };
inline uint8_t statusLedState(const DriverInit& d, bool canRunning, bool sound, bool busAlive, bool appLink) {
    if (!d.allOk() || !canRunning) return LED_RED;
    if (sound) return LED_YELLOW;
    if (busAlive) return appLink ? LED_GREEN : LED_BLUE;
    return appLink ? LED_DIM_GREEN : LED_OFF;
}

// Colour actually sent to the LED: 'swapRG' = the LED takes red and green swapped compared to the WS2812B
// (GRB) order of the Arduino core (board header BOARD_STATUS_LED_SWAP_RG). src/outputs.cpp statusLed().
struct LedRgb { uint8_t r, g, b; };
inline LedRgb ledWireColour(uint8_t r, uint8_t g, uint8_t b, bool swapRG) {
    return swapRG ? LedRgb{g, r, b} : LedRgb{r, g, b};
}

// App link for the LED: a line from the app over USB (it sends "car watch" every 2 s, also "api ...") or a panel
// request with the password over Wi-Fi within the last 'windowMs'. 'lastMs' may be newer than 'nowMs' (written by
// another task or later in the same pass): a negative age counts as 0.
const uint32_t APP_LINK_MS = 5000;
inline bool appLinkRecent(bool seen, uint32_t lastMs, uint32_t nowMs, uint32_t windowMs = APP_LINK_MS) {
    if (!seen) return false;
    const int32_t age = (int32_t)(nowMs - lastMs);
    return age < 0 || (uint32_t)age < windowMs;
}
