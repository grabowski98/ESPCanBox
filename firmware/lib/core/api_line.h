// The panel over the USB cable, console command "api" (tablet app): logic only, no hardware.
// Ported from version 1.0.0 (lib/core/api_line); line format unchanged, the tablet app parses it.
//   request:   api <id> <GET|POST> <path> [body]          id 1..65535, body only with POST
//   response:  #api <id> <code> <n>/<total> <base64|->    chunks of 120 B of content = 160 base64 characters
// Order of the checks (it decides the error code): number -> line too long -> previous response still
// being sent -> method -> path -> body -> empty body of a POST -> list of allowed paths.
// A bad request number: response with id 0. Test: test_host/api_line.cpp.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace apiline {

const size_t LINE_B64 = 160;                     // base64 characters per line
const size_t LINE_RAW = LINE_B64 / 4 * 3;        // 120 bytes of content per line

// Paths allowed over USB: the same panel functions as over Wi-Fi. The rest: NONE (403). GET /api/ota/status is
// read only (the upload itself goes through the "ota" console lines). POST /api/ota/rollback with the same checks
// as over Wi-Fi, body may be empty (the panel sends none). POST /api/restart only with the body RESTART_BODY (the tablet
// app itself, since 2.10.0). Not over USB: POST ota, password and wifi (USB console commands "wifi ..."), "/" (page files).
enum class Route : uint8_t { NONE, HELLO, STATUS, LOG, FRAMES, TABLE, KEYMAP, TRACE, CMD,
                             KEYMAP_SET, LANG, SETTINGS, SETTINGS_SET, OTA_STATUS, OTA_ROLLBACK,
                             PROFILE, PROFILE_SET,      // GET / POST /api/profile (car and radio choice, since 2.4.0)
                             RESTART };                 // POST /api/restart (since 2.10.0)

// The body by which the tablet app says that the restart is its own request. Any other or no body: 403 usb_forbidden,
// the answer of the versions before 2.10.0, so a web panel forwarded through the app (it sends no body) and older tools
// see no change. Not a login: whoever holds the cable has the console command "restart" anyway.
const char RESTART_BODY[] = "from=app";

struct Request {
    uint16_t id = 0;            // 0 = bad number (response with id 0)
    uint16_t errCode = 0;       // 0 = valid; otherwise the HTTP code of the error response
    const char* err = nullptr;  // error name for {"error":"..."}
    bool post = false;
    const char* path = nullptr; // path including the part after '?', points into the line
    size_t pathLen = 0;
    size_t routeLen = 0;        // length of the path without '?...'
    const char* query = "";     // part after '?' (without '?')
    size_t queryLen = 0;
    const char* body = "";      // rest of the line after the space following the path
    size_t bodyLen = 0;
    Route route = Route::NONE;
};

// 'line' = the whole line starting with "api "; tooLong = the line was longer than the console buffer;
// busy = the previous response is still being sent. Returns true when the request is valid (errCode 0).
bool parse(const char* line, bool tooLong, bool busy, Request& out);

// Path (without '?') and method -> item of the allowed list or NONE.
Route route(const char* path, size_t routeLen, bool post);

// Base64 (RFC 4648, with '='); out must have room for 4*ceil(n/3)+1 characters. Returns the number of characters.
size_t base64Encode(const uint8_t* in, size_t n, char* out);

// Number of response lines for content of length len (empty content: 1 line with "-").
uint16_t partCount(size_t len);

// One line "#api <id> <code> <n>/<total> <base64|->" without the line end, chunk number part (from 0).
// data/len = the whole content. Returns the line length, or 0 when it does not fit in cap.
size_t formatPart(uint16_t id, uint16_t code, uint16_t part, uint16_t parts, const uint8_t* data, size_t len,
                  char* out, size_t cap);

// Short error response: "#api <id> <code> 1/1 <base64 {"error":"<err>"}>" without the line end.
size_t formatError(uint16_t id, uint16_t code, const char* err, char* out, size_t cap);

}  // namespace apiline
