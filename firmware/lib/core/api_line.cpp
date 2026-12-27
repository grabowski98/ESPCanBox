#include "api_line.h"

#include <stdio.h>
#include <string.h>

namespace apiline {

static bool fail(Request& r, uint16_t code, const char* err) {
    r.errCode = code;
    r.err = err;
    return false;
}

Route route(const char* path, size_t routeLen, bool post) {
    auto is = [&](const char* r) { return strlen(r) == routeLen && strncmp(path, r, routeLen) == 0; };
    if (!post) {
        if (is("/api/hello")) return Route::HELLO;
        if (is("/api/status")) return Route::STATUS;
        if (is("/api/log")) return Route::LOG;
        if (is("/api/frames")) return Route::FRAMES;
        if (is("/api/table")) return Route::TABLE;
        if (is("/api/keymap")) return Route::KEYMAP;
        if (is("/api/trace.log")) return Route::TRACE;
        if (is("/api/settings")) return Route::SETTINGS;
        if (is("/api/ota/status")) return Route::OTA_STATUS;
        if (is("/api/profile")) return Route::PROFILE;
    } else {
        if (is("/api/cmd")) return Route::CMD;
        if (is("/api/keymap")) return Route::KEYMAP_SET;
        if (is("/api/lang")) return Route::LANG;
        if (is("/api/settings")) return Route::SETTINGS_SET;
        if (is("/api/ota/rollback")) return Route::OTA_ROLLBACK;
        if (is("/api/profile")) return Route::PROFILE_SET;
        if (is("/api/restart")) return Route::RESTART;
    }
    return Route::NONE;
}

bool parse(const char* line, bool tooLong, bool busy, Request& r) {
    r = Request();
    // Request number: 1..65535, digits only.
    const char* p = line + 4;
    uint32_t id = 0;
    size_t digits = 0;
    while (*p >= '0' && *p <= '9' && digits < 6) { id = id * 10 + (uint32_t)(*p - '0'); p++; digits++; }
    if (digits == 0 || digits > 5 || *p != ' ' || id == 0 || id > 65535) return fail(r, 400, "bad_id");
    r.id = (uint16_t)id;
    p++;
    if (tooLong) return fail(r, 413, "too_large");
    if (busy) return fail(r, 503, "busy");

    if (strncmp(p, "GET ", 4) == 0) { r.post = false; p += 4; }
    else if (strncmp(p, "POST ", 5) == 0) { r.post = true; p += 5; }
    else return fail(r, 400, "bad_method");

    // Path: up to a space or the end of the line, printable characters, starts with "/".
    const char* path = p;
    while (*p && *p != ' ') {
        if ((unsigned char)*p < 33 || (unsigned char)*p > 126) return fail(r, 400, "bad_path");
        p++;
    }
    size_t pathLen = (size_t)(p - path);
    if (pathLen == 0 || path[0] != '/') return fail(r, 400, "bad_path");
    const char* body = (*p == ' ') ? p + 1 : p;
    if (!r.post && *body) return fail(r, 400, "bad_request");

    const char* q = (const char*)memchr(path, '?', pathLen);
    r.path = path;
    r.pathLen = pathLen;
    r.routeLen = q ? (size_t)(q - path) : pathLen;
    r.query = q ? q + 1 : "";
    r.queryLen = q ? pathLen - r.routeLen - 1 : 0;
    r.body = body;
    r.bodyLen = strlen(body);
    r.route = route(path, r.routeLen, r.post);
    if (r.route == Route::RESTART && strcmp(body, RESTART_BODY) != 0) r.route = Route::NONE;
    // Every allowed POST takes a form body (as over HTTP: an empty body is 411), except the rollback: it takes its
    // consents from the query (force=1, mode=1) and over HTTP skips any body.
    if (r.route != Route::NONE && r.route != Route::OTA_ROLLBACK && r.post && r.bodyLen == 0)
        return fail(r, 411, "length_required");
    if (r.route == Route::NONE) return fail(r, 403, "usb_forbidden");
    return true;
}

size_t base64Encode(const uint8_t* in, size_t n, char* out) {
    static const char t[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t o = 0;
    for (size_t i = 0; i < n; i += 3) {
        uint32_t v = (uint32_t)in[i] << 16;
        if (i + 1 < n) v |= (uint32_t)in[i + 1] << 8;
        if (i + 2 < n) v |= in[i + 2];
        out[o++] = t[(v >> 18) & 63];
        out[o++] = t[(v >> 12) & 63];
        out[o++] = (i + 1 < n) ? t[(v >> 6) & 63] : '=';
        out[o++] = (i + 2 < n) ? t[v & 63] : '=';
    }
    out[o] = 0;
    return o;
}

uint16_t partCount(size_t len) {
    return len == 0 ? 1 : (uint16_t)((len + LINE_RAW - 1) / LINE_RAW);
}

size_t formatPart(uint16_t id, uint16_t code, uint16_t part, uint16_t parts, const uint8_t* data, size_t len,
                  char* out, size_t cap) {
    int h = snprintf(out, cap, "#api %u %u %u/%u ", (unsigned)id, (unsigned)code, (unsigned)(part + 1),
                     (unsigned)parts);
    if (h <= 0 || (size_t)h >= cap) return 0;
    if (len == 0) {
        if ((size_t)h + 2 > cap) return 0;
        out[h] = '-';
        out[h + 1] = 0;
        return (size_t)h + 1;
    }
    size_t pos = (size_t)part * LINE_RAW;
    if (pos >= len) return 0;
    size_t n = len - pos;
    if (n > LINE_RAW) n = LINE_RAW;
    if ((size_t)h + (n + 2) / 3 * 4 + 1 > cap) return 0;
    return (size_t)h + base64Encode(data + pos, n, out + h);
}

size_t formatError(uint16_t id, uint16_t code, const char* err, char* out, size_t cap) {
    char raw[64];
    int n = snprintf(raw, sizeof(raw), "{\"error\":\"%s\"}", err);
    if (n <= 0 || (size_t)n >= sizeof(raw)) return 0;
    return formatPart(id, code, 0, 1, (const uint8_t*)raw, (size_t)n, out, cap);
}

}  // namespace apiline
