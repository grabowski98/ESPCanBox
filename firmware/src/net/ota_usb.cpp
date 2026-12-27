// Firmware update over the USB console: flash side of lib/core/usb_ota.h (description: ota_usb.h).
//
// Flash memory and CAN: a flash erase / write disables the processor cache and CAN frames may be lost in the
// controller (rx_overrun), as during the upload over Wi-Fi. Therefore:
//  - nothing starts while the car needs the device, and a session ends at once when that state appears;
//  - the session holds otaBusy() from "ota begin": main.cpp blocks the CAN transmit gate from the next pass and
//    runs the 0F6 freshness in loss-tolerant mode (netFlashBusy); cmdPollUsb and otaUsbPoll are called only
//    outside the transmitter window, so no flash write happens while the window is open;
//  - one 4096-byte block (one erase sector) is written per console line at most, from the main loop, without
//    waiting; the loop runs on between the lines.
// esp_ota_end and esp_ota_set_boot_partition read the whole image to check it (once, at "ota end", in the main
// loop; duration not measured, estimate a few hundred ms): the car does not need the device at that moment.
#include "config.h"

#if NET_ENABLED

#include <esp_err.h>
#include <esp_ota_ops.h>

#include "console.h"
#include "net.h"
#include "ota.h"
#include "ota_usb.h"
#include "usb_ota.h"
#include "version.h"

namespace {

class FlashPort : public usbota::Port {
public:
    uint32_t slotSize() override {
        const esp_partition_t* p = esp_ota_get_next_update_partition(nullptr);
        return p != nullptr ? p->size : 0;
    }

    const char* claim(uint32_t size) override {
        // Without the network module the restart and the confirmation of the new program would not run.
        if (!netStarted()) return "not_ready";
        // The running program awaits confirmation: a new image would overwrite the only verified one.
        if (otaRunningState() == OtaImgState::PENDING) return "ota_pending";
        if (otaRestartPending()) return "restart_pending";
        if (otaBusy() || !otaTryClaim()) return "busy";        // upload over Wi-Fi, rollback or restart
        part_ = esp_ota_get_next_update_partition(nullptr);
        if (part_ == nullptr) {
            otaRelease();
            return "flash";
        }
        open_ = false;
        otaUsbSetBusy(true);
        conLogf("[ota] USB upload: start, %lu bytes", (unsigned long)size);
        return nullptr;
    }

    const char* write(const uint8_t* data, size_t n) override {
        if (!open_) {
            // Opened at the first full block, a few loop passes after "ota begin": the CAN transmit gate is
            // already blocked by then (main.cpp, setTxBlock(netOtaBusy())).
            esp_err_t e = esp_ota_begin(part_, OTA_WITH_SEQUENTIAL_WRITES, &h_);
            if (e != ESP_OK) {
                conLogf("[ota] USB upload: esp_ota_begin %s", esp_err_to_name(e));
                return "flash";
            }
            open_ = true;
            otaUsbStarted();                      // the previous program in the other slot is being overwritten
        }
        esp_err_t e = esp_ota_write(h_, data, n);
        if (e != ESP_OK) {
            conLogf("[ota] USB upload: esp_ota_write %s", esp_err_to_name(e));
            return "flash";
        }
        return nullptr;
    }

    const char* finish(uint32_t size, const char* version) override {
        esp_err_t e = esp_ota_end(h_);           // checksum and SHA-256 of the image; releases the handle
        open_ = false;
        if (e != ESP_OK) {
            release("bad_image", size);
            return "bad_image";
        }
        e = otaUsbSwitch(part_);                  // CAN transmit arming cleared, boot slot, restart scheduled
        if (e != ESP_OK) {
            conLogf("[ota] USB upload: boot switch %s", esp_err_to_name(e));
            release("flash", size);
            return "flash";
        }
        otaUsbSetBusy(false);                     // the claim stays until the restart
        otaUsbResult(true, "", size);
        conLogf("[ota] USB upload accepted: %lu bytes, version %s; restart when the ignition is off",
                (unsigned long)size, version);
        return nullptr;
    }

    void abort(const char* reason, uint32_t bytes) override {
        if (open_) esp_ota_abort(h_);
        open_ = false;
        release(reason, bytes);
    }

private:
    void release(const char* reason, uint32_t bytes) {
        otaUsbSetBusy(false);
        otaRelease();
        otaUsbResult(false, reason, bytes);
        conLogf("[ota] USB upload ended: %s after %lu bytes", reason, (unsigned long)bytes);
    }

    const esp_partition_t* part_ = nullptr;
    esp_ota_handle_t h_ = 0;
    bool open_ = false;
};

FlashPort s_port;
uint8_t s_block[usbota::BLOCK];          // one flash sector, static (not on the loop stack)

usbota::Session& session() {
    static usbota::Session s(s_port, s_block, fwIdent(), FW_PRODUCT);   // built on first use, after fwIdent()
    return s;
}

void reply(const char* text) {
    if (text[0] != 0) conUsbPrintf("%s\n", text);   // USB only: thousands of lines must not flood the panel log
    const usbota::Session& s = session();
    otaUsbProgress((uint8_t)s.state(), s.next(), s.size());   // for GET /api/ota/status "usb"
}

}  // namespace

void otaUsbLine(const char* line, uint32_t now, const char* carHold, bool savesPending) {
    usbota::Inputs in;
    in.now = now;
    in.carHold = carHold;
    in.savesPending = savesPending;
    char out[usbota::REPLY_MAX];
    if (session().handle(line, in, out, sizeof(out))) reply(out);
}

void otaUsbTooLong() {
    char out[usbota::REPLY_MAX];
    session().lineTooLong(out, sizeof(out));
    reply(out);
}

void otaUsbPoll(uint32_t now, const char* carHold) {
    usbota::Session& s = session();
    if (s.state() != usbota::State::RECEIVING) return;
    usbota::Inputs in;
    in.now = now;
    in.carHold = carHold;
    char out[usbota::REPLY_MAX];
    s.poll(in, out, sizeof(out));
    reply(out);
}

#endif  // NET_ENABLED
