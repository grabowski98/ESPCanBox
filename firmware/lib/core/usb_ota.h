// Firmware update over the USB console, line by line (command "ota"). Interface description for tools and
// the tablet app: docs/en/reference/console.md, section "Firmware update over USB". No hardware here: the
// flash side is behind the Port interface (src/net/ota_usb.cpp on the device, a fake in test_host/usb_ota.cpp).
//
//   ota begin <size> <sha256 hex>   ->  #ota ok begin <maxChunk>          | #ota err <reason>
//   ota data <offset> <base64>      ->  #ota ok <next>                    | #ota retry <offset|data> <next> | #ota err <reason>
//   ota end                         ->  #ota ok end <size> <version>      | #ota retry offset <next>        | #ota err <reason>
//   ota abort                       ->  #ota ok abort                     | #ota err restart_pending
//   ota status                      ->  #ota status <idle|receiving|restart> <next> <size> <last>
//
// Rules:
//  - "#ota err" after data / end means the session has ended (the slot write is aborted); after begin it means
//    no session was started (a session already running is left as it was). "#ota retry" keeps the session:
//    the host sends again from <next>.
//  - The same data line repeated (same offset and length as the last accepted one) is answered "#ota ok <next>"
//    and not written again: a lost reply can be repaired by sending the line again.
//  - Data are collected into BLOCK-byte blocks; a block goes to the Port when it is full (and the last one at
//    "ota end"), so the flash is written at most once per BLOCK bytes, like the upload over Wi-Fi.
//  - Before the first write the start of the image is checked as over Wi-Fi (ESP image header, ESP32-S3 chip,
//    application description). At "ota end": size, SHA-256 of everything received, the FwIdent marker (same
//    product, has the network panel, same board, operating mode and transmitted CAN frames as the running program:
//    ota_accept.h),
//    then Port::finish (on the device: esp_ota_end, which checks the image again, and the boot switch).
//  - IDLE_TIMEOUT_MS without an "ota" line, or the car needing the device, ends the session (poll()).
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "fw_ident.h"
#include "fw_sha256.h"

namespace usbota {

const size_t MAX_CHUNK = 512;               // bytes of image per "ota data" line
const size_t B64_MAX = (MAX_CHUNK + 2) / 3 * 4;   // 684 base64 characters
// Longest "ota" line with the terminating zero: "ota data " (9) + offset (up to 10 digits) + ' ' + 684 = 704.
const size_t LINE_CAP = 720;
const size_t BLOCK = 4096;                  // flash write unit (one erase sector, as OTA_CHUNK over Wi-Fi)
const uint32_t IDLE_TIMEOUT_MS = 30000;
const uint32_t MIN_IMAGE = 65536;           // as OTA_MIN_IMAGE over Wi-Fi
const size_t REPLY_MAX = 96;                // longest reply line with the zero

// Image start check, the same bytes as step B of the upload over Wi-Fi (src/net/ota.h): byte 0 = 0xE9,
// bytes 12-13 = 09 00 (ESP32-S3), bytes 0x20..0x23 = 32 54 CD AB (application description).
bool imageHeaderOk(const uint8_t* b, size_t n);

// "ota" or "ota ..." (the command word, so "otax" is not ours).
bool isOtaLine(const char* line);

// Flash side. Every function returns nullptr on success, otherwise a short reason word (no spaces).
class Port {
public:
    virtual ~Port() {}
    // Largest image (size of the free firmware slot).
    virtual uint32_t slotSize() = 0;
    // Takes the update claim shared with the upload over Wi-Fi ("busy", "ota_pending", "restart_pending" ...).
    virtual const char* claim(uint32_t size) = 0;
    // Writes the next part of the image (the first call opens the slot).
    virtual const char* write(const uint8_t* data, size_t n) = 0;
    // After the last write and all checks of the session: verify the image, switch the boot slot, schedule
    // the restart. On failure the Port has already released what it held.
    virtual const char* finish(uint32_t size, const char* version) = 0;
    // Ends a session that did not finish (any reason, including a host abort). Must be safe to call when
    // nothing has been written yet. 'bytes' = bytes accepted so far.
    virtual void abort(const char* reason, uint32_t bytes) = 0;
};

struct Inputs {
    uint32_t now = 0;
    // Not nullptr = no session may start or continue: "car_busy" (reverse or active sensors) or "not_parked" (the car
    // moves), restartrules::uploadHold().
    const char* carHold = nullptr;
    bool savesPending = false;   // a deferred settings write is waiting: no new session
};

enum class State : uint8_t { IDLE, RECEIVING, DONE };

class Session {
public:
    // block: BLOCK bytes from the caller (static). running / product: identity of the running program.
    Session(Port& port, uint8_t* block, const FwIdent& running, const char* product)
        : port_(port), block_(block), running_(running), product_(product), scan_(running.magic) {}

    // One console line. false = not an "ota" line (out untouched). true = handled; 'out' holds one reply
    // line without the line end (cap >= REPLY_MAX).
    bool handle(const char* line, const Inputs& in, char* out, size_t cap);
    // Call on every loop pass. Ends the session on timeout or when the car needs the device; then 'out'
    // holds the "#ota err ..." line, otherwise out[0] == 0.
    void poll(const Inputs& in, char* out, size_t cap);
    // An "ota ..." line too long for the console buffer (dropped whole by the line assembler).
    void lineTooLong(char* out, size_t cap);

    State state() const { return state_; }
    uint32_t next() const { return next_; }
    uint32_t size() const { return size_; }
    const char* last() const { return last_; }    // "none", "ok" or the reason of the last failure

private:
    void doBegin(const char* args, const Inputs& in, char* out, size_t cap);
    void doData(const char* args, const Inputs& in, char* out, size_t cap);
    void doEnd(const Inputs& in, char* out, size_t cap);
    void fail(const char* reason, char* out, size_t cap);   // abort + "#ota err <reason>"
    const char* flush();                                    // block -> Port (header check on the first)
    void setLast(const char* s);

    Port& port_;
    uint8_t* block_;
    const FwIdent& running_;
    const char* product_;
    IdentScanner scan_;
    Sha256 sha_;
    uint8_t want_[Sha256::DIGEST] = {0};
    uint8_t chunk_[MAX_CHUNK] = {0};        // decoded data line
    State state_ = State::IDLE;
    uint32_t size_ = 0;
    uint32_t next_ = 0;
    uint32_t written_ = 0;                  // bytes handed to the Port
    size_t fill_ = 0;                       // bytes in block_
    uint32_t lastOff_ = 0;
    uint32_t lastLen_ = 0;                  // 0 = no data line accepted yet
    uint32_t lastMs_ = 0;
    char last_[20] = "none";
    char endReply_[REPLY_MAX] = {0};        // repeated for a second "ota end" after success
};

}  // namespace usbota
