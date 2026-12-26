// Console commands (USB and web panel): stat, radio, ver, vset, vol, test, key, map, doorswap, dump, rxlog,
// keys, help, car, car watch (lines for the tablet app), cantx (CAN transmit state; in the program with
// transmission also cantx on|off|reset, vset on|off NN, set NN VV) and a CAN frame pasted by hand. Old (Polish) names kept as aliases:
// ust = vset, wifi haslo = wifi showpass, wifi nowehaslo = wifi newpass.
// Cut out of main.cpp without changing the line contents.
// All functions are called only by the main loop.
#pragma once
#include <stdint.h>

#include "can_tx_arm.h"   // cantx::Source
#include "config.h"       // NET_ENABLED

// USB receive buffer (HWCDC, set in setup() before Serial.begin). The USB Serial/JTAG peripheral has no flow
// control towards the host: its interrupt moves each 64-byte packet into this buffer and drops what does not fit
// (core 3.3.12, HWCDC.cpp, the RX interrupt). The default of 256 bytes lost the middle of 705-byte "ota data"
// lines (desk test 05.12.2026). 4096 holds a few whole lines of any allowed length, so a host that waits for the
// answer before sending the next line (wgraj_ota_usb.py, the tablet app) loses nothing.
const size_t USB_RX_BUFFER = 4096;

// Reads characters from the USB port and executes complete lines. Does not wait.
// Lines "api <id> <METHOD> <path> [body]" go to the panel over USB (net/api_usb.h), not to the commands.
void cmdPollUsb(uint32_t now);

// Lines for the tablet app sent by themselves after the command "car watch" (lib/core/tablet_lines.h):
// "#car" after a change and every 2 s, "#car2" every 1 s, "#steer" in reverse, "#key" per key event. The same lines
// go to the Wi-Fi stream GET /api/watch while a client is connected (net/http_watch.h); each consumer works without
// the other.
// Does not wait.
void cmdPollCarWatch(uint32_t now);

// Settings saves (volume, button table) deferred because the car needed the device (reverse,
// sensors): executes at most one per loop pass, once that state ends. Does not wait.
void cmdPollDeferredSaves(uint32_t now);

// When the last complete line came from USB (any line: the app sends "car watch" every 2 s). false = none since
// start. For the status LED (app link). Main loop only.
bool cmdUsbLastLine(uint32_t& lastMs);

// The tablet app works over USB: a "car watch" line in the last APP_LINK_MS and somebody reads the port. Unlike
// cmdUsbLastLine, a terminal or a cable alone does not count. For "wifi auto" (lib/core/wifi_auto.h). Main loop only.
bool cmdAppOnUsb(uint32_t now);

// Supply voltage sample for the lowest value shown by "stat" (every 50 ms, one ADC reading). Does not wait.
void cmdPollSupply(uint32_t now);

// Shown supply voltage at the measuring point (uncalibrated): the mean of the last 16 samples of cmdPollSupply
// (800 ms), the same value for "#car", "stat" and the panel. Falls back to one ADC reading while the mean is not
// full (12 V just appeared) or the samples are older than 500 ms (paused during a radio transmit window), so a
// supply change is never reported later than before. 0 when the board has no divider. Main loop only.
float cmdSupplyVolts(uint32_t now);
// The mean of the last 800 ms only; false = not enough valid samples yet, no 12 V or no divider.
bool cmdSupplyMean(float& volts);

// Whether a settings save to flash memory is pending (deferred while reversing / sensors active). The CAN
// transmit gate refuses during that time (TxConditions::nvsPending).
bool cmdSavesPending();

// One command. 'src' = where the line came from: USB console, web panel from a client on the device's own
// network, or the panel via the home network (lib/core/can_tx_arm.h). Transmit arming and the item
// mask: only USB and the panel on the own network. 'line' zero terminated; the function may modify it.
void cmdHandleLine(char* line, uint32_t now, cantx::Source src);

// Requests from the web panel (console lines, button remap table). Does not wait.
// In the program without network an empty inline function: the request queue does not exist anyway.
#if NET_ENABLED
void cmdPollNetRequests(uint32_t now);
#else
inline void cmdPollNetRequests(uint32_t) {}
#endif
