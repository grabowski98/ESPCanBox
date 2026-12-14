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
    tailN_ = 0;
}

Parser::Result Parser::feed(uint8_t byte, uint32_t nowMs, Frame& out) {
    const uint32_t gap = (uint32_t)(nowMs - lastByteMs_);
    lastByteMs_ = nowMs;
    // Frame cut off halfway: start over, so that one lost byte
    // does not shift the reception of all following frames.
    if (state_ != WAIT_HEADER && gap > timeoutMs_) {
        // A C5 tail must come in the same burst as its frame. The held bytes go through the state machine first,
        // so the counters match a parser without the C5 rule (a frame started in them is then cut off here).
        if (state_ == C5_TAIL) dropTail(out);
        if (state_ != WAIT_HEADER) {
            stats_.timeouts++;
            reset();
        }
    }
    return step(byte, out);
}

Parser::Result Parser::dropTail(Frame& out) {
    uint8_t held[C5_TAIL_LEN];
    const uint8_t n = tailN_;
    memcpy(held, tail_, n);
    stats_.badChecksum++;          // the byte at the checksum position of the 2-byte C5 was wrong after all
    reset();
    // Three bytes from WAIT_HEADER can never complete a frame (the shortest has four), so only ACK can come out.
    Result r = NONE;
    for (uint8_t i = 0; i < n; i++)
        if (step(held[i], out) == ACK) r = ACK;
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
            if (byte != checksum(cur_.cmd, cur_.len, cur_.data)) {
                if (cur_.cmd == RADIO_C5 && cur_.len == C5_SENT_LEN) {
                    // Maybe the malformed C5: 'byte' is then its third data byte. Read d3, d4 and CHK as well.
                    cur_.data[2] = byte;
                    tailN_ = 0;
                    state_ = C5_TAIL;
                    return NONE;
                }
                reset();
                stats_.badChecksum++;
                return NONE;
            }
            reset();
            stats_.frames++;
            out = cur_;
            return FRAME;

        case C5_TAIL:
            tail_[tailN_++] = byte;
            if (tailN_ < C5_TAIL_LEN) return NONE;
            cur_.data[3] = tail_[0];
            cur_.data[4] = tail_[1];
            // The radio sums its length byte as sent (02) plus all five data bytes.
            if (tail_[2] == (uint8_t)(checksum(cur_.cmd, C5_REAL_LEN, cur_.data) + C5_REAL_LEN - C5_SENT_LEN)) {
                reset();
                stats_.lengthMismatch++;
                out = cur_;
                out.len = C5_REAL_LEN;
                return FRAME_NO_ACK;
            }
            return dropTail(out);
    }
    reset();
    return NONE;
}

}  // namespace xp
