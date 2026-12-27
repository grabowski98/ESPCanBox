// Firmware update over the USB console: line parser and session state machine (usb_ota.h).
#include "usb_ota.h"

#include <stdio.h>
#include <string.h>

#include "ota_accept.h"
#include "web_auth.h"     // webauth::base64Decode

namespace usbota {

bool imageHeaderOk(const uint8_t* b, size_t n) {
    if (b == nullptr || n < 0x24) return false;
    return b[0] == 0xE9 &&                                   // ESP image header
           b[12] == 0x09 && b[13] == 0x00 &&                 // chip_id = ESP32-S3
           b[0x20] == 0x32 && b[0x21] == 0x54 && b[0x22] == 0xCD && b[0x23] == 0xAB;   // application description
}

bool isOtaLine(const char* line) {
    return line != nullptr && strncmp(line, "ota", 3) == 0 && (line[3] == 0 || line[3] == ' ');
}

// ---------- small parsers (strict: digits only, no sign, no overflow) ----------

// Decimal number up to the next space or the end; 'end' = first character after it.
static bool parseU32(const char* s, uint32_t& out, const char*& end) {
    uint64_t v = 0;
    size_t n = 0;
    while (s[n] >= '0' && s[n] <= '9') {
        v = v * 10 + (uint64_t)(s[n] - '0');
        if (v > 0xFFFFFFFFull || n >= 10) return false;
        n++;
    }
    if (n == 0 || (s[n] != 0 && s[n] != ' ')) return false;
    out = (uint32_t)v;
    end = s + n;
    return true;
}

static int hexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Exactly 64 hex digits and the end of the line.
static bool parseSha(const char* s, uint8_t out[Sha256::DIGEST]) {
    for (size_t i = 0; i < Sha256::DIGEST; i++) {
        const int hi = hexVal(s[2 * i]);
        const int lo = hi < 0 ? -1 : hexVal(s[2 * i + 1]);
        if (hi < 0 || lo < 0) return false;
        out[i] = (uint8_t)(hi * 16 + lo);
    }
    return s[2 * Sha256::DIGEST] == 0;
}

// The word 'w' followed by the end or a space; 'rest' = text after the space ("" at the end).
static bool word(const char* s, const char* w, const char*& rest) {
    const size_t n = strlen(w);
    if (strncmp(s, w, n) != 0 || (s[n] != 0 && s[n] != ' ')) return false;
    rest = s[n] == ' ' ? s + n + 1 : s + n;
    return true;
}

// ---------- session ----------

void Session::setLast(const char* s) {
    strncpy(last_, s, sizeof(last_) - 1);
    last_[sizeof(last_) - 1] = 0;
}

void Session::fail(const char* reason, char* out, size_t cap) {
    if (state_ == State::RECEIVING) port_.abort(reason, next_);
    state_ = State::IDLE;
    setLast(reason);
    snprintf(out, cap, "#ota err %s", reason);
}

const char* Session::flush() {
    if (fill_ == 0) return nullptr;
    // The first block is checked before anything reaches the flash (as step B over Wi-Fi).
    if (written_ == 0 && !imageHeaderOk(block_, fill_)) return "bad_image";
    scan_.feed(block_, fill_);
    const char* e = port_.write(block_, fill_);
    if (e != nullptr) return e;
    written_ += (uint32_t)fill_;
    fill_ = 0;
    return nullptr;
}

bool Session::handle(const char* line, const Inputs& in, char* out, size_t cap) {
    if (!isOtaLine(line)) return false;
    out[0] = 0;
    const char* args = line[3] == ' ' ? line + 4 : line + 3;
    const char* rest = nullptr;
    // Any "ota" line keeps a running session alive (also a status query from a slow host).
    if (state_ == State::RECEIVING) lastMs_ = in.now;
    if (word(args, "begin", rest)) {
        doBegin(rest, in, out, cap);
    } else if (word(args, "data", rest)) {
        doData(rest, in, out, cap);
    } else if (strcmp(args, "end") == 0) {
        doEnd(in, out, cap);
    } else if (strcmp(args, "abort") == 0) {
        if (state_ == State::DONE) {
            snprintf(out, cap, "#ota err restart_pending");
        } else {
            if (state_ == State::RECEIVING) {
                port_.abort("aborted", next_);
                setLast("aborted");
            }
            state_ = State::IDLE;
            snprintf(out, cap, "#ota ok abort");
        }
    } else if (strcmp(args, "status") == 0) {
        const char* st = state_ == State::RECEIVING ? "receiving" : state_ == State::DONE ? "restart" : "idle";
        snprintf(out, cap, "#ota status %s %lu %lu %s", st, (unsigned long)next_, (unsigned long)size_, last_);
    } else {
        snprintf(out, cap, "#ota err usage");
    }
    return true;
}

void Session::doBegin(const char* args, const Inputs& in, char* out, size_t cap) {
    uint32_t size = 0;
    const char* end = nullptr;
    uint8_t want[Sha256::DIGEST];
    if (!parseU32(args, size, end) || *end != ' ' || !parseSha(end + 1, want)) {
        snprintf(out, cap, "#ota err usage");
        return;
    }
    // A running or finished session stays as it is: the host must "ota abort" first.
    if (state_ != State::IDLE) {
        snprintf(out, cap, "#ota err %s", state_ == State::DONE ? "restart_pending" : "busy");
        return;
    }
    const char* why = nullptr;
    if (size < MIN_IMAGE) why = "bad_image";
    else if (size > port_.slotSize()) why = "too_large";
    else if (in.carHold != nullptr) why = in.carHold;
    else if (in.savesPending) why = "saves_pending";
    else why = port_.claim(size);
    if (why != nullptr) {
        setLast(why);
        snprintf(out, cap, "#ota err %s", why);
        return;
    }
    memcpy(want_, want, sizeof(want_));
    sha_.reset();
    scan_.reset();
    state_ = State::RECEIVING;
    size_ = size;
    next_ = 0;
    written_ = 0;
    fill_ = 0;
    lastOff_ = 0;
    lastLen_ = 0;
    lastMs_ = in.now;
    endReply_[0] = 0;
    setLast("none");
    snprintf(out, cap, "#ota ok begin %u", (unsigned)MAX_CHUNK);
}

void Session::doData(const char* args, const Inputs& in, char* out, size_t cap) {
    if (state_ != State::RECEIVING) {
        snprintf(out, cap, "#ota err %s", state_ == State::DONE ? "restart_pending" : "idle");
        return;
    }
    if (in.carHold != nullptr) {
        fail(in.carHold, out, cap);
        return;
    }
    uint32_t off = 0;
    const char* end = nullptr;
    if (!parseU32(args, off, end) || *end != ' ') {
        snprintf(out, cap, "#ota retry data %lu", (unsigned long)next_);
        return;
    }
    const char* b64 = end + 1;
    const size_t b64Len = strlen(b64);
    const size_t n = b64Len > B64_MAX ? SIZE_MAX : webauth::base64Decode(b64, b64Len, chunk_, sizeof(chunk_));
    if (n == SIZE_MAX || n == 0) {
        snprintf(out, cap, "#ota retry data %lu", (unsigned long)next_);
        return;
    }
    // The last accepted line again (its reply was lost): acknowledged, not written twice.
    if (lastLen_ != 0 && off == lastOff_ && n == lastLen_ && lastOff_ + lastLen_ == next_) {
        snprintf(out, cap, "#ota ok %lu", (unsigned long)next_);
        return;
    }
    if (off != next_) {
        snprintf(out, cap, "#ota retry offset %lu", (unsigned long)next_);
        return;
    }
    if ((uint64_t)off + n > size_) {                 // more than announced: a host error, not a line error
        fail("size", out, cap);
        return;
    }
    sha_.update(chunk_, n);
    size_t done = 0;
    while (done < n) {
        size_t take = BLOCK - fill_;
        if (take > n - done) take = n - done;
        memcpy(block_ + fill_, chunk_ + done, take);
        fill_ += take;
        done += take;
        if (fill_ == BLOCK) {
            const char* e = flush();
            if (e != nullptr) {
                fail(e, out, cap);
                return;
            }
        }
    }
    lastOff_ = off;
    lastLen_ = (uint32_t)n;
    next_ = off + (uint32_t)n;
    snprintf(out, cap, "#ota ok %lu", (unsigned long)next_);
}

void Session::doEnd(const Inputs& in, char* out, size_t cap) {
    if (state_ == State::DONE) {                     // reply of the first "ota end" was lost
        snprintf(out, cap, "%s", endReply_);
        return;
    }
    if (state_ != State::RECEIVING) {
        snprintf(out, cap, "#ota err idle");
        return;
    }
    if (next_ != size_) {
        snprintf(out, cap, "#ota retry offset %lu", (unsigned long)next_);
        return;
    }
    if (in.carHold != nullptr) {
        fail(in.carHold, out, cap);
        return;
    }
    uint8_t got[Sha256::DIGEST];
    sha_.finish(got);
    if (memcmp(got, want_, sizeof(got)) != 0) {
        fail("sha256", out, cap);
        return;
    }
    const char* e = flush();
    if (e != nullptr) {
        fail(e, out, cap);
        return;
    }
    // The device marker, the same rules as step E over Wi-Fi (ota_accept.h). No consents over USB: an image without the
    // network panel, for another board, in another operating mode, or with another CAN transmit capability or set of
    // transmitted frames is refused (docs: console.md).
    const otaaccept::Verdict v =
        otaaccept::check(running_, scan_.found() ? &scan_.ident() : nullptr, product_, otaaccept::Consents());
    if (v.code != 0) {
        fail(v.err, out, cap);
        return;
    }
    const FwIdent& id = scan_.ident();
    // Version text from the image is untrusted: printable characters without spaces, at most 15.
    char ver[sizeof(id.version)];
    size_t nv = 0;
    for (; nv < sizeof(id.version) - 1 && id.version[nv] != 0; nv++) {
        const char c = id.version[nv];
        ver[nv] = (c > ' ' && c < 0x7F) ? c : '?';
    }
    if (nv == 0) ver[nv++] = '?';
    ver[nv] = 0;
    e = port_.finish(size_, ver);
    if (e != nullptr) {
        // The Port has released its part (handle, claim); the session ends without another abort.
        state_ = State::IDLE;
        setLast(e);
        snprintf(out, cap, "#ota err %s", e);
        return;
    }
    state_ = State::DONE;
    setLast("ok");
    snprintf(endReply_, sizeof(endReply_), "#ota ok end %lu %s", (unsigned long)size_, ver);
    snprintf(out, cap, "%s", endReply_);
}

void Session::poll(const Inputs& in, char* out, size_t cap) {
    out[0] = 0;
    if (state_ != State::RECEIVING) return;
    if (in.carHold != nullptr) {
        fail(in.carHold, out, cap);
    } else if ((uint32_t)(in.now - lastMs_) >= IDLE_TIMEOUT_MS) {
        fail("timeout", out, cap);
    }
}

void Session::lineTooLong(char* out, size_t cap) {
    if (state_ == State::RECEIVING) snprintf(out, cap, "#ota retry data %lu", (unsigned long)next_);
    else snprintf(out, cap, "#ota err usage");
}

}  // namespace usbota
