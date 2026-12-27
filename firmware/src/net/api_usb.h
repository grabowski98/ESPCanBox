// The panel over the USB cable: console command "api" (tablet app; ported from version 1.0.0).
//   request:   api <id> <GET|POST> <path> [body]       id 1..65535, body only with POST (form-urlencoded)
//   response:  #api <id> <HTTP code> <n>/<total> <base64 of the content chunk>   (up to 160 base64 characters per line)
//              empty content: "#api <id> <code> 1/1 -"; bad request number: id 0.
// Allowed paths (lib/core/api_line.h): GET hello, status, log, frames, table, keymap, settings, trace.log;
// ota/status (read only; the upload itself: console lines "ota", net/ota_usb.h); POST cmd, keymap, lang, settings,
// ota/rollback (the same checks as over Wi-Fi). POST restart with the body
// "from=app": the app's own request, only while the car stands (lib/core/restart_rules.h). Not over USB: POST ota,
// password, wifi, page files.
// The response is built by the same functions as the panel over Wi-Fi (api_handlers.cpp). USB counts as a
// client on the device's own network: /api/cmd goes through the same checks as from the panel on that network
// (cantx::Source::PANEL_AP), not the USB console permissions. Sent a few lines per loop pass (apiUsbPoll).
// Main loop task only.
#pragma once
#include <stdint.h>
#include "config.h"

#if NET_ENABLED
// Once in setup(), before netBegin(): creates the lock shared with the web server task.
void apiUsbBegin();
// 'line' = the whole line from USB starting with "api "; tooLong = the line was longer than CON_LINE_MAX - 1.
void apiUsbRequest(const char* line, bool tooLong);
void apiUsbPoll(uint32_t now);
#else
static inline void apiUsbBegin() {}
static inline void apiUsbRequest(const char*, bool) {}
static inline void apiUsbPoll(uint32_t) {}
#endif
