// Radio protocol Raise, "Volkswagen" variant (protocol_raise.h). Works only on car-neutral data
// (vehicle_signals.h) and RadioFrame: no CAN identifier.
#include "protocol_raise.h"

#include <string.h>

namespace raiseproto {

uint8_t checksum(uint8_t cmd, uint8_t len, const uint8_t* data) {
    uint8_t sum = (uint8_t)(cmd + len);
    for (uint8_t i = 0; i < len; i++) sum = (uint8_t)(sum + data[i]);
    return (uint8_t)(0xFF - sum);
}

size_t encode(const RadioFrame& f, uint8_t* out, size_t cap) {
    if (f.len > RADIO_FRAME_MAX_DATA) return 0;      // never trust a length: the buffer has RADIO_FRAME_MAX_DATA
    const size_t total = (size_t)f.len + 4;          // header, command, length, data, checksum
    if (cap < total) return 0;
    out[0] = HEADER;
    out[1] = f.cmd;
    out[2] = f.len;
    memcpy(out + 3, f.data, f.len);
    out[3 + f.len] = checksum(f.cmd, f.len, f.data);
    return total;
}

void Parser::reset() {
    state_ = WAIT_HEADER;
    got_ = 0;
}

RadioRxParser::Result Parser::feed(uint8_t byte, uint32_t nowMs, RadioFrame& out) {
    // Frame cut off halfway: start over, so that one lost byte does not shift the following frames.
    if (state_ != WAIT_HEADER && (uint32_t)(nowMs - lastByteMs_) > timeoutMs_) {
        stats_.timeouts++;
        reset();
    }
    lastByteMs_ = nowMs;
    switch (state_) {
        case WAIT_HEADER:
            if (byte == HEADER) state_ = WAIT_CMD;
            else stats_.strayBytes++;               // includes acknowledgement bytes of the radio, if it sends any
            return NONE;
        case WAIT_CMD:
            cur_ = RadioFrame();
            cur_.cmd = byte;
            state_ = WAIT_LEN;
            return NONE;
        case WAIT_LEN:
            if (byte > RADIO_FRAME_MAX_DATA) {        // the length from the line is checked before use
                stats_.badLength++;
                reset();
                return NONE;
            }
            cur_.len = byte;
            got_ = 0;
            state_ = byte ? WAIT_DATA : WAIT_SUM;
            return NONE;
        case WAIT_DATA:
            cur_.data[got_++] = byte;
            if (got_ >= cur_.len) state_ = WAIT_SUM;
            return NONE;
        case WAIT_SUM:
            reset();
            if (byte != checksum(cur_.cmd, cur_.len, cur_.data)) {
                stats_.badChecksum++;
                return NONE;
            }
            stats_.frames++;
            out = cur_;
            return FRAME;
    }
    reset();
    return NONE;
}

namespace {

Parser s_rxParser;     // one parser per program (src/radio_uart.cpp uses it through RadioProtocol::rxParser)

void start(RadioFrame& f, uint8_t cmd, uint8_t len) {
    f = RadioFrame();
    f.cmd = cmd;
    f.len = len;
}

// The radio's commands are not used: every frame from it is only counted.
uint8_t decodeRadioFrame(const RadioFrame& f, RadioInfo& info) {
    (void)f;
    info.unknownCount++;
    return 0;
}

}  // namespace

uint8_t keyCode(vehicle::KeyId key) {
    using vehicle::KeyId;
    switch (key) {
        case KeyId::VOLUME_UP: return 0x01;
        case KeyId::VOLUME_DOWN: return 0x02;
        case KeyId::NEXT: return 0x03;
        case KeyId::PREV: return 0x04;
        case KeyId::PHONE: return 0x05;
        case KeyId::TEL: return 0x05;
        case KeyId::MUTE: return 0x06;
        case KeyId::SOURCE: return 0x07;
        default: return 0;                           // every other key: not sent to this radio
    }
}

// State 2 (held) is sent as 1: the sources know only pressed (1) and released (0).
bool encodeKey(const RadioKeyEvent& e, RadioFrame& out) {
    start(out, CMD_KEY, 2);
    out.data[0] = e.code;
    out.data[1] = e.state == 0 ? 0 : 1;
    return true;
}

// Doors only; the vehicle settings have no frame in this protocol. sideSwap: left and right swapped
// (console "doorswap", e.g. a right-hand drive car).
bool encodeCarState(const vehicle::DoorState& d, const vehicle::VehicleSettings& s, bool sideSwap, RadioFrame& io) {
    (void)s;
    if (!d.valid) return false;
    bool fl = d.open & vehicle::DOOR_DRIVER, fr = d.open & vehicle::DOOR_PASSENGER;
    bool rl = d.open & vehicle::DOOR_REAR_LEFT, rr = d.open & vehicle::DOOR_REAR_RIGHT;
    if (sideSwap) {
        bool t = fl; fl = fr; fr = t;
        t = rl; rl = rr; rr = t;
    }
    start(io, CMD_CAR_INFO, 2);
    io.data[0] = CAR_INFO_DOORS;
    io.data[1] = (uint8_t)((fl ? 0x01 : 0) | (fr ? 0x02 : 0) | (rl ? 0x04 : 0) | (rr ? 0x08 : 0) |
                           ((d.open & vehicle::DOOR_BOOT) ? 0x10 : 0));
    return true;
}

}  // namespace raiseproto

const RadioProtocol kRadioRaise = {
    "raise",
    raiseproto::UART_BAUD,
    raiseproto::keyCode,
    // car data for the radio screen: doors only
    nullptr,                              // steering angle (scale not described publicly)
    nullptr,                              // trip computer
    nullptr,                              // outside temperature
    nullptr,                              // economy mode
    nullptr,                              // climate control
    raiseproto::encodeCarState,           // doors (frame 41, sub-type 01)
    nullptr,                              // settings present
    // line
    raiseproto::encode,
    &raiseproto::s_rxParser,
    false, 0,                             // no acknowledgement byte
    10,                                   // 10 ms between frames (as XP; one 6-byte frame takes 1.6 ms)
    // session frames
    nullptr,                              // power: no such frame
    raiseproto::encodeKey,
    nullptr, 0,                           // parking sensors: no agreeing description
    nullptr,                              // obstacle
    nullptr,                              // version
    // from the radio
    raiseproto::decodeRadioFrame,
    nullptr,                              // no commands from this radio
    // tables
    nullptr, 0,                           // no latch keys
    nullptr, 0,                           // no rate limits
    1,                                    // state frames told apart by DATA[0] (frame 41 has sub-types)
    false,                                // no vehicle settings commands
    "Raise, Volkswagen variant (radio setting: VW Raise)",
    true,                                 // from public descriptions, unchecked on a radio
};
