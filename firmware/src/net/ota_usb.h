// Firmware update over the USB console: "ota begin|data|end|abort|status" lines, "#ota ..." replies.
// Line protocol and rules: lib/core/usb_ota.h (tested on the PC: test_host/usb_ota.cpp); description for tools
// and the tablet app: docs/en/reference/console.md, section "Firmware update over USB".
//
// Why: the remote panel reaches the device only through the USB cable of the tablet (the app forwards console
// lines), and the "api" line cannot carry a firmware file. The flash side (src/net/ota_usb.cpp) uses the same
// functions as the upload over Wi-Fi (src/net/ota.h): the same claim, so the two never run together, the same
// busy flag (CAN transmit gate blocked, lost 0F6 tolerated, no sleep), esp_ota_begin / write / end, the same
// boot switch with the CAN transmit arming cleared, the same restart (waits for ACC off) and the same
// confirmation / rollback of the new program after the start.
//
// Main loop task only. In the build without networking there is no update at all: every "ota" line is answered
// "#ota err unsupported".
#pragma once
#include <stdint.h>

#include "config.h"
#include "console.h"

#if NET_ENABLED
// One "ota ..." line from the USB console (cmdHandleLine, fromUsb only). Prints the "#ota" reply (USB only).
// carHold: restartrules::uploadHold() (reverse, sensors, moving) or nullptr; savesPending: cmdSavesPending(). At most one flash block
// (4096 bytes) is written per call.
void otaUsbLine(const char* line, uint32_t now, const char* carHold, bool savesPending);
// An "ota ..." line longer than the USB line buffer (dropped whole by the line assembler).
void otaUsbTooLong();
// Every loop pass, outside the CAN transmitter window: ends the session after usbota::IDLE_TIMEOUT_MS without
// a line, or at once when the car needs the device ("#ota err timeout" / "#ota err car_busy" / "not_parked").
void otaUsbPoll(uint32_t now, const char* carHold);
#else
static inline void otaUsbLine(const char*, uint32_t, const char*, bool) { conUsbPrintln("#ota err unsupported"); }
static inline void otaUsbTooLong() { conUsbPrintln("#ota err unsupported"); }
static inline void otaUsbPoll(uint32_t, const char*) {}
#endif
