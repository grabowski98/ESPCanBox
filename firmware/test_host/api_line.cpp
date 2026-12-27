// Host test: USB command "api" (lib/core/api_line.h): parsing of the request line, the list of
// allowed paths, base64 and splitting the response into "#api" lines (chunks of 120 B = 160 characters).
//
// Run: bash tools/run_host_tests.sh (README.md, section on tests on recordings).
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "api_line.h"

using apiline::Request;
using apiline::Route;

static int failures = 0;

static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "OK  " : "FAIL", what);
    if (!ok) failures++;
}

static const char* routeName(Route r) {
    switch (r) {
        case Route::HELLO: return "HELLO";
        case Route::STATUS: return "STATUS";
        case Route::LOG: return "LOG";
        case Route::FRAMES: return "FRAMES";
        case Route::TABLE: return "TABLE";
        case Route::KEYMAP: return "KEYMAP";
        case Route::TRACE: return "TRACE";
        case Route::CMD: return "CMD";
        case Route::KEYMAP_SET: return "KEYMAP_SET";
        case Route::LANG: return "LANG";
        case Route::SETTINGS: return "SETTINGS";
        case Route::OTA_STATUS: return "OTA_STATUS";
        case Route::OTA_ROLLBACK: return "OTA_ROLLBACK";
        case Route::SETTINGS_SET: return "SETTINGS_SET";
        default: return "NONE";
    }
}

// One line: prints the parse result (reference in test_host/expected/api_line.txt).
static Request show(const char* line, bool tooLong = false, bool busy = false) {
    Request r;
    bool ok = apiline::parse(line, tooLong, busy, r);
    std::printf("[%s]%s%s -> ", line, tooLong ? " tooLong" : "", busy ? " busy" : "");
    if (!ok) {
        std::printf("id=%u error %u %s\n", (unsigned)r.id, (unsigned)r.errCode, r.err);
    } else {
        std::printf("id=%u %s route=%s path=[%.*s] query=[%.*s] body=[%.*s]\n", (unsigned)r.id,
                    r.post ? "POST" : "GET", routeName(r.route), (int)r.routeLen, r.path, (int)r.queryLen, r.query,
                    (int)r.bodyLen, r.body);
    }
    return r;
}

