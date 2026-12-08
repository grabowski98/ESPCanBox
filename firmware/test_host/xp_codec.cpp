// Host test: XP protocol frames (lib/radio_xp/xp_protocol.h).
// xp::encode and xp::Parser round trip; bad checksum, bad length (> 40), truncated frame
// (30 ms timeout), garbage on the line, acknowledgement bytes FF / F3 between frames.
// Checks the behaviour of the current code (changes nothing in it).
//
// Run: bash tools/run_host_tests.sh (README.md, section on tests on recordings).
#include <cstdio>
#include <cstring>

#include "xp_protocol.h"

static int failures = 0;
static int checks = 0;

static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "OK  " : "FAIL", what);
    checks++;
    if (!ok) failures++;
}

static bool sameFrame(const xp::Frame& a, const xp::Frame& b) {
    return a.cmd == b.cmd && a.len == b.len && std::memcmp(a.data, b.data, a.len) == 0;
}

// Feeds bytes to the parser (all in the same millisecond). Returns the number of complete frames,
// leaves the last one in 'last'; also counts the ACK results.
static int feedAll(xp::Parser& p, const uint8_t* buf, size_t n, uint32_t ms, xp::Frame& last, int* acks = nullptr) {
    int frames = 0;
    for (size_t i = 0; i < n; i++) {
        xp::Frame f;
        xp::Parser::Result r = p.feed(buf[i], ms, f);
        if (r == xp::Parser::FRAME) {
            frames++;
            last = f;
        } else if (r == xp::Parser::ACK && acks) {
            (*acks)++;
        }
    }
    return frames;
}

// Reference for the "counters only" test below: the plain state machine of xp::Parser without the watch for the
// malformed C5 (the parser as it was before lengthMismatch existed). Kept here on purpose, apart from the library.
struct PlainParser {
    enum State { HDR, CMD, LEN, DATA, CHK } state = HDR;
    xp::Frame cur;
    uint8_t got = 0;
    uint32_t last = 0;
    uint32_t frames = 0, acks = 0, badChecksum = 0, badLength = 0, timeouts = 0, strayBytes = 0;
    xp::Parser::Result feed(uint8_t b, uint32_t now, xp::Frame& out) {
        if (state != HDR && (uint32_t)(now - last) > 30) {
            timeouts++;
            state = HDR;
        }
        last = now;
        switch (state) {
            case HDR:
                if (b == xp::HEADER) state = CMD;
                else if (b == xp::ACK_FROM_RADIO || b == xp::ACK_FROM_BOX) { acks++; return xp::Parser::ACK; }
                else strayBytes++;
                return xp::Parser::NONE;
            case CMD: cur.cmd = b; state = LEN; return xp::Parser::NONE;
            case LEN:
                if (b > xp::MAX_DATA) { badLength++; state = HDR; return xp::Parser::NONE; }
                cur.len = b;
                got = 0;
                state = b ? DATA : CHK;
                return xp::Parser::NONE;
            case DATA:
                cur.data[got++] = b;
                if (got >= cur.len) state = CHK;
                return xp::Parser::NONE;
            case CHK:
                state = HDR;
                if (b != xp::checksum(cur.cmd, cur.len, cur.data)) { badChecksum++; return xp::Parser::NONE; }
                frames++;
                out = cur;
                return xp::Parser::FRAME;
        }
        return xp::Parser::NONE;
    }
};

