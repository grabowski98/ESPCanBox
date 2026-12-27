// Host test: firmware update over the USB console (lib/core/usb_ota.h) and SHA-256 (lib/core/fw_sha256.h).
// A synthetic image (ESP header bytes, FwIdent marker, pseudo-random rest) is sent in "ota data" lines to a
// fake flash Port: full upload, repeated line, wrong offset, bad hash, too large, timeout, abort, overlong line,
// bad base64, second begin, car busy, header / product / mode / network checks, Port errors.
//
// Run: bash tools/run_host_tests.sh (README.md, section on tests on recordings).
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "api_line.h"      // apiline::base64Encode (test side only)
#include "fw_sha256.h"
#include "fw_variant.h"
#include "usb_ota.h"

using usbota::Inputs;
using usbota::Session;
using usbota::State;

static int failures = 0;
static int checks = 0;

static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "OK  " : "FAIL", what);
    checks++;
    if (!ok) failures++;
}

static std::string hex(const uint8_t* b, size_t n) {
    static const char d[] = "0123456789abcdef";
    std::string s;
    for (size_t i = 0; i < n; i++) {
        s += d[b[i] >> 4];
        s += d[b[i] & 15];
    }
    return s;
}

static std::string shaHex(const uint8_t* data, size_t n) {
    Sha256 h;
    h.update(data, n);
    uint8_t out[Sha256::DIGEST];
    h.finish(out);
    return hex(out, sizeof(out));
}

// ---------- fake flash ----------

struct FakePort : usbota::Port {
    uint32_t slot = 200000;
    const char* claimResult = nullptr;
    const char* finishResult = nullptr;
    int failWriteAt = -1;                  // index of the write call that fails ("flash")
    std::vector<uint8_t> flash;
    std::vector<size_t> writes;
    int claims = 0, aborts = 0, finishes = 0;
    bool open = false;                     // claim taken and not released
    std::string lastAbort;
    std::string finishVersion;

    uint32_t slotSize() override { return slot; }
    const char* claim(uint32_t) override {
        if (claimResult != nullptr) return claimResult;
        if (open) return "busy";
        claims++;
        open = true;
        return nullptr;
    }
    const char* write(const uint8_t* d, size_t n) override {
        if ((int)writes.size() == failWriteAt) return "flash";
        writes.push_back(n);
        flash.insert(flash.end(), d, d + n);
        return nullptr;
    }
    const char* finish(uint32_t, const char* version) override {
        finishes++;
        finishVersion = version;
        if (finishResult != nullptr) {
            open = false;
            return finishResult;
        }
        return nullptr;                    // claim stays until the restart, as on the device
    }
    void abort(const char* reason, uint32_t) override {
        aborts++;
        open = false;
        lastAbort = reason;
    }
};

// ---------- synthetic image ----------

static FwIdent makeIdent(const char* product, const char* version, uint8_t mode, uint8_t net, uint8_t canTx) {
    FwIdent id;
    std::memset(&id, 0, sizeof(id));
    std::memcpy(id.magic, FW_IDENT_MAGIC, sizeof(id.magic));
    std::strncpy(id.product, product, sizeof(id.product) - 1);
    std::strncpy(id.version, version, sizeof(id.version) - 1);
    std::strncpy(id.build, "test build", sizeof(id.build) - 1);
    id.mode = mode;
    id.net = net;
    id.canTx = canTx;
    return id;
}

static std::vector<uint8_t> makeImage(size_t size, const FwIdent& id, bool goodHeader = true) {
    std::vector<uint8_t> img(size);
    uint32_t x = 12345;
    for (size_t i = 0; i < size; i++) {
        x = x * 1103515245u + 12345u;
        img[i] = (uint8_t)(x >> 16);
    }
    // The generator must not produce the marker pattern by chance: overwrite every 0x7F.
    for (auto& b : img) {
        if (b == 0x7F) b = 0x7E;
    }
    if (goodHeader) {
        img[0] = 0xE9;
        img[12] = 0x09;
        img[13] = 0x00;
        img[0x20] = 0x32;
        img[0x21] = 0x54;
        img[0x22] = 0xCD;
        img[0x23] = 0xAB;
    } else {
        img[0] = 0x00;
    }
    std::memcpy(img.data() + 9000, &id, sizeof(id));    // marker inside the third 4 KB block
    return img;
}

// ---------- driver ----------

struct Rig {
    FakePort port;
    uint8_t block[usbota::BLOCK];
    FwIdent running;
    Session s;
    Inputs in;
    char out[usbota::REPLY_MAX];

