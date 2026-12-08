#include "xp_protocol.h"

#include <string.h>

namespace xp {

uint8_t checksum(uint8_t cmd, uint8_t len, const uint8_t* data) {
    uint8_t sum = (uint8_t)(cmd + len);
    for (uint8_t i = 0; i < len; i++) sum = (uint8_t)(sum + data[i]);
    return (uint8_t)~sum;
}

size_t encode(const Frame& f, uint8_t* out, size_t capacity) {
    if (f.len > MAX_DATA) return 0;
    size_t total = (size_t)f.len + 4;          // header, command, length, data, checksum
    if (capacity < total) return 0;
    out[0] = HEADER;
    out[1] = f.cmd;
    out[2] = f.len;
    memcpy(out + 3, f.data, f.len);
    out[3 + f.len] = checksum(f.cmd, f.len, f.data);
    return total;
}

Frame makeFrame(uint8_t cmd, const uint8_t* data, uint8_t len) {
    Frame f;
    f.cmd = cmd;
    f.len = len > MAX_DATA ? MAX_DATA : len;
    if (data && f.len) memcpy(f.data, data, f.len);
    return f;
}

void Parser::reset() {
    state_ = WAIT_HEADER;
    got_ = 0;
}

Parser::Result Parser::feed(uint8_t byte, uint32_t nowMs, Frame& out) {
    const uint32_t gap = (uint32_t)(nowMs - lastByteMs_);
    // Frame cut off halfway: start over, so that one lost byte
    // does not shift the reception of all following frames.
    if (state_ != WAIT_HEADER && gap > timeoutMs_) {
        stats_.timeouts++;
        reset();
    }
    if (tailLeft_ && gap > timeoutMs_) tailLeft_ = 0;      // the tail belongs to the same burst as its frame
    lastByteMs_ = nowMs;

    const bool watching = tailLeft_ != 0;                  // this byte is a tail byte of a possible malformed C5
    const uint32_t strayBefore = stats_.strayBytes;
    const Result r = step(byte, out);
    if (watching) {
        if (stats_.strayBytes != strayBefore) tailStray_++;
        if (--tailLeft_ > 0) {
            tailSum_ = (uint8_t)(tailSum_ + byte);
        } else if (byte == (uint8_t)~tailSum_) {
            // The known malformed frame, not a line error: move it to its own counter. Counters only.
            stats_.lengthMismatch++;
            stats_.badChecksum--;
            stats_.strayBytes -= tailStray_;
        }
    }
    return r;
}

Parser::Result Parser::step(uint8_t byte, Frame& out) {
    switch (state_) {
        case WAIT_HEADER:
            if (byte == HEADER) {
                state_ = WAIT_CMD;
            } else if (byte == ACK_FROM_RADIO || byte == ACK_FROM_BOX) {
                stats_.acks++;
                return ACK;
            } else {
                stats_.strayBytes++;
            }
            return NONE;

        case WAIT_CMD:
            cur_.cmd = byte;
            state_ = WAIT_LEN;
            return NONE;

        case WAIT_LEN:
            if (byte > MAX_DATA) {             // we do not trust the length from the line
                stats_.badLength++;
                reset();
                return NONE;
            }
            cur_.len = byte;
            got_ = 0;
            state_ = byte ? WAIT_DATA : WAIT_CHECKSUM;
            return NONE;

        case WAIT_DATA:
            cur_.data[got_++] = byte;
            if (got_ >= cur_.len) state_ = WAIT_CHECKSUM;
            return NONE;

        case WAIT_CHECKSUM:
            reset();
            if (byte != checksum(cur_.cmd, cur_.len, cur_.data)) {
                stats_.badChecksum++;
                if (cur_.cmd == RADIO_C5 && cur_.len == C5_SENT_LEN) {
                    // Maybe the malformed C5: 'byte' is then its third data byte. Watch the next three bytes.
                    tailSum_ = (uint8_t)(~checksum(cur_.cmd, cur_.len, cur_.data) + byte);
                    tailLeft_ = C5_TAIL;
                    tailStray_ = 0;
                }
                return NONE;
            }
            stats_.frames++;
            out = cur_;
            return FRAME;
    }
    reset();
    return NONE;
}

}  // namespace xp
