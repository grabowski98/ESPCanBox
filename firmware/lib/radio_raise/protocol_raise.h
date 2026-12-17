// Radio protocol Raise, "Volkswagen" variant: the line a Raise CAN box speaks to an aftermarket Android radio when
// the radio's CAN box setting is a Volkswagen Raise profile. EXPERIMENTAL: written from public descriptions (see
// below), not checked with this firmware on a radio.
//
// Line: UART 38400 8N1, both directions:
//     2E  CMD  LEN  DATA[LEN]  CHK        CHK = 0xFF - ((CMD + LEN + sum of DATA) & 0xFF)
// (the same byte layout as the XP line of this firmware; the frame numbers and key codes differ).
// Frames sent to the radio (only those two public sources agree on):
//   20 key:   [code, state]   state 1 = pressed, 0 = released;
//             codes 01 volume +, 02 volume -, 03 next, 04 previous, 05 phone, 06 mute, 07 source
//             (the sources also name 08 "mic" and 20 "mode": not sent, no matching button meaning here)
//   41 doors: [01, flags]     bit 0 front left, 1 front right, 2 rear left, 3 rear right, 4 boot
// Not sent (no agreeing public description): steering angle, parking sensors, climate, outside temperature,
// version, power. No acknowledgement byte is sent back (the public sources send none); frames from the radio
// are parsed and counted only (the radio's commands are not used).
//
// Sources (facts only, described here in our own words; no code copied): Futyka/Smart451-Waveshare-CANBOX
// protocols/RAISE_UART.md (MIT) for the framing and frame 41; icarome/VwRaiseCanbox README (frame layout, key
// frame 20 and the key codes, door bits; GPL-3.0, so only the facts are used). THIRD_PARTY.md.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "radio_protocol.h"

namespace raiseproto {

const uint8_t HEADER = 0x2E;
const uint32_t UART_BAUD = 38400;
const uint8_t CMD_KEY = 0x20;
const uint8_t CMD_CAR_INFO = 0x41;     // DATA[0] = sub-type; 01 = door flags
const uint8_t CAR_INFO_DOORS = 0x01;

uint8_t checksum(uint8_t cmd, uint8_t len, const uint8_t* data);
// Framing: returns the number of bytes, 0 = does not fit in 'cap' or len > RADIO_FRAME_MAX_DATA.
size_t encode(const RadioFrame& f, uint8_t* out, size_t cap);

// Byte-stream parser of the frames from the radio: header, length check, checksum, frame timeout.
class Parser : public RadioRxParser {
public:
    explicit Parser(uint16_t frameTimeoutMs = 30) : timeoutMs_(frameTimeoutMs) {}
    Result feed(uint8_t byte, uint32_t nowMs, RadioFrame& out) override;
    void reset() override;
    const RadioRxStats& stats() const override { return stats_; }

private:
    enum State : uint8_t { WAIT_HEADER, WAIT_CMD, WAIT_LEN, WAIT_DATA, WAIT_SUM };
    State state_ = WAIT_HEADER;
    RadioFrame cur_;
    uint8_t got_ = 0;
    uint32_t lastByteMs_ = 0;
    uint16_t timeoutMs_;
    RadioRxStats stats_;
};

uint8_t keyCode(vehicle::KeyId key);
bool encodeKey(const RadioKeyEvent& e, RadioFrame& out);
bool encodeCarState(const vehicle::DoorState& d, const vehicle::VehicleSettings& s, bool sideSwap, RadioFrame& io);

}  // namespace raiseproto

extern const RadioProtocol kRadioRaise;