static int b64val(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

// Independent base64 decoder (to check the encoder). Returns false on a bad character or length.
static bool b64decode(const std::string& s, std::vector<uint8_t>& out) {
    if (s.size() % 4 != 0) return false;
    for (size_t i = 0; i < s.size(); i += 4) {
        int v[4];
        for (int k = 0; k < 4; k++) {
            char c = s[i + k];
            v[k] = c == '=' ? 0 : b64val(c);
            if (v[k] < 0) return false;
            if (c == '=' && (i + 4 != s.size() || k < 2)) return false;
        }
        uint32_t w = (uint32_t)v[0] << 18 | (uint32_t)v[1] << 12 | (uint32_t)v[2] << 6 | (uint32_t)v[3];
        out.push_back((uint8_t)(w >> 16));
        if (s[i + 2] != '=') out.push_back((uint8_t)(w >> 8));
        if (s[i + 3] != '=') out.push_back((uint8_t)w);
    }
    return true;
}

// Response of length n: all "#api" lines, joining, decoding and comparing with the content.
static void response(size_t n) {
    std::vector<uint8_t> data(n);
    for (size_t i = 0; i < n; i++) data[i] = (uint8_t)((i * 37 + 11) & 0xFF);   // all byte values
    uint16_t parts = apiline::partCount(n);
    std::string joined;
    std::string firstLine, lastLine;
    bool linesOk = true;
    for (uint16_t p = 0; p < parts; p++) {
        char line[apiline::LINE_B64 + 40];
        size_t len = apiline::formatPart(7, 200, p, parts, data.data(), n, line, sizeof(line));
        if (len == 0 || len != strlen(line)) { linesOk = false; break; }
        char head[40];
        int h = std::snprintf(head, sizeof(head), "#api 7 200 %u/%u ", (unsigned)(p + 1), (unsigned)parts);
        if (strncmp(line, head, (size_t)h) != 0) { linesOk = false; break; }
        std::string b64 = line + h;
        if (b64.size() > apiline::LINE_B64) linesOk = false;
        if (n > 0 && p + 1 < parts && b64.size() != apiline::LINE_B64) linesOk = false;   // full chunks = 160
        if (p == 0) firstLine = line;
        lastLine = line;
        if (n == 0) { if (b64 != "-") linesOk = false; }
        else joined += b64;
    }
    // Past the last chunk number there is nothing (formatPart returns 0).
    char extra[apiline::LINE_B64 + 40];
    bool beyond = n == 0 || apiline::formatPart(7, 200, parts, parts, data.data(), n, extra, sizeof(extra)) == 0;
    std::vector<uint8_t> dec;
    bool decOk = n == 0 ? joined.empty() : b64decode(joined, dec) && dec == data;
    // Joined chunks = base64 of the whole content at once.
    std::string whole(4 * ((n + 2) / 3) + 1, '\0');
    whole.resize(apiline::base64Encode(data.data(), n, &whole[0]));
    std::printf("content %zu B: lines %u, base64 total %zu characters\n", n, (unsigned)parts, joined.size());
    std::printf("  first: %.60s%s\n", firstLine.c_str(), firstLine.size() > 60 ? "..." : "");
    if (parts > 1) std::printf("  last: %.60s%s\n", lastLine.c_str(), lastLine.size() > 60 ? "..." : "");
    char what[96];
    std::snprintf(what, sizeof(what), "%zu B: headers and line lengths", n);
    check(linesOk, what);
    std::snprintf(what, sizeof(what), "%zu B: no chunk past the last one", n);
    check(beyond, what);
    std::snprintf(what, sizeof(what), "%zu B: joined = base64 of the whole", n);
    check(joined == whole, what);
    std::snprintf(what, sizeof(what), "%zu B: decoded = content", n);
    check(decOk, what);
}

int main() {
    std::printf("== valid requests ==\n");
    check(show("api 1 GET /api/status").route == Route::STATUS, "GET /api/status");
    check(show("api 12 GET /api/hello").route == Route::HELLO, "GET /api/hello");
    show("api 3 GET /api/log");
    show("api 4 GET /api/frames?since=10&max=50");
    show("api 5 GET /api/table");
    show("api 6 GET /api/keymap");
    show("api 7 GET /api/trace.log?mask=0");
    Request c = show("api 8 POST /api/cmd cmd=stat");
    check(c.route == Route::CMD && c.bodyLen == 8, "POST /api/cmd with a body");
    // The same panel functions as over Wi-Fi (rule: the panel over USB = the web panel).
    check(show("api 9 GET /api/settings").route == Route::SETTINGS, "GET /api/settings (backup export)");
    check(show("api 9 GET /api/ota/status").route == Route::OTA_STATUS, "GET /api/ota/status (read only)");
    check(show("api 9 POST /api/ota/rollback").route == Route::OTA_ROLLBACK, "POST /api/ota/rollback without a body: allowed");
    Request rb = show("api 9 POST /api/ota/rollback?force=1&mode=1");
    check(rb.route == Route::OTA_ROLLBACK && std::strcmp(rb.query, "force=1&mode=1") == 0, "rollback consents in the query");
    check(show("api 9 GET /api/ota/rollback").errCode == 403, "GET /api/ota/rollback: 403");
    check(show("api 9 POST /api/settings json={\"v\":1}").route == Route::SETTINGS_SET, "POST /api/settings (import)");
    check(show("api 9 POST /api/lang lang=pl").route == Route::LANG, "POST /api/lang");
    check(show("api 9 POST /api/lang lang=").route == Route::LANG, "POST /api/lang, empty value (forget)");
    check(show("api 9 POST /api/keymap map=").route == Route::KEYMAP_SET, "POST /api/keymap");

    std::printf("== request number ==\n");
    check(show("api 0 GET /api/status").errCode == 400, "id 0 -> 400 bad_id");
    Request r = show("api 65535 GET /api/status");
    check(r.errCode == 0 && r.id == 65535, "id 65535 valid");
    r = show("api 65536 GET /api/status");
    check(r.errCode == 400 && r.id == 0, "id 65536 -> 400, id 0");
    check(show("api 123456 GET /api/status").id == 0, "6 digits -> id 0");
    check(show("api 00001 GET /api/status").id == 1, "leading zeros, 5 digits -> id 1");
    check(show("api x GET /api/status").errCode == 400, "no digits");
    check(show("api 5").errCode == 400, "no space after the number");
    check(show("api 5GET /api/status").id == 0, "letter after the number");

    std::printf("== order of the checks ==\n");
    r = show("api 9 GET /api/status/very/long/path", true);
    check(r.errCode == 413 && r.id == 9, "line too long (path too long) -> 413 with id");
    check(show("api 0 GET /x", true).errCode == 400, "a bad number comes before 413");
    check(show("api 10 GET /api/status", false, true).errCode == 503, "previous response in progress -> 503");
    check(show("api 10 XYZ /api/status", false, true).errCode == 503, "503 before bad_method");
    check(show("api 11 PUT /api/status").errCode == 400, "bad method");
    check(show("api 11 get /api/status").errCode == 400, "method in lower case");

    std::printf("== path and body ==\n");
    check(std::strcmp(show("api 13 GET ").err, "bad_path") == 0, "no path");
    check(std::strcmp(show("api 13 GET").err, "bad_method") == 0, "GET without a space");
    check(std::strcmp(show("api 14 GET api/status").err, "bad_path") == 0, "path without /");
    check(std::strcmp(show("api 15 GET /api/st\tatus").err, "bad_path") == 0, "control character in the path");
    check(std::strcmp(show("api 16 GET /api/status x=1").err, "bad_request") == 0, "GET with a body");
    r = show("api 17 POST /api/cmd cmd=vset on 05");
    check(r.errCode == 0 && std::strcmp(r.body, "cmd=vset on 05") == 0, "body with a space, whole");
    check(show("api 18 POST /api/cmd").errCode == 411, "POST /api/cmd without a body -> 411");
    check(show("api 18 POST /api/cmd ").errCode == 411, "POST /api/cmd, empty rest -> 411");
    check(show("api 18 POST /api/lang").errCode == 411, "POST /api/lang without a body -> 411");
    check(show("api 18 POST /api/settings").errCode == 411, "POST /api/settings without a body -> 411");
    check(show("api 18 POST /api/ota").errCode == 403, "POST /api/ota without a body -> 403, not 411");

    std::printf("== forbidden over USB ==\n");
    const char* forb[] = {"api 20 POST /api/ota x=1", "api 21 POST /api/password p=1", "api 22 POST /api/wifi a=1",
                          "api 23 POST /api/restart x=1", "api 23 POST /api/restart", "api 23 POST /api/restart ",
                          "api 23 POST /api/restart from=app2", "api 23 POST /api/restart from=app&x=1",
                          "api 23 POST /api/restart?from=app", "api 23 GET /api/restart", "api 24 POST /api/ota/rollbackx x=1", "api 25 GET /",
                          "api 26 GET /api/cmd", "api 27 POST /api/status x=1", "api 28 GET /api/statusx",
                          "api 29 GET /api/stat", "api 30 GET /API/STATUS", "api 31 GET /api/lang",
                          "api 32 POST /api/ota/status x=1", "api 33 GET /index.html", "api 34 GET /api/ota/statusx",
                          "api 35 GET /api/ota/stat"};
    for (const char* f : forb) {
        r = show(f);
        check(r.errCode == 403 && std::strcmp(r.err, "usb_forbidden") == 0, "403 usb_forbidden");
    }

    std::printf("== restart asked by the tablet app itself ==\n");
    r = show("api 40 POST /api/restart from=app");
    check(r.errCode == 0 && r.route == apiline::Route::RESTART, "body from=app: accepted by the parser");

    std::printf("== error response ==\n");
    char line[128];
    apiline::formatError(0, 400, "bad_id", line, sizeof(line));
    std::printf("%s\n", line);
    check(std::strcmp(line, "#api 0 400 1/1 eyJlcnJvciI6ImJhZF9pZCJ9") == 0, "bad_id, id 0");
    apiline::formatError(65535, 503, "busy", line, sizeof(line));
    std::printf("%s\n", line);

    std::printf("== base64 and chunks ==\n");
    char b[16];
    apiline::base64Encode((const uint8_t*)"Man", 3, b);
    check(std::strcmp(b, "TWFu") == 0, "Man -> TWFu");
    apiline::base64Encode((const uint8_t*)"Ma", 2, b);
    check(std::strcmp(b, "TWE=") == 0, "Ma -> TWE=");
    apiline::base64Encode((const uint8_t*)"M", 1, b);
    check(std::strcmp(b, "TQ==") == 0, "M -> TQ==");
    check(apiline::base64Encode((const uint8_t*)"", 0, b) == 0 && b[0] == 0, "empty -> empty string");
    const size_t sizes[] = {0, 1, 119, 120, 121, 240, 1995};
    for (size_t n : sizes) response(n);
    char small[19];       // "#api 1 200 1/1 " (15) + "YWJj" (4) + end = 20
    check(apiline::formatPart(1, 200, 0, 1, (const uint8_t*)"abc", 3, small, sizeof(small)) == 0,
          "line buffer too small -> 0");

    std::printf("failures: %d\n", failures);
    return failures == 0 ? 0 : 1;
}