int main() {
    uint8_t buf[64];
    xp::Frame got;

    // --- encode: byte layout and checksum ---
    {
        const uint8_t d[] = {0x01, 0x0A};
        xp::Frame f = xp::makeFrame(xp::BOX_POWER, d, 2);      // EA 01 0A
        size_t n = xp::encode(f, buf, sizeof(buf));
        // CHK = ~(EA + 02 + 01 + 0A) = ~F7 = 08
        const uint8_t want[] = {0x2E, 0xEA, 0x02, 0x01, 0x0A, 0x08};
        check(n == 6 && std::memcmp(buf, want, 6) == 0, "encode EA 01 0A = 2E EA 02 01 0A 08");
        check(xp::checksum(0xEA, 2, d) == 0x08, "checksum EA 02 01 0A = 08");
        xp::Frame e;
        e.cmd = 0x71;
        e.len = 0;
        n = xp::encode(e, buf, sizeof(buf));
        check(n == 4 && buf[0] == 0x2E && buf[1] == 0x71 && buf[2] == 0x00 && buf[3] == 0x8E, "encode without data: 2E 71 00 8E");
    }

    // --- encode: limits ---
    {
        xp::Frame f;
        f.cmd = 0x20;
        f.len = 2;
        f.data[0] = 0x14;
        f.data[1] = 0x01;
        check(xp::encode(f, buf, 5) == 0, "encode: buffer 1 byte too small = 0");
        check(xp::encode(f, buf, 6) == 6, "encode: buffer exactly for the frame = 6");
        check(xp::encode(f, buf, 0) == 0, "encode: buffer 0 = 0");
        f.len = xp::MAX_DATA;
        check(xp::encode(f, buf, sizeof(buf)) == (size_t)xp::MAX_DATA + 4, "encode: 40 data bytes = 44");
        f.len = xp::MAX_DATA + 1;
        check(xp::encode(f, buf, sizeof(buf)) == 0, "encode: 41 data bytes = 0");
        f.len = 255;
        check(xp::encode(f, buf, sizeof(buf)) == 0, "encode: length 255 = 0");
        uint8_t src[60];
        for (int i = 0; i < 60; i++) src[i] = (uint8_t)i;
        xp::Frame m = xp::makeFrame(0xCB, src, 60);
        check(m.len == xp::MAX_DATA && m.data[39] == 39, "makeFrame: 60 bytes cut to 40");
        xp::Frame z = xp::makeFrame(0x81, nullptr, 0);
        check(z.cmd == 0x81 && z.len == 0, "makeFrame: without data");
    }

    // --- round trip: every length 0..40, every command, data with bytes 2E / FF / F3 ---
    {
        int bad = 0;
        for (unsigned len = 0; len <= xp::MAX_DATA; len++) {
            xp::Frame f;
            f.cmd = (uint8_t)(0x20 + len * 5);
            f.len = (uint8_t)len;
            for (unsigned i = 0; i < len; i++) f.data[i] = (uint8_t)(len * 7 + i * 13);
            size_t n = xp::encode(f, buf, sizeof(buf));
            xp::Parser p;
            xp::Frame out;
            int frames = feedAll(p, buf, n, 1000, out);
            if (n != len + 4 || frames != 1 || !sameFrame(f, out) || p.stats().frames != 1) bad++;
        }
        check(bad == 0, "there and back: lengths 0..40");

        bad = 0;
        xp::Parser p;       // one parser for all commands, frame after frame
        for (unsigned cmd = 0; cmd <= 0xFF; cmd++) {
            const uint8_t d[] = {0x2E, 0xFF, 0xF3, (uint8_t)cmd};
            xp::Frame f = xp::makeFrame((uint8_t)cmd, d, 4);
            size_t n = xp::encode(f, buf, sizeof(buf));
            xp::Frame out;
            if (feedAll(p, buf, n, 2000 + cmd, out) != 1 || !sameFrame(f, out)) bad++;
        }
        check(bad == 0, "there and back: commands 00..FF with data 2E FF F3");
        check(p.stats().frames == 256 && p.stats().acks == 0 && p.stats().strayBytes == 0 &&
                  p.stats().badChecksum == 0 && p.stats().badLength == 0 && p.stats().timeouts == 0,
              "256 frames, bytes FF / F3 in the data are not acks");
    }

    // --- bad checksum ---
    {
        xp::Parser p;
        const uint8_t d[] = {0x14, 0x01};
        size_t n = xp::encode(xp::makeFrame(0x20, d, 2), buf, sizeof(buf));
        buf[n - 1] ^= 0x01;
        check(feedAll(p, buf, n, 100, got) == 0 && p.stats().badChecksum == 1 && p.stats().frames == 0,
              "bad checksum: frame rejected, counter 1");
        buf[n - 1] ^= 0x01;
        buf[3] ^= 0x80;         // corrupted data byte
        check(feedAll(p, buf, n, 101, got) == 0 && p.stats().badChecksum == 2, "corrupted data byte: rejected");
        buf[3] ^= 0x80;
        check(feedAll(p, buf, n, 102, got) == 1 && got.cmd == 0x20 && got.data[0] == 0x14 && p.stats().frames == 1,
              "after a bad checksum the next good frame goes through");
    }

    // --- malformed C5 of the radio: LEN = 2 with 5 data bytes, checksum over all five ---
    // Bytes as measured on the radio line (captures can_20261111_190551 / 190817). Counted apart, never handed over.
    {
        xp::Parser p;
        const uint8_t c5a[] = {0x2E, 0xC5, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x38};
        const uint8_t c5b[] = {0x2E, 0xC5, 0x02, 0x03, 0x00, 0x00, 0x00, 0x00, 0x35};
        const uint8_t c5c[] = {0x2E, 0xC5, 0x02, 0x00, 0x10, 0x00, 0x00, 0x00, 0x28};
        int frames = feedAll(p, c5a, sizeof(c5a), 100, got) + feedAll(p, c5b, sizeof(c5b), 100, got) +
                     feedAll(p, c5c, sizeof(c5c), 100, got);
        check(frames == 0 && p.stats().lengthMismatch == 3 && p.stats().badChecksum == 0 && p.stats().strayBytes == 0 &&
                  p.stats().frames == 0 && p.stats().acks == 0 && p.stats().timeouts == 0,
              "malformed C5 x3: length mismatch 3, no bad checksum, no garbage, no frame");
        const uint8_t d[] = {0x01, 0x0A};
        size_t n = xp::encode(xp::makeFrame(0xEA, d, 2), buf, sizeof(buf));
        check(feedAll(p, buf, n, 100, got) == 1 && got.cmd == 0xEA && p.stats().frames == 1,
              "after a malformed C5 the next frame goes through");

        // a tail that does not fit the 5-byte checksum stays a line error, counted as before
        xp::Parser q;
        const uint8_t bad[] = {0x2E, 0xC5, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x39};
        check(feedAll(q, bad, sizeof(bad), 100, got) == 0 && q.stats().lengthMismatch == 0 &&
                  q.stats().badChecksum == 1 && q.stats().strayBytes == 3,
              "C5 with a wrong tail: 1 bad checksum + 3 garbage bytes, as before");
        // a well-formed C5 (LEN = 2, 2 data bytes) is an ordinary frame
        const uint8_t d2[] = {0x03, 0x00};
        n = xp::encode(xp::makeFrame(0xC5, d2, 2), buf, sizeof(buf));
        check(feedAll(q, buf, n, 100, got) == 1 && got.cmd == 0xC5 && got.len == 2 && q.stats().lengthMismatch == 0,
              "well-formed C5: a frame");
        // another command with a bad checksum followed by three bytes is never reclassified
        xp::Parser r;
        const uint8_t other[] = {0x2E, 0xC4, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x39};
        check(feedAll(r, other, sizeof(other), 100, got) == 0 && r.stats().lengthMismatch == 0 &&
                  r.stats().badChecksum == 1 && r.stats().strayBytes == 3,
              "other command, same shape: bad checksum, not a length mismatch");
        // the tail must come in the same burst: after the frame timeout it is plain garbage
        xp::Parser t;
        xp::Frame o;
        uint32_t now = 100;
        for (size_t i = 0; i < 6; i++) t.feed(c5a[i], now++, o);
        now += 100;
        for (size_t i = 6; i < sizeof(c5a); i++) t.feed(c5a[i], now++, o);
        check(t.stats().lengthMismatch == 0 && t.stats().badChecksum == 1 && t.stats().strayBytes == 3,
              "C5 tail after a pause: not reclassified");
        // acknowledgement bytes in the tail are still reported as acks (behaviour towards the caller unchanged)
        xp::Parser a;
        const uint8_t withAck[] = {0x2E, 0xC5, 0x02, 0x00, 0x00, 0x00, 0xFF, 0x00, 0x39};
        int acks = 0;
        for (size_t i = 0; i < sizeof(withAck); i++)
            if (a.feed(withAck[i], 100, o) == xp::Parser::ACK) acks++;
        check(acks == 1 && a.stats().lengthMismatch == 1 && a.stats().acks == 1 && a.stats().badChecksum == 0 &&
                  a.stats().strayBytes == 0,
              "malformed C5 with FF in the tail: the FF is still returned as an ack");
        // known limit: a 2E in the tail starts a frame in the state machine. The counters stay sane (nothing
        // goes below zero) and the parser recovers after the frame timeout.
        xp::Parser h;
        const uint8_t withHdr[] = {0x2E, 0xC5, 0x02, 0x00, 0x00, 0x00, 0x2E, 0x00, 0x0A};
        check(feedAll(h, withHdr, sizeof(withHdr), 100, got) == 0 && h.stats().lengthMismatch == 1 &&
                  h.stats().badChecksum == 0 && h.stats().strayBytes == 0 && h.stats().badLength == 0,
              "malformed C5 with 2E in the tail: length mismatch 1, other counters 0");
        check(feedAll(h, buf, n, 200, got) == 1 && got.cmd == 0xC5 && h.stats().timeouts == 1 && h.stats().frames == 1,
              "after a 2E in the tail and a pause the next frame goes through");
    }

    // --- the watch for the malformed C5 changes counters only ---
    // A pseudo-random stream (valid frames, malformed C5 with a right and a wrong tail, C5 with a broken checksum,
    // noise, acknowledgement bytes, pauses) goes through xp::Parser and through the plain state machine above.
    // Every result and every handed-over frame must be the same; badChecksum / strayBytes may differ only by what
    // was moved to lengthMismatch, and never wrap below zero.
    {
        xp::Parser p;
        PlainParser ref;
        uint32_t seed = 0x508C5u;
        auto rnd = [&seed]() { seed = seed * 1664525u + 1013904223u; return (uint8_t)(seed >> 24); };
        uint32_t now = 1000;
        bool same = true, bounded = true;
        long bytes = 0;
        for (int round = 0; round < 20000; round++) {
            uint8_t s[16];
            size_t n = 0;
            const uint8_t kind = rnd() % 8;
            if (kind <= 1) {                    // valid frame, sometimes a C5
                const uint8_t d[] = {rnd(), rnd()};
                n = xp::encode(xp::makeFrame(kind ? 0xC5 : rnd(), d, 2), s, sizeof(s));
            } else if (kind <= 4) {             // malformed C5; kind 4: any tail (right one in 1 of 256)
                const uint8_t d[] = {(uint8_t)(rnd() & 3), rnd(), rnd(), rnd(), rnd()};
                uint8_t sum = 0xC5 + 0x02;
                for (uint8_t b : d) sum = (uint8_t)(sum + b);
                s[n++] = 0x2E; s[n++] = 0xC5; s[n++] = 0x02;
                for (uint8_t b : d) s[n++] = b;
                s[n++] = kind == 4 ? rnd() : (uint8_t)~sum;
            } else if (kind == 5) {             // C5 with a broken checksum, next bytes follow at once
                const uint8_t d[] = {rnd(), rnd()};
                n = xp::encode(xp::makeFrame(0xC5, d, 2), s, sizeof(s));
                s[n - 1] ^= 0x40;
            } else if (kind == 6) {             // noise, with header and ack bytes in it
                const uint8_t pick[] = {0x2E, 0xFF, 0xF3, 0xC5, 0x02, 0x00};
                const uint8_t len = rnd() % 6;
                for (uint8_t i = 0; i < len; i++) s[n++] = (rnd() & 1) ? pick[rnd() % 6] : rnd();
            } else {
                s[n++] = 0xFF;
            }
            const size_t cut = rnd() % 16;      // sometimes a pause in the middle of the burst
            for (size_t i = 0; i < n; i++) {
                if (i == cut) now += 31 + rnd();
                xp::Frame a, b;
                const xp::Parser::Result ra = p.feed(s[i], now, a);
                const xp::Parser::Result rb = ref.feed(s[i], now, b);
                if (ra != rb || (ra == xp::Parser::FRAME && !sameFrame(a, b))) same = false;
                bytes++;
                const xp::ParserStats& st = p.stats();
                if (st.badChecksum + st.lengthMismatch != ref.badChecksum || st.strayBytes > ref.strayBytes ||
                    ref.strayBytes - st.strayBytes > 3 * st.lengthMismatch)
                    bounded = false;
            }
            if ((rnd() & 3) == 0) now += rnd();
        }
        const xp::ParserStats& st = p.stats();
        check(same, "random stream: results and frames equal to the plain state machine");
        check(bounded, "random stream: bad checksum + length mismatch = plain bad checksum, garbage never below zero");
        check(st.frames == ref.frames && st.acks == ref.acks && st.badLength == ref.badLength &&
                  st.timeouts == ref.timeouts,
              "random stream: frames, acks, bad length and timeouts equal to the plain state machine");
        check(bytes > 100000 && st.frames > 1000 && st.lengthMismatch > 1000 && st.badChecksum > 1000 &&
                  st.timeouts > 100,
              "random stream: every kind of event occurred");
        std::printf("      bytes=%ld frames=%lu length mismatch=%lu bad checksum=%lu garbage=%lu timeouts=%lu\n", bytes,
                    (unsigned long)st.frames, (unsigned long)st.lengthMismatch, (unsigned long)st.badChecksum,
                    (unsigned long)st.strayBytes, (unsigned long)st.timeouts);
    }

    // --- bad length (> 40): we do not trust the length from the line ---
    {
        xp::Parser p;
        const uint8_t hdr41[] = {0x2E, 0x20, 41};
        check(feedAll(p, hdr41, 3, 100, got) == 0 && p.stats().badLength == 1, "length 41: rejected at once");
        const uint8_t hdrFF[] = {0x2E, 0x20, 0xFF};
        check(feedAll(p, hdrFF, 3, 100, got) == 0 && p.stats().badLength == 2, "length 255: rejected at once");
        const uint8_t d[] = {0x01, 0x0A};
        size_t n = xp::encode(xp::makeFrame(0xEA, d, 2), buf, sizeof(buf));
        check(feedAll(p, buf, n, 100, got) == 1 && got.cmd == 0xEA, "after a bad length the next frame goes through");
        // length 40 is still valid
        xp::Frame f;
        f.cmd = 0xCB;
        f.len = 40;
        n = xp::encode(f, buf, sizeof(buf));
        check(feedAll(p, buf, n, 100, got) == 1 && got.len == 40 && p.stats().badLength == 2, "length 40: accepted");
    }

    // --- truncated frame: 30 ms timeout between bytes ---
    {
        const uint8_t d[] = {0x38, 0x02, 0xE1};
        size_t n = xp::encode(xp::makeFrame(0x38, d, 3), buf, sizeof(buf));
        {
            xp::Parser p;
            feedAll(p, buf, 4, 1000, got);                       // half a frame
            int fr = feedAll(p, buf, n, 1031, got);              // 31 ms later a whole new frame
            check(fr == 1 && p.stats().timeouts == 1 && got.cmd == 0x38 && got.len == 3,
                  "truncated, a new frame after 31 ms: timeout 1, the new frame accepted");
        }
        {
            xp::Parser p;
            feedAll(p, buf, 4, 1000, got);
            int fr = feedAll(p, buf + 4, n - 4, 1030, got);      // exactly 30 ms: still the same frame
            check(fr == 1 && p.stats().timeouts == 0, "gap of exactly 30 ms: frame completed");
        }
        {
            xp::Parser p;
            feedAll(p, buf, 4, 1000, got);
            int fr = feedAll(p, buf + 4, n - 4, 1031, got);      // the rest after the timeout: does not get glued on
            check(fr == 0 && p.stats().timeouts == 1 && p.stats().frames == 0, "gap of 31 ms: the rest of the frame rejected");
            check(p.stats().strayBytes == n - 4, "the rest of the truncated frame counted as bytes outside frames");
        }
        {
            xp::Parser p;                                        // the millisecond counter wraps through zero
            feedAll(p, buf, 4, 0xFFFFFFF0u, got);
            int fr = feedAll(p, buf + 4, n - 4, 0x00000005u, got);   // 21 ms later
            check(fr == 1 && p.stats().timeouts == 0, "time wrapping through zero in the middle of a frame (21 ms): no timeout");
            feedAll(p, buf, 4, 0xFFFFFFF0u, got);
            fr = feedAll(p, buf, n, 0x00000010u, got);           // 32 ms later
            check(fr == 1 && p.stats().timeouts == 1, "time wrapping through zero, gap of 32 ms: timeout");
        }
        {
            xp::Parser p(5);                                     // custom timeout
            feedAll(p, buf, 4, 100, got);
            check(feedAll(p, buf, n, 106, got) == 1 && p.stats().timeouts == 1, "timeout set to 5 ms: a gap of 6 ms cuts");
        }
        {
            xp::Parser p;                                        // a long silence BETWEEN frames is not a timeout
            feedAll(p, buf, n, 100, got);
            check(feedAll(p, buf, n, 60100, got) == 1 && p.stats().timeouts == 0 && p.stats().frames == 2,
                  "a minute of silence between frames: no timeout");
        }
    }

    // --- garbage on the line ---
    {
        xp::Parser p;
        const char* text = "SS-PS004 AIAP\r\n";               // text without byte 2E
        int acks = 0;
        check(feedAll(p, (const uint8_t*)text, std::strlen(text), 100, got, &acks) == 0 && acks == 0 &&
                  p.stats().strayBytes == std::strlen(text) && p.stats().frames == 0,
              "text on the line: only bytes outside frames");
        const uint8_t d[] = {0x00};
        size_t n = xp::encode(xp::makeFrame(0x44, d, 1), buf, sizeof(buf));
        check(feedAll(p, buf, n, 200, got) == 1 && got.cmd == 0x44, "after garbage a frame goes through");
        const uint8_t zeros[8] = {0};
        check(feedAll(p, zeros, 8, 300, got) == 0 && p.stats().strayBytes == std::strlen(text) + 8, "zeros on the line: bytes outside frames");
        // garbage with byte 2E imitates a frame start; after the timeout the parser returns to receiving
        const uint8_t fake[] = {0x2E, 0x55};
        feedAll(p, fake, 2, 400, got);
        check(feedAll(p, buf, n, 431, got) == 1 && p.stats().timeouts == 1, "false header 2E: a frame goes through after 31 ms");
    }

    // --- acknowledgement bytes FF / F3 between frames ---
    {
        xp::Parser p;
        const uint8_t d[] = {0x14, 0x01};
        size_t n = xp::encode(xp::makeFrame(0x20, d, 2), buf, sizeof(buf));
        uint8_t line[64];
        size_t k = 0;
        line[k++] = 0xFF;
        std::memcpy(line + k, buf, n);
        k += n;
        line[k++] = 0xF3;
        line[k++] = 0xFF;
        std::memcpy(line + k, buf, n);
        k += n;
        line[k++] = 0xF3;
        int acks = 0;
        int fr = feedAll(p, line, k, 100, got, &acks);
        check(fr == 2 && acks == 4, "FF frame F3 FF frame F3: 2 frames, 4 acks");
        check(p.stats().frames == 2 && p.stats().acks == 4 && p.stats().strayBytes == 0 && p.stats().badChecksum == 0,
              "counters: frames 2, acks 4, no errors");
        xp::Frame f;
        check(p.feed(0xFF, 200, f) == xp::Parser::ACK && p.feed(0xF3, 200, f) == xp::Parser::ACK, "FF and F3 outside a frame = ACK");
        check(p.feed(0x00, 200, f) == xp::Parser::NONE, "another byte outside a frame = NONE");
        // reset() in the middle of a frame: the next frame goes through immediately
        feedAll(p, buf, 3, 300, got);
        p.reset();
        check(feedAll(p, buf, n, 300, got) == 1 && p.stats().timeouts == 0, "reset() in the middle of a frame: the next goes through");
    }

    // --- RadioRxClock (lib/core/radio_protocol.h): parser time when the bytes are read from a buffer ---
    // Review: with the loop time a loop pass stalled for more than 30 ms in the middle of a frame made a frame that
    // had fully arrived in the UART buffer look cut off. The clock only advances while the buffer is seen empty.
    {
        uint8_t buf[64];
        const uint8_t data[2] = {0x01, 0x01};
        size_t n = xp::encode(xp::makeFrame(0x80, data, 2), buf, sizeof(buf));
        {
            // Loop every 1 ms; the first 2 bytes in one pass, then a 50 ms stall, the rest already waiting.
            xp::Parser p;
            RadioRxClock c;
            xp::Frame got;
            c.observe(1000, true);
            uint32_t t = c.observe(1001, false);             // bytes waiting
            int fr = feedAll(p, buf, 2, t, got);
            c.observe(1002, true);                           // buffer drained, the rest not yet there
            t = c.observe(1052, false);                      // after the stall: the rest is in the buffer
            fr += feedAll(p, buf + 2, n - 2, t, got);
            check(fr == 1 && p.stats().timeouts == 0 && got.cmd == 0x80,
                  "RadioRxClock: loop stalled 50 ms, rest of the frame already buffered: frame accepted");
            // the same bytes with the loop time (behaviour before the fix): timeout
            xp::Parser q;
            feedAll(q, buf, 2, 1001, got);
            check(feedAll(q, buf + 2, n - 2, 1052, got) == 0 && q.stats().timeouts == 1,
                  "the same bytes with the loop time: the frame was taken for cut off (the reviewed defect)");
        }
        {
            // A real gap on the line: the buffer is seen empty for 40 ms between the halves of the frame.
            xp::Parser p;
            RadioRxClock c;
            xp::Frame got;
            uint32_t t = c.observe(2000, false);
            feedAll(p, buf, 2, t, got);
            for (uint32_t ms = 2001; ms <= 2040; ms++) c.observe(ms, true);
            t = c.observe(2041, false);
            check(feedAll(p, buf + 2, n - 2, t, got) == 0 && p.stats().timeouts == 1,
                  "RadioRxClock: buffer empty for 40 ms in the middle of a frame: still a timeout");
        }
        {
            // 30 ms seen empty (equal to the timeout), across the counter wrap: no timeout.
            xp::Parser p;
            RadioRxClock c;
            xp::Frame got;
            uint32_t t = c.observe(0xFFFFFFF0u, false);
            feedAll(p, buf, 2, t, got);
            for (uint32_t k = 1; k <= 30; k++) c.observe(0xFFFFFFF0u + k, true);
            t = c.observe(0xFFFFFFF0u + 31, false);
            check(feedAll(p, buf + 2, n - 2, t, got) == 1 && p.stats().timeouts == 0,
                  "RadioRxClock: 30 ms seen empty across the counter wrap: frame accepted");
        }
    }

    std::printf("checks: %d, errors: %d\n", checks, failures);
    std::printf("\n%s\n", failures == 0 ? "RESULT: MATCH" : "RESULT: ERRORS");
    return failures == 0 ? 0 : 1;
}
