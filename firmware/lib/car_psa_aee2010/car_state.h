// Car state collected from CAN frames.
// CarModel only ADDS state: it remembers the last content of selected frames and the time they were received.
// It sends nothing and does not replace the decoders (psa_signals.h for the radio data, PowerPolicy,
// ParkingBeeper): they still receive every frame separately in Decoder::onCanFrame.
// No hardware and no Arduino framework header; test: test_host/car_state.cpp.
#pragma once
#include <stdint.h>

#include "can_frame.h"
#include "can_ids.h"
#include "psa_frames.h"

// Last content of one CAN frame.
struct RawFrame {
    uint8_t d[8] = {0};   // bytes beyond len are zeroed
    uint8_t len = 0;      // length of the last frame (0..8): the reader checks it before using a byte
    bool seen = false;    // the frame arrived at least once
    uint32_t ms = 0;      // time of the last reception
    // true = the last frame was pasted (web panel or USB console), not received from the CAN controller.
    // Such a frame must not be used to build 15B or to evaluate transmit conditions (review 18.11.2026).
    bool pasted = false;
};

struct CarState {
    // Bus traffic: only frames from the bus or pasted over USB (fromBus = true).
    // Used for sleep, the LED, Wi-Fi and ACC, not for the transmit conditions.
    bool haveAnyFrame = false;
    uint32_t msAnyFrame = 0;
    // Bus traffic for the transmit gate: only frames received by the CAN controller, never pasted ones.
    bool haveBusFrame = false;
    uint32_t msBusFrame = 0;
    // 0F6: ignition and reverse in 'body'; outside temperature = f0F6.d[6] when f0F6.len >= 7.
    // Only a frame accepted by psa::decodeBodyState (8 bytes) is stored; a shorter one leaves the state untouched.
    RawFrame f0F6;
    psa::BodyState body;
    RawFrame f036;                           // economy mode, lights
    RawFrame f260, f361, f227, f3E1, f217;   // personalization and its surroundings (read for frame 38)
    RawFrame f126;                           // parking aid command: state of the parking sensors (item 05)
    // Only for the tablet line "#car2" (raw bytes, decoded by the tablet app; console_cmds.cpp):
    RawFrame f221, f2A1, f261;               // trip computer: current page, trip 1, trip 2
    RawFrame f350;                           // climate control
    RawFrame f2AD, f1E8, f2A7, f267;         // rear window heating; stored speeds (limiter / cruise control)
    RawFrame f0B6;                           // speeds (the tablet app: stopped / moving)
    // Ignition on: the last moment a 0F6 with ignition ON / ENGINE followed a 0F6 without it, or came first
    // (after startup, or after more than IGNITION_GAP_MS without 0F6: the bus slept). Cranking (ON -> 9x/8A -> ENGINE) is not a new start.
    bool ignitionOnSeen = false;
    uint32_t msIgnitionOn = 0;
    // Reverse released: the last moment a 0F6 without reverse (byte 8 bit 7) followed a 0F6 with it.
    // Used by vset::buttonState (item 0C): 227 byte 3 bit 0 is cleared while reversing.
    bool reverseOffSeen = false;
    uint32_t msReverseOff = 0;
    // Reverse engaged: the last moment a 0F6 with reverse followed a 0F6 without it (not the first 0F6).
    // Ignition byte changed: the last moment byte 1 of 0F6 differed from the previous 0F6 (not the first 0F6).
    // Both used by vset::buttonLedCondition (227 LED bits for the radio, psa::decodeSettings).
    bool reverseOnSeen = false;
    uint32_t msReverseOn = 0;
    bool ignitionChangeSeen = false;
    uint32_t msIgnitionChange = 0;
    // There was a door frame from which psa::decodeDoors built the door state (128 with the lamp off
    // or 1A1 with a door message while the lamp is lit).
    bool haveDoors = false;
};

class CarModel {
public:
    static const uint32_t IGNITION_GAP_MS = 2000;   // 0F6 every 500 ms: a longer gap = the bus was asleep
    // Copies min(len, 8) bytes of the frame into the proper field. fromBus = false (frame pasted
    // from the web panel) does not count as bus traffic. usbPaste = true (with fromBus = true): pasted over USB; it
    // counts as bus traffic, but never for the transmit gate (RawFrame::pasted, msBusFrame). Sends nothing.
    void onCanFrame(const CanFrame& f, uint32_t nowMs, bool fromBus, bool usbPaste = false);
    // Only the bus traffic part of onCanFrame (haveAnyFrame, msAnyFrame). Used by the Decoder for a car
    // profile other than PSA AEE2010: bus activity counts, the frame content is not stored.
    void onBusTraffic(uint32_t nowMs, bool fromBus, bool usbPaste = false);
    const CarState& state() const { return s_; }

private:
    CarState s_;
    bool ignitionWasOff_ = true;   // ignition OFF or a silent bus seen since the last "ignition on" (start-up: true)
    bool doorLampOn_ = false;   // door-open lamp (128 byte 5 bit 6), as in psa::decodeDoors
    static void store(RawFrame& r, const CanFrame& f, uint32_t nowMs, bool pasted);
};

// The frame was received and is younger than limitMs. Unsigned subtraction: works also when the
// millisecond counter wraps through zero (after 49.7 days).
inline bool fresh(const RawFrame& r, uint32_t nowMs, uint32_t limitMs) {
    return r.seen && (uint32_t)(nowMs - r.ms) < limitMs;
}