    explicit Rig(const FwIdent& run) : running(run), s(port, block, running, PROJECT_FW_PRODUCT) {}

    std::string line(const std::string& l) {
        out[0] = 0;
        const bool mine = s.handle(l.c_str(), in, out, sizeof(out));
        return mine ? std::string(out) : std::string("(not ota)");
    }
    std::string begin(const std::vector<uint8_t>& img) {
        return line("ota begin " + std::to_string(img.size()) + " " + shaHex(img.data(), img.size()));
    }
    std::string data(const std::vector<uint8_t>& img, size_t off, size_t n) {
        std::vector<char> b(n * 2 + 8);
        apiline::base64Encode(img.data() + off, n, b.data());
        return line("ota data " + std::to_string(off) + " " + std::string(b.data()));
    }
    // Sends the whole image in 'chunk'-byte lines; returns the first reply that is not "#ota ok <next>".
    std::string sendAll(const std::vector<uint8_t>& img, size_t chunk, size_t from = 0) {
        for (size_t off = from; off < img.size(); off += chunk) {
            size_t n = img.size() - off < chunk ? img.size() - off : chunk;
            std::string r = data(img, off, n);
            if (r != "#ota ok " + std::to_string(off + n)) return r;
            in.now += 2;
        }
        return "all ok";
    }
};

static void show(const char* what, const std::string& reply) { std::printf("      %s -> %s\n", what, reply.c_str()); }

int main() {
    std::printf("--- SHA-256 test vectors (FIPS 180-4) ---\n");
    check(shaHex((const uint8_t*)"", 0) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "empty");
    check(shaHex((const uint8_t*)"abc", 3) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "abc");
    {
        const char* m = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
        check(shaHex((const uint8_t*)m, strlen(m)) == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1",
              "448-bit message (two blocks)");
        Sha256 h;                                   // the same fed one byte at a time
        for (size_t i = 0; i < strlen(m); i++) h.update((const uint8_t*)m + i, 1);
        uint8_t o[32];
        h.finish(o);
        check(hex(o, 32) == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1", "byte by byte");
        std::vector<uint8_t> a(1000000, 'a');
        check(shaHex(a.data(), a.size()) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0",
              "one million 'a'");
    }

    const FwIdent run = makeIdent(PROJECT_FW_PRODUCT, "2.0.0", 1, 1, 0);
    const size_t SIZE = 70001;                       // not a multiple of 512 or of 4096
    const std::vector<uint8_t> img = makeImage(SIZE, makeIdent(PROJECT_FW_PRODUCT, "2.0.1", 1, 1, 0));

    std::printf("--- line recognition ---\n");
    {
        Rig r(run);
        check(r.line("otax") == "(not ota)", "otax is not an ota line");
        check(r.line("stat") == "(not ota)", "stat is not an ota line");
        check(r.line("ota") == "#ota err usage", "bare ota: usage");
        check(r.line("ota foo") == "#ota err usage", "unknown subcommand: usage");
        check(r.line("ota status") == "#ota status idle 0 0 none", "status when idle");
        check(r.line("ota data 0 AAAA") == "#ota err idle", "data without begin: idle");
        check(r.line("ota end") == "#ota err idle", "end without begin: idle");
        check(r.line("ota abort") == "#ota ok abort", "abort when idle: ok");
        check(r.port.aborts == 0, "abort when idle does not touch the port");
    }

    std::printf("--- begin: arguments and refusals ---\n");
    {
        Rig r(run);
        const std::string sha = shaHex(img.data(), img.size());
        check(r.line("ota begin 70001") == "#ota err usage", "begin without hash");
        check(r.line("ota begin 70001 " + sha.substr(0, 63)) == "#ota err usage", "hash with 63 digits");
        check(r.line("ota begin 70001 " + sha + "0") == "#ota err usage", "hash with 65 digits");
        check(r.line("ota begin -5 " + sha) == "#ota err usage", "negative size");
        check(r.line("ota begin 99999999999 " + sha) == "#ota err usage", "size above 32 bits");
        check(r.line("ota begin 1000 " + sha) == "#ota err bad_image", "below 64 KB: bad_image");
        check(r.line("ota begin 200001 " + sha) == "#ota err too_large", "above the slot: too_large");
        r.in.carHold = "car_busy";
        check(r.begin(img) == "#ota err car_busy", "car busy: car_busy");
        r.in.carHold = nullptr;
        r.in.savesPending = true;
        check(r.begin(img) == "#ota err saves_pending", "settings write waiting: saves_pending");
        r.in.savesPending = false;
        r.port.claimResult = "busy";
        check(r.begin(img) == "#ota err busy", "claim taken (Wi-Fi upload): busy");
        r.port.claimResult = "ota_pending";
        check(r.begin(img) == "#ota err ota_pending", "running program awaits confirmation: ota_pending");
        check(r.line("ota status") == "#ota status idle 0 0 ota_pending", "status shows the last refusal");
        check(r.s.state() == State::IDLE && r.port.claims == 0, "no session after refusals");
    }

    std::printf("--- full upload, 512-byte lines ---\n");
    {
        Rig r(run);
        show("begin", r.begin(img));
        check(r.s.state() == State::RECEIVING, "receiving after begin");
        check(r.sendAll(img, 512) == "all ok", "all lines acknowledged with the next offset");
        bool aligned = true;
        for (size_t i = 0; i < r.port.writes.size(); i++) aligned = aligned && r.port.writes[i] == usbota::BLOCK;
        check(aligned && r.port.writes.size() == SIZE / usbota::BLOCK, "only full 4096-byte blocks written before end");
        check(r.line("ota status") == "#ota status receiving 70001 70001 none", "status before end");
        std::string e = r.line("ota end");
        show("end", e);
        check(e == "#ota ok end 70001 2.0.1", "end: ok with size and version");
        check(r.port.flash == img, "flash holds exactly the image");
        check(r.port.writes.back() == SIZE % usbota::BLOCK, "last block = the remainder");
        check(r.port.finishes == 1 && r.port.finishVersion == "2.0.1", "Port::finish once with the version");
        check(r.port.aborts == 0, "no abort");
        check(r.line("ota end") == e, "second end repeats the reply (lost reply)");
        check(r.port.finishes == 1, "second end does not finish again");
        check(r.line("ota status") == "#ota status restart 70001 70001 ok", "status: restart");
        check(r.begin(img) == "#ota err restart_pending", "begin after success: restart_pending");
        check(r.line("ota abort") == "#ota err restart_pending", "abort after success: restart_pending");
        check(r.data(img, 0, 512) == "#ota err restart_pending", "data after success: restart_pending");
    }

    std::printf("--- uneven lines (1, 3, 100, 511 bytes) ---\n");
    {
        Rig r(run);
        r.begin(img);
        size_t off = 0;
        const size_t sizes[] = {1, 3, 100, 511};
        bool ok = true;
        for (int i = 0; off < SIZE; i++) {
            size_t n = sizes[i % 4];
            if (n > SIZE - off) n = SIZE - off;
            ok = ok && r.data(img, off, n) == "#ota ok " + std::to_string(off + n);
            off += n;
        }
        check(ok, "every line acknowledged");
        check(r.line("ota end") == "#ota ok end 70001 2.0.1", "end ok");
        check(r.port.flash == img, "flash holds exactly the image");
    }

    std::printf("--- repeated line, wrong offset, bad lines ---\n");
    {
        Rig r(run);
        r.begin(img);
        check(r.data(img, 0, 512) == "#ota ok 512", "first line");
        check(r.data(img, 0, 512) == "#ota ok 512", "same line again: ok, not written twice");
        check(r.data(img, 1024, 512) == "#ota retry offset 512", "gap: retry offset 512");
        check(r.data(img, 0, 256) == "#ota retry offset 512", "old offset, other length: retry offset");
        check(r.line("ota data 512 @@@@") == "#ota retry data 512", "bad base64: retry data");
        check(r.line("ota data 512 QUJD=") == "#ota retry data 512", "bad padding: retry data");
        check(r.line("ota data 512") == "#ota retry data 512", "no data: retry data");
        check(r.line("ota data x12 QUJD") == "#ota retry data 512", "bad offset: retry data");
        {
            std::vector<uint8_t> big(513, 1);
            std::vector<char> b(800);
            apiline::base64Encode(big.data(), big.size(), b.data());
            check(r.line("ota data 512 " + std::string(b.data())) == "#ota retry data 512", "513 bytes: retry data");
        }
        char tl[usbota::REPLY_MAX];
        r.s.lineTooLong(tl, sizeof(tl));
        check(std::string(tl) == "#ota retry data 512", "line too long for the console: retry data");
        check(r.s.state() == State::RECEIVING, "session still running");
        check(r.sendAll(img, 512, 512) == "all ok", "rest of the image");
        check(r.line("ota end") == "#ota ok end 70001 2.0.1", "end ok");
        check(r.port.flash == img, "flash holds exactly the image (repeat not written)");
        Rig idle(run);
        idle.s.lineTooLong(tl, sizeof(tl));
        check(std::string(tl) == "#ota err usage", "line too long without a session: usage");
    }

    std::printf("--- second begin during a session, end too early ---\n");
    {
        Rig r(run);
        r.begin(img);
        r.data(img, 0, 512);
        check(r.begin(img) == "#ota err busy", "second begin: busy");
        check(r.s.state() == State::RECEIVING && r.s.next() == 512, "the running session is unchanged");
        check(r.line("ota end") == "#ota retry offset 512", "end before all data: retry offset");
        check(r.line("ota abort") == "#ota ok abort", "abort");
        check(r.port.aborts == 1 && r.port.lastAbort == "aborted" && !r.port.open, "port aborted and released");
        check(r.line("ota status") == "#ota status idle 512 70001 aborted", "status after abort");
        check(r.begin(img) == "#ota ok begin 512", "new begin after abort");
    }

    std::printf("--- bad hash, extra data ---\n");
    {
        Rig r(run);
        std::vector<uint8_t> bad = img;
        r.begin(img);                                 // hash of the good image
        bad[30000] ^= 1;                              // one bit changed on the way
        check(r.sendAll(bad, 512) == "all ok", "all lines accepted");
        check(r.line("ota end") == "#ota err sha256", "end: sha256");
        check(r.port.aborts == 1 && r.port.finishes == 0, "aborted, not finished");
        check(r.line("ota end") == "#ota err idle", "session over");

        Rig x(run);
        std::vector<uint8_t> small(img.begin(), img.begin() + 65536);
        x.begin(small);
        check(x.sendAll(small, 512) == "all ok", "65536 bytes accepted");
        check(x.data(img, 65536, 10) == "#ota err size", "more than announced: err size");
        check(x.port.aborts == 1, "aborted");
    }

    std::printf("--- timeout and car busy ---\n");
    {
        Rig r(run);
        r.in.now = 1000;
        r.begin(img);
        r.data(img, 0, 512);
        r.in.now = 1000 + usbota::IDLE_TIMEOUT_MS - 1;
        r.s.poll(r.in, r.out, sizeof(r.out));
        check(r.out[0] == 0, "just before the limit: nothing");
        check(r.line("ota status").find("receiving") != std::string::npos, "status keeps the session alive");
        r.in.now += usbota::IDLE_TIMEOUT_MS - 1;
        r.s.poll(r.in, r.out, sizeof(r.out));
        check(r.out[0] == 0, "limit counted from the status line");
        r.in.now += 1;
        r.s.poll(r.in, r.out, sizeof(r.out));
        check(std::string(r.out) == "#ota err timeout", "30 s without a line: timeout");
        check(r.port.aborts == 1 && r.port.lastAbort == "timeout" && r.s.state() == State::IDLE, "aborted");
        r.s.poll(r.in, r.out, sizeof(r.out));
        check(r.out[0] == 0, "idle: poll says nothing");

        Rig c(run);
        c.begin(img);
        c.data(img, 0, 512);
        c.in.carHold = "car_busy";
        c.s.poll(c.in, c.out, sizeof(c.out));
        check(std::string(c.out) == "#ota err car_busy" && c.port.lastAbort == "car_busy", "reverse during upload: car_busy");
        Rig d(run);
        d.begin(img);
        d.in.carHold = "car_busy";
        check(d.data(img, 0, 512) == "#ota err car_busy", "data line while the car needs the device: car_busy");
        Rig e(run);
        e.begin(img);
        e.sendAll(img, 512);
        e.in.carHold = "car_busy";
        check(e.line("ota end") == "#ota err car_busy" && e.port.finishes == 0, "end while the car needs the device");
        Rig f(run);
        f.in.carHold = "not_parked";
        check(f.begin(img) == "#ota err not_parked", "begin while the car moves: not_parked");
        f.in.carHold = nullptr;
        f.begin(img);
        f.data(img, 0, 512);
        f.in.carHold = "not_parked";
        f.s.poll(f.in, f.out, sizeof(f.out));
        check(std::string(f.out) == "#ota err not_parked" && f.port.lastAbort == "not_parked" && f.port.finishes == 0,
              "moving off during upload: not_parked, no switch");
    }

    std::printf("--- image checks ---\n");
    {
        Rig r(run);
        const std::vector<uint8_t> noHdr = makeImage(SIZE, makeIdent(PROJECT_FW_PRODUCT, "2.0.1", 1, 1, 0), false);
        r.begin(noHdr);
        check(r.sendAll(noHdr, 512) == "#ota err bad_image", "bad header: bad_image at the first block");
        check(r.port.writes.empty(), "nothing written to flash");

        struct Case { const char* what; FwIdent id; const char* reply; };
        const Case cases[] = {
            {"other product", makeIdent("otherproduct", "2.0.1", 1, 1, 0), "#ota err wrong_product"},
            {"no network panel", makeIdent(PROJECT_FW_PRODUCT, "2.0.1", 1, 0, 0), "#ota err no_net"},
            {"other mode", makeIdent(PROJECT_FW_PRODUCT, "2.0.1", 0, 1, 0), "#ota err mode_change"},
            {"CAN transmit capability", makeIdent(PROJECT_FW_PRODUCT, "2.0.1", 1, 1, 1), "#ota err mode_change"},
        };
        for (const Case& c : cases) {
            Rig k(run);
            const std::vector<uint8_t> im = makeImage(SIZE, c.id);
            k.begin(im);
            k.sendAll(im, 512);
            const std::string rep = k.line("ota end");
            check(rep == c.reply && k.port.finishes == 0 && k.port.aborts == 1, c.what);
        }
        // Variant byte: the same rules as over Wi-Fi without any consent (all cases: ota_accept.cpp).
        FwIdent full = makeIdent(PROJECT_FW_PRODUCT, "2.10.0", 1, 1, 1);
        full.variant = fwvariant::pack(fwvariant::BOARD_V2, fwvariant::TX_EXTRA_1A9_RELEASE, false, false);
        struct VCase { const char* what; uint8_t board, extra; const char* reply; };
        const VCase vcases[] = {
            {"another set of transmitted frames", fwvariant::BOARD_V2, fwvariant::TX_EXTRA_NONE, "#ota err mode_change"},
            {"another board", fwvariant::BOARD_PROTO_V1, fwvariant::TX_EXTRA_1A9_RELEASE, "#ota err wrong_board"},
            {"the same variant", fwvariant::BOARD_V2, fwvariant::TX_EXTRA_1A9_RELEASE, "#ota ok end 70001 2.10.1"},
            {"image up to 2.1.0 (variant 0)", 0, 0, "#ota ok end 70001 2.10.1"},
        };
        for (const VCase& c : vcases) {
            Rig k(full);
            FwIdent id = makeIdent(PROJECT_FW_PRODUCT, "2.10.1", 1, 1, 1);
            id.variant = fwvariant::pack(c.board, c.extra, false, false);
            const std::vector<uint8_t> im = makeImage(SIZE, id);
            k.begin(im);
            k.sendAll(im, 512);
            check(k.line("ota end") == c.reply, c.what);
        }
        Rig m(run);
        std::vector<uint8_t> noMark = img;
        noMark[9000] = 0;                             // marker broken
        m.begin(noMark);
        m.sendAll(noMark, 512);
        check(m.line("ota end") == "#ota err wrong_product", "no marker: wrong_product");

        Rig v(run);
        const std::vector<uint8_t> odd = makeImage(SIZE, makeIdent(PROJECT_FW_PRODUCT, "2.0 x\x01", 1, 1, 0));
        v.begin(odd);
        v.sendAll(odd, 512);
        check(v.line("ota end") == "#ota ok end 70001 2.0?x?", "version text sanitised (no spaces, printable)");
    }

    std::printf("--- Port errors ---\n");
    {
        Rig r(run);
        r.port.failWriteAt = 3;
        r.begin(img);
        check(r.sendAll(img, 512) == "#ota err flash", "write error: flash");
        check(r.port.aborts == 1 && !r.port.open, "aborted and released");
        Rig f(run);
        f.port.finishResult = "bad_image";
        f.begin(img);
        f.sendAll(img, 512);
        check(f.line("ota end") == "#ota err bad_image", "image check by the Port fails: its reason");
        check(f.port.aborts == 0 && f.s.state() == State::IDLE, "session over without a second abort");
        check(f.begin(img) == "#ota ok begin 512", "a new upload may start");
    }

    std::printf("--- line lengths ---\n");
    {
        std::vector<uint8_t> full(usbota::MAX_CHUNK, 0xFF);
        std::vector<char> b(800);
        size_t n = apiline::base64Encode(full.data(), full.size(), b.data());
        const std::string l = "ota data 4294967295 " + std::string(b.data());
        check(n == usbota::B64_MAX, "512 bytes = 684 base64 characters");
        check(l.size() + 1 <= usbota::LINE_CAP, "longest data line fits LINE_CAP");
        std::printf("      longest data line: %zu characters, LINE_CAP %zu\n", l.size(), usbota::LINE_CAP);
    }

    std::printf("%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
