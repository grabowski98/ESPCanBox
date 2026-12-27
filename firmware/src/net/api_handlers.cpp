// The panel's /api/... requests (except the firmware update, which is in ota.cpp).
// Format of every response: docs/PANEL_API.md; handler rules: http_server.h.
//
// All functions of this file run in the web server task. They take car data ONLY from the copies
// in diag_hub (state snapshot, rings), and order commands from the main loop via diagPostRequest.
// No function touches CAN, the UART, sound, outputs or logic objects. Exception: the USB "api" part at the
// end of the file runs in the main loop and writes to USB through console.h (api_usb.h).
// The working buffers are static: there is a single web task, and the read handlers shared with USB
// (ApiIo below) run under s_apiLock, so requests do not overlap.
#include "config.h"

#if NET_ENABLED

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "can_tx_arm.h"
#include "console.h"
#include "decoder.h"          // SettingCmdResult, settingCmdResultName (lib/core, no hardware)
#include "diag_hub.h"
#include "http_server.h"
#include "http_watch.h"        // GET /api/watch (live car lines)
#include "net.h"              // NET_APPLY_DELAY_MS
#include "ota.h"
#include "settings.h"
#include "settings_backup.h"
#include "vbat_cal.h"
#include "beep_tone.h"
#include "fw_variant.h"
#include "parking_beeper.h"
#include "profile_select.h"
#include "profile_choice.h"
#include "restart_rules.h"
#include "ui_lang.h"
#include "version.h"
#include "web_auth.h"
#include "xp_keys_custom.h"
#include "api_usb.h"
#include "tablet_lines.h"      // CAR2_LINE_MAX (room left for the "car watch" lines)
#include "usb_ota.h"           // usbota::isOtaLine (refused here: USB console only)
#include "archive.h"          // GET /api/canarchive.log
#include "api_line.h"         // parsing of the "api" line and the "#api" lines (lib/core, test_host/api_line)

extern TaskHandle_t loopTaskHandle;   // main loop task (Arduino core, main.cpp)

// ---------- web task working buffers ----------

static StatusSnapshot s_snap;                           // copy of the state snapshot
static TraceRecord s_frames[HTTP_FRAME_BATCH];          // portion of frames from under the lock
static LineLog::Entry s_logEntries[HTTP_LOG_ENTRIES];   // portion of lines
static char s_logText[HTTP_LOG_TEXT];
static TableEntry s_table[FrameTable::MAX_IDS];
static NetRequest s_req;                                // request for the queue (approx. 200 B, not on the stack)
static NetRequest s_cmdReq;                             // the same for /api/cmd, keymap, lang, settings (HTTP and USB, under s_apiLock)
static xp::KeyCustomizer s_keyCheck;                    // trial parseMap: checking the table notation

// Device boot number (bootId from the state snapshot). It does not change until a restart, so it is enough to
// read it once; afterwards /api/hello and the responses with cursors do not need the hub lock.
static uint32_t s_bootId = 0;
static bool s_haveBoot = false;

// ---------- request input / output: HTTP or the USB console (command "api") ----------
// The same functions build the response for the panel over Wi-Fi and for the tablet over the USB cable.
// The HTTP version runs in the web task, the USB version in the main loop; the working buffers above are
// shared, so every request holds s_apiLock (mutex) while it builds the response.
class ApiIo {
public:
    virtual bool queryValue(const char* key, char* out, size_t cap) = 0;
    virtual bool queryU32(const char* key, uint32_t& out, bool& present) = 0;
    virtual bool peerIsAp() = 0;
    virtual char* buf() = 0;
    virtual size_t cap() = 0;
    virtual esp_err_t json(const JsonWriter& j, HttpStatus st = HttpStatus::OK) = 0;
    virtual esp_err_t error(HttpStatus st, const char* code, const char* detail = nullptr) = 0;
    const char* body = nullptr;     // form body (POST)
    size_t bodyLen = 0;
};

// Smallest stack headroom of the web task: sampled by that task itself (HttpIo exists only there). A stored task
// handle would dangle when the server stops.
static volatile uint32_t s_httpStackFree = 0;

class HttpIo : public ApiIo {
public:
    explicit HttpIo(httpd_req_t* r) : req(r) { s_httpStackFree = (uint32_t)uxTaskGetStackHighWaterMark(nullptr); }
    bool queryValue(const char* k, char* o, size_t c) override { return httpQueryValue(req, k, o, c); }
    bool queryU32(const char* k, uint32_t& o, bool& p) override { return httpQueryU32(req, k, o, p); }
    bool peerIsAp() override { return httpPeerIsAp(req); }
    char* buf() override { return httpBuf(); }
    size_t cap() override { return HTTP_BUF_SIZE; }
    // Under s_apiLock (defer = true) the finished text is only noted and sent by flush() after the lock is released:
    // a slow Wi-Fi client must not hold the lock and turn away the tablet on USB (audit 23.12.2026). The text stays in
    // httpBuf(), which only the web task uses. A text built elsewhere (a local buffer) goes out at once.
    esp_err_t json(const JsonWriter& j, HttpStatus st) override {
        if (!defer || !j.ok() || j.c_str() != httpBuf()) return httpSendJson(req, j, st);
        pending = true;
        pendStatus = st;
        pendLen = j.length();
        return ESP_OK;
    }
    esp_err_t flush(esp_err_t result) {
        if (!pending) return result;
        pending = false;
        return httpSendJsonText(req, httpBuf(), pendLen, pendStatus);
    }
    esp_err_t error(HttpStatus st, const char* c, const char* d) override { return httpSendError(req, st, c, d); }
    httpd_req_t* req;
    bool defer = false;

private:
    bool pending = false;
    HttpStatus pendStatus = HttpStatus::OK;
    size_t pendLen = 0;
};

static SemaphoreHandle_t s_apiLock = nullptr;
static StaticSemaphore_t s_apiLockMem;
// Created in the main loop task (apiRegisterRoutes or the first "api" from USB), before anyone uses it.
static void apiLockInit() {
    if (s_apiLock == nullptr) s_apiLock = xSemaphoreCreateMutexStatic(&s_apiLockMem);
}
// The panel waits up to 2 s (USB holds the mutex only while building, approx. ms), USB does not wait at all.
static esp_err_t runLocked(ApiIo& io, TickType_t wait, esp_err_t (*fn)(ApiIo&)) {
    if (s_apiLock == nullptr || xSemaphoreTake(s_apiLock, wait) != pdTRUE) {
        return io.error(HttpStatus::UNAVAILABLE, "busy");
    }
    esp_err_t e = fn(io);
    xSemaphoreGive(s_apiLock);
    return e;
}
// Over Wi-Fi: built under the lock, sent after it.
static esp_err_t runLocked(HttpIo& io, TickType_t wait, esp_err_t (*fn)(ApiIo&)) {
    io.defer = true;
    const esp_err_t e = runLocked(static_cast<ApiIo&>(io), wait, fn);
    io.defer = false;
    return io.flush(e);
}
static const TickType_t HTTP_API_LOCK_WAIT = pdMS_TO_TICKS(2000);

// Copy of the state snapshot into s_snap. false: an error response has been sent ('ret' to return).
// Never published = 503 not_ready; lock taken = 503 busy.
static bool loadSnapshot(ApiIo& io, esp_err_t& ret) {
    if (diagGetStatus(s_snap)) {
        s_bootId = s_snap.bootId;
        s_haveBoot = true;
        return true;
    }
    ret = io.error(HttpStatus::UNAVAILABLE, s_haveBoot ? "busy" : "not_ready");
    return false;
}

// Boot number for the response. When still unknown, an attempt to read the state snapshot.
static bool loadBoot(ApiIo& io, esp_err_t& ret) {
    if (s_haveBoot) return true;
    return loadSnapshot(io, ret);
}

// Age of a timestamp: 'nowMs' taken AFTER copying the data, a negative result = 0 (net.h, "Time").
static uint32_t ageMs(uint32_t nowMs, uint32_t stampMs) {
    int32_t d = (int32_t)(nowMs - stampMs);
    return d < 0 ? 0u : (uint32_t)d;
}

// Text from a fixed-size field that need not be zero-terminated.
static void jsonField(JsonWriter& j, const char* s, size_t cap) { j.strN(s, strnlen(s, cap)); }

static void jsonIp(JsonWriter& j, const uint8_t ip[4]) {
    char b[16];
    snprintf(b, sizeof(b), "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
    j.str(b);
}

static const char* resetReasonName(uint8_t r) {
    static const char* const names[16] = {"unknown", "poweron", "ext", "sw", "panic", "int_wdt", "task_wdt", "wdt",
                                          "deepsleep", "brownout", "sdio", "usb", "jtag", "efuse", "pwr_glitch",
                                          "cpu_lockup"};
    return r < 16 ? names[r] : "unknown";
}

static const char* otaStateName(OtaImgState s) {
    switch (s) {
        case OtaImgState::VALID: return "valid";
        case OtaImgState::PENDING: return "pending";
        default: return "none";
    }
}

static const char* wifiPhaseName(WifiPhase p) {
    switch (p) {
        case WifiPhase::STARTING: return "starting";
        case WifiPhase::RUNNING: return "running";
        case WifiPhase::STOPPING: return "stopping";
        case WifiPhase::FAILED: return "failed";
        default: return "off";
    }
}

// Panel language stored in the device, only when this image has that dictionary. false = none (English).
static bool storedLang(char* out, size_t cap) {
    return settingsGetUiLang(out, cap) && uilang::inList(out, netUiLangs());
}

// Room for finishing a response with an array (closing the array and the object, plus a margin).
static const size_t JSON_TAIL_RESERVE = 64;

// ---------- GET /api/hello (no login) ----------

static esp_err_t apiHello(ApiIo& io) {
    esp_err_t ret = ESP_OK;
    if (!loadBoot(io, ret)) return ret;     // without the boot number the panel would misdetect a restart
    char b[160];
    JsonWriter j(b, sizeof(b));
    j.beginObject();
    j.key("product"); j.str(FW_PRODUCT);
    j.key("api"); j.unum(FW_API_VERSION);
    j.key("boot"); j.unum(s_bootId);
    // The lockout applies only to clients outside the device's own network (httpRequireAuth): a client from the
    // device's network gets 0, otherwise the panel would not let it log in, although the device would accept it.
    j.key("locked"); j.unum(io.peerIsAp() ? 0u : httpLoginLockedS());
    // Panel language stored in the device (no login: the login screen opens in it). null = English.
    char lang[SET_UI_LANG_CAP];
    j.key("lang");
    if (storedLang(lang, sizeof(lang))) j.str(lang); else j.null();
    j.endObject();
    return io.json(j);
}

// ---------- GET /api/status ----------

static esp_err_t apiStatus(ApiIo& io) {
    esp_err_t ret = ESP_OK;
    if (!loadSnapshot(io, ret)) return ret;
    uint32_t logHead = 0, logOldest = 0, trHead = 0, trOldest = 0;
    if (!diagHeads(logHead, logOldest, trHead, trOldest)) {
        return io.error(HttpStatus::UNAVAILABLE, "busy");
    }
    const StatusSnapshot& s = s_snap;
    const uint32_t now = millis();          // AFTER copying the data
    const FwIdent& id = fwIdent();

    JsonWriter j(io.buf(), io.cap());
    j.beginObject();

    j.key("sys");
    j.beginObject();
    j.key("version"); jsonField(j, id.version, sizeof(id.version));
    j.key("build"); jsonField(j, id.build, sizeof(id.build));
    j.key("elf"); j.str(otaRunningElf());
    j.key("mode"); j.str(fwModeName(id.mode));
    j.key("canTx"); j.boolean(id.canTx != 0);
    j.key("carProfile"); j.str(activeCar().id);     // the panel shows frame names and hides VIN frames of ONE profile
    // Variant (lib/core/fw_variant.h): env = the PlatformIO environment / release file name, board = board name.
    {
        char env[40];
        fwvariant::name(id.mode == 1, id.net == 1, id.canTx, id.variant, env, sizeof(env));
        j.key("env"); j.str(env);
        j.key("board"); j.str(fwvariant::boardName(id.variant));
    }
    j.key("boot"); j.unum(s.bootId);
    j.key("uptimeMs"); j.unum(now);
    j.key("resetReason"); j.str(resetReasonName(s.resetReason));
    j.key("heapFree"); j.unum(ESP.getFreeHeap());
    j.key("heapMin"); j.unum(ESP.getMinFreeHeap());
    j.key("heapLargest"); j.unum(ESP.getMaxAllocHeap());
    j.key("loopBusyPct"); j.unum(s.loopBusyPct);
    j.key("cpu0Pct"); j.unum(s.cpu0Pct);
    j.key("loopMaxUs"); j.unum(s.loopMaxUs);
    j.key("loopsPerSec"); j.unum(s.loopsPerSec);
    // On this port the result of uxTaskGetStackHighWaterMark is in BYTES.
    j.key("stackLoopFree"); j.unum(loopTaskHandle != nullptr ? (uint32_t)uxTaskGetStackHighWaterMark(loopTaskHandle) : 0u);
    j.key("stackHttpFree"); j.unum(s_httpStackFree);   // sampled in the web task, the same over USB (0 = no request over Wi-Fi yet)
    j.key("stackWifiFree"); j.unum(s.wifi.stackFree);
    j.key("stackWatchFree"); j.unum(watchStackFree());   // sender task of GET /api/watch
    j.key("tempC"); j.fixed(temperatureRead(), 1);   // NAN (sensor error) -> null
    j.key("otaState"); j.str(otaStateName(otaRunningState()));
    j.key("otaBusy"); j.boolean(otaBusy());
    j.key("restartPending"); j.boolean(otaRestartPending());
    j.key("hubDrops"); j.unum(diagDrops());
    // Whether THIS client is in the device's own network (by the connection addresses): only such a client may
    // arm CAN transmission and change the item mask from the panel.
    j.key("clientAp"); j.boolean(io.peerIsAp());
    j.endObject();

    j.key("can");
    j.beginObject();
    j.key("ok"); j.boolean(s.canOk);
    j.key("rx"); j.unum(s.can.received);
    j.key("missed"); j.unum(s.can.missed);
    j.key("overrun"); j.unum(s.can.overrun);
    j.key("busErrors"); j.unum(s.can.busErrors);
    j.key("dropped"); j.unum(s.can.dropped);        // 29-bit and remote frames, not counted in "rx"
    j.key("framesPerSec"); j.unum(s.framesPerSec);
    j.key("busAlive"); j.boolean(s.busAlive);
    // Controller mode chosen at start (a firmware setting, not a measurement): false only in the
    // transmit-capable build after an armed start (controller NORMAL, transmitter closed outside the frame window).
    j.key("listenOnly"); j.boolean(s.canListenOnly);
    // CAN transmit gate (since 0.9.0). In a build without transmit hardware "built" = false,
    // "state" = "none" and all zeros. "armNext": arming saved, takes effect after a restart.
    {
        const TxState txs = (TxState)s.canTxState;
        j.key("tx");
        j.beginObject();
        j.key("built"); j.boolean(txs != TxState::NOT_BUILT);
        j.key("armed"); j.boolean(txs != TxState::NOT_BUILT && txs != TxState::DISARMED);
        j.key("armNext"); j.boolean(s.canTxArmNext);
        j.key("state"); j.str(txStateName(txs));
        j.key("fault");
        if (s.canTxFault != 0) j.str(txFaultName((TxFault)s.canTxFault)); else j.null();
        j.key("sent"); j.unum(s.canTxSent);
        j.key("acked"); j.unum(s.canTxAcked);
        j.key("failed"); j.unum(s.canTxFailed);
        j.key("refused"); j.unum(s.canTxRefused);
        j.key("tec"); j.unum(s.canTxTec);
        j.key("rec"); j.unum(s.canTxRec);
        j.endObject();
    }
    j.endObject();

    j.key("car");
    j.beginObject();
    j.key("ignition"); j.boolean(s.ignition);
    j.key("ignitionRaw");
    if (s.ignitionFresh) j.unum(s.ignitionRaw); else j.null();      // a stale byte is not a reading
    j.key("acc"); j.boolean(s.acc);
    j.key("pre"); j.boolean(s.pre);         // ACC from the unlocking, ignition not on yet ("earlyacc"; since 2.9.0)
    // The option itself: null = not possible here (listen mode, or a profile without the central locking).
    j.key("earlyAcc");
    if (s.earlyAccPossible) j.boolean(s.earlyAccOn); else j.null();
    j.key("reverse"); j.boolean(s.reverse);
    // The car needs the device (reverse or active sensors): commands that write flash, the test beep and a
    // restart are refused or wait in this state. Lets the panel say so before the user tries (added after 2.0.0).
    j.key("busy"); j.boolean(carNeedsDevice(s));
    j.key("lights"); j.boolean(s.lights);
    j.key("doors");
    if (s.doorsKnown) j.unum(s.doors); else j.null();               // no door frame: unknown
    // Where the 12 V divider measures (board header): "after_diode" (proto_v1, approx. 0.8 V below the battery) or
    // "input" (board v2). Added after 2.0.0.
    j.key("batteryPoint"); j.str(BOARD_VBAT_AFTER_DIODE ? "after_diode" : "input");
    // batteryV = the battery when "vcal" was done (as in "stat"), else the measuring point. batteryRailV = always the
    // measuring point, vbatCal = the offset in mV (0 = not calibrated). Both added after 2.0.0.
    const bool vOk = s.batteryV >= NET_VBAT_VALID_MIN_V;
    j.key("batteryV");
    if (vOk) j.fixed(vbatcal::apply(s.batteryV, s.vbatCalMv, NET_VBAT_VALID_MIN_V), 2); else j.null();
    j.key("batteryRailV");
    if (vOk) j.fixed(s.batteryV, 2); else j.null();
    j.key("vbatCal"); j.num(s.vbatCalMv);
    j.key("outsideTempC");
    if (s.haveOutsideTemp) j.fixed(s.outsideTempC, 1); else j.null();
    // Vehicle settings (since 0.8.0, read only): last frame 260, state sent to the radio in frame 38,
    // last radio command 80. In the build without transmission "frame" is always null, "tookMs" always 0.
    j.key("settings");
    j.beginObject();
    j.key("raw260");
    if (s.set260Seen) j.hex(s.set260, s.set260Len <= 8 ? s.set260Len : 8); else j.null();
    j.key("ageMs");
    if (s.set260Seen) j.unum(ageMs(now, s.set260Ms)); else j.null();
    j.key("state38"); j.hex(s.set38, sizeof(s.set38));
    j.key("last");
    if (s.setHaveLast) {
        j.beginObject();
        j.key("id"); j.unum(s.setLastId);
        j.key("value"); j.unum(s.setLastValue);
        j.key("result"); j.str(settingCmdResultName((SettingCmdResult)s.setLastResult));
        j.key("tookMs"); j.unum(s.setLastTookMs);
        j.key("ageMs"); j.unum(ageMs(now, s.setLastMs));
        j.key("frame");
        if (s.setLastHaveFrame) j.hex(s.setLastFrame, sizeof(s.setLastFrame)); else j.null();
        j.endObject();
    } else {
        j.null();
    }
    j.key("accepted"); j.unum(s.setAccepted);
    j.key("notAccepted"); j.unum(s.setNotAccepted);
    j.key("refused"); j.unum(s.setRefused);
    j.key("mask"); j.unum(s.setMask);     // mask of enabled items (bit = item number)
    j.endObject();
    j.endObject();

    j.key("park");
    j.beginObject();
    j.key("fresh"); j.boolean(s.parkFresh);
    j.key("rearStatus"); j.unum(s.park.rearStatus);
    j.key("frontStatus"); j.unum(s.park.frontStatus);
    j.key("sound"); j.boolean(s.park.soundRequest);
    j.key("soundFront"); j.boolean(s.park.soundFront);
    j.key("interval"); j.unum(s.park.intervalRaw);
    j.key("rear");
    j.beginArray(); j.unum(s.park.rearLeft); j.unum(s.park.rearCenter); j.unum(s.park.rearRight); j.endArray();
    j.key("front");
    j.beginArray(); j.unum(s.park.frontLeft); j.unum(s.park.frontCenter); j.unum(s.park.frontRight); j.endArray();
    j.key("beeping"); j.boolean(s.beeping);
    j.key("continuous"); j.boolean(s.continuous);
    j.endObject();

    j.key("radio");
    j.beginObject();
    j.key("ok"); j.boolean(s.radioOk);
    j.key("txEnabled"); j.boolean(s.radioTxEnabled);
    j.key("heard"); j.boolean(s.radio.everHeard);
    j.key("ageMs");
    if (s.radio.everHeard) j.unum(ageMs(now, s.radio.lastFrameMs)); else j.null();
    j.key("on"); j.boolean(s.radio.radioOn);
    j.key("volume"); j.unum(s.radio.volume);
    j.key("muted"); j.boolean(s.radio.muted);
    j.key("source");
    j.beginArray();
    for (int i = 0; i < 8; i++) j.unum(s.radio.source[i]);
    j.endArray();
    j.key("time");
    if (s.radio.haveTime) {
        char t[24];
        snprintf(t, sizeof(t), "20%02u-%02u-%02u %02u:%02u", s.radio.year % 100u, s.radio.month % 100u,
                 s.radio.day % 100u, s.radio.hour % 100u, s.radio.minute % 100u);
        j.str(t);
    } else {
        j.null();
    }
    j.key("rxFrames"); j.unum(s.radioRx.frames);
    j.key("rxAcks"); j.unum(s.radioRx.acks);
    j.key("rxBadChecksum"); j.unum(s.radioRx.badChecksum);
    j.key("rxBadLength"); j.unum(s.radioRx.badLength);
    j.key("rxTimeouts"); j.unum(s.radioRx.timeouts);
    j.key("rxStray"); j.unum(s.radioRx.strayBytes);
    j.key("rxLengthMismatch"); j.unum(s.radioRx.lengthMismatch);
    j.key("txFrames"); j.unum(s.radioTx.framesSent);
    j.key("txAcks"); j.unum(s.radioTx.acksSent);
    j.key("txSuppressed"); j.unum(s.radioTx.framesSuppressed);
    j.key("txQueue"); j.unum(s.txQueue);
    j.key("txQueueCap"); j.unum(s.txQueueCap);
    j.key("txDropped"); j.unum(s.txDropped);
    j.key("keysDropped"); j.unum(s.keysDropped);
    j.key("txGated"); j.unum(s.txGated);
    j.key("slotsFull"); j.unum(s.slotsFull);
    j.key("settingCount"); j.unum(s.radio.settingCount);
    j.key("lastSetting");
    j.beginArray(); j.unum(s.radio.lastSettingId); j.unum(s.radio.lastSettingValue); j.endArray();
    j.key("airCount"); j.unum(s.radio.airCount);
    j.key("lastAir");
    j.beginArray(); j.unum(s.radio.lastAirId); j.unum(s.radio.lastAirValue); j.endArray();
    j.key("unknownCount"); j.unum(s.radio.unknownCount);
    j.endObject();

    j.key("audio");
    j.beginObject();
    j.key("ok"); j.boolean(s.audioOk);
    j.key("volume"); j.unum(s.audioVolume);
    j.key("volumeMax"); j.unum((uint32_t)AUDIO_VOLUME_MAX);
    // Beep tone ("tone"): toneHz = the tone played, toneSet = stored by the user (false = car default toneDefaultHz).
    j.key("toneHz"); j.unum(beeptone::effective(s.toneHz, BeeperConfig().freqFrontHz));
    j.key("toneSet"); j.boolean(beeptone::storedValid(s.toneHz));
    j.key("toneDefaultHz"); j.unum(BeeperConfig().freqFrontHz);
    j.key("toneMinHz"); j.unum(beeptone::MIN_HZ);
    j.key("toneMaxHz"); j.unum(beeptone::MAX_HZ);
    j.endObject();

    const WifiStatus& w = s.wifi;
    j.key("wifi");
    j.beginObject();
    j.key("on"); j.boolean(w.phase == WifiPhase::RUNNING);
    j.key("phase"); j.str(wifiPhaseName(w.phase));
    j.key("apSsid"); jsonField(j, w.apSsid, sizeof(w.apSsid));
    j.key("apIp"); jsonIp(j, w.apIp);
    j.key("apChannel"); j.unum(w.apChannel);
    j.key("apStations"); j.unum(w.apStations);
    j.key("staConfigured"); j.boolean(w.staConfigured);
    j.key("staSsid"); jsonField(j, w.staSsid, sizeof(w.staSsid));
    j.key("staConnected"); j.boolean(w.staConnected);
    j.key("staIp");
    if (w.staConnected) jsonIp(j, w.staIp); else j.null();
    j.key("staRssi");
    if (w.staConnected) j.num(w.staRssi); else j.null();
    j.key("staLastReason"); j.unum(w.staLastReason);
    j.key("hostname"); j.str(NET_HOSTNAME);
    j.key("maxStepMs"); j.unum(w.maxStepMs);
    j.key("startFails"); j.unum(w.startFails);
    j.key("gaveUp"); j.boolean(w.gaveUp);
    j.key("blocked"); j.boolean(w.blockedByFaults);
    j.key("lanAdmin"); j.boolean(settingsLanAdmin());
    j.key("auto"); j.boolean(w.autoMode);
    j.key("autoOff"); j.boolean(w.autoOff);
    j.key("openLeftS"); j.unum(w.openLeftS);
    j.endObject();

    j.key("log");
    j.beginObject(); j.key("head"); j.unum(logHead); j.key("oldest"); j.unum(logOldest); j.endObject();
    j.key("trace");
    j.beginObject(); j.key("head"); j.unum(trHead); j.key("oldest"); j.unum(trOldest); j.endObject();

    j.endObject();
    return io.json(j);
}

// ---------- GET /api/log ----------

static esp_err_t apiLog(ApiIo& io) {
    esp_err_t ret = ESP_OK;
    uint32_t cursor = 0;
    bool present = false;
    if (!io.queryU32("c", cursor, present) && present) {
        return io.error(HttpStatus::BAD_REQUEST, "bad_request", "c");
    }
    if (!present) cursor = 0;               // from the oldest line in memory
    if (!loadBoot(io, ret)) return ret;

    uint32_t dropped = 0;
    bool ok = false;
    size_t n = diagReadLog(cursor, s_logEntries, HTTP_LOG_ENTRIES, s_logText, sizeof(s_logText), dropped, ok);
    if (!ok) return io.error(HttpStatus::UNAVAILABLE, "busy");
    if (!present) dropped = 0;              // without a cursor nothing was "lost" (PANEL_API 1.5)
    uint32_t logHead = 0, logOldest = 0, trHead = 0, trOldest = 0;
    if (!diagHeads(logHead, logOldest, trHead, trOldest)) {
        return io.error(HttpStatus::UNAVAILABLE, "busy");
    }
    // Lines are consecutive: the first copied one has the number (cursor after the read) - n.
    const uint32_t firstSeq = cursor - (uint32_t)n;

    JsonWriter j(io.buf(), io.cap());
    j.beginObject();
    j.key("boot"); j.unum(s_bootId);
    // Fields next / head / dropped are appended at the end: 'next' depends on how many lines fit.
    j.key("lines");
    j.beginArray();
    size_t used = 0;
    for (size_t i = 0; i < n; i++) {
        const LineLog::Entry& e = s_logEntries[i];
        // Worst case of text encoding: 6 characters per byte (\u00XX). A line that might not
        // fit waits for the next request (next < head), instead of spoiling the whole response.
        if (io.cap() - j.length() < (size_t)e.len * 6 + 32 + JSON_TAIL_RESERVE) break;
        if ((size_t)e.offset + e.len > sizeof(s_logText)) break;   // should not happen
        j.beginArray();
        j.unum(e.ms);
        j.strN(s_logText + e.offset, e.len);
        j.endArray();
        used++;
    }
    j.endArray();
    j.key("next"); j.unum(firstSeq + (uint32_t)used);
    j.key("head"); j.unum(logHead);
    j.key("dropped"); j.unum(dropped);
    j.endObject();
    return io.json(j);
}

// ---------- GET /api/frames ----------

// ID filter: 1..3 hex digits, value up to 7FF. false = invalid notation.
static bool parseIdFilter(const char* v, uint16_t& out) {
    size_t n = strlen(v);
    if (n == 0 || n > 3) return false;
    uint32_t acc = 0;
    for (size_t i = 0; i < n; i++) {
        char c = v[i];
        uint32_t d;
        if (c >= '0' && c <= '9') d = (uint32_t)(c - '0');
        else if (c >= 'A' && c <= 'F') d = (uint32_t)(c - 'A' + 10);
        else if (c >= 'a' && c <= 'f') d = (uint32_t)(c - 'a' + 10);
        else return false;
        acc = acc * 16 + d;
    }
    if (acc > 0x7FF) return false;
    out = (uint16_t)acc;
    return true;
}

// One frame as [ms,"ID","DATA"].
static void jsonFrame(JsonWriter& j, const TraceRecord& r) {
    j.beginArray();
    j.unum(r.ms);
    j.hexId(r.id);
    j.hex(r.data, r.len <= 8 ? r.len : 8);
    j.endArray();
}

static esp_err_t apiFrames(ApiIo& io) {
    esp_err_t ret = ESP_OK;

    uint32_t cursor = 0;
    bool cPresent = false;
    if (!io.queryU32("c", cursor, cPresent) && cPresent) {
        return io.error(HttpStatus::BAD_REQUEST, "bad_request", "c");
    }
    if (!cPresent) cursor = 0;

    uint16_t idFilter = FrameTrace::NO_FILTER;
    {
        char v[8];
        bool got = io.queryValue("id", v, sizeof(v));
        // httpQueryValue does not distinguish a missing parameter from an invalid notation. The mere presence is reported by
        // httpQueryU32 ('present'); its numeric result does not matter here (the ID is hexadecimal).
        uint32_t unused = 0;
        bool idPresent = false;
        (void)io.queryU32("id", unused, idPresent);
        if (idPresent && (!got || !parseIdFilter(v, idFilter))) {
            return io.error(HttpStatus::BAD_REQUEST, "bad_request", "id");
        }
    }

    uint32_t maxFrames = HTTP_FRAMES_DEFAULT;
    bool mPresent = false;
    uint32_t m = 0;
    if (io.queryU32("max", m, mPresent)) {
        if (m == 0) return io.error(HttpStatus::BAD_REQUEST, "bad_request", "max");
        maxFrames = m > HTTP_FRAMES_MAX ? HTTP_FRAMES_MAX : m;
    } else if (mPresent) {
        return io.error(HttpStatus::BAD_REQUEST, "bad_request", "max");
    }
    if (!loadBoot(io, ret)) return ret;

    JsonWriter j(io.buf(), io.cap());
    j.beginObject();
    j.key("boot"); j.unum(s_bootId);
    j.key("frames");
    j.beginArray();

    // Frames read in portions: the hub lock is held only while copying one portion,
    // the JSON text is assembled without the lock.
    uint32_t total = 0;
    uint32_t droppedSum = 0;
    bool first = true;
    while (total < maxFrames) {
        uint32_t want = maxFrames - total;
        if (want > HTTP_FRAME_BATCH) want = HTTP_FRAME_BATCH;
        uint32_t dropped = 0;
        bool ok = false;
        size_t n = diagReadFrames(cursor, s_frames, want, dropped, idFilter, ok);
        if (!ok) {
            if (first) return io.error(HttpStatus::UNAVAILABLE, "busy");
            break;                              // what we already have is a valid response anyway
        }
        if (first && !cPresent) dropped = 0;   // no cursor: from the oldest, no losses
        droppedSum += dropped;
        first = false;
        for (size_t i = 0; i < n; i++) jsonFrame(j, s_frames[i]);
        total += (uint32_t)n;
        if (n < want) break;                    // everything up to the current end of the ring has been scanned
    }
    j.endArray();

    uint32_t logHead = 0, logOldest = 0, trHead = 0, trOldest = 0;
    if (!diagHeads(logHead, logOldest, trHead, trOldest)) trHead = cursor;
    j.key("next"); j.unum(cursor);
    j.key("head"); j.unum(trHead);
    j.key("dropped"); j.unum(droppedSum);
    j.endObject();
    return io.json(j);
}

// ---------- GET /api/table ----------

static esp_err_t apiTable(ApiIo& io) {
    uint32_t overflow = 0;
    bool ok = false;
    uint8_t n = diagReadTable(s_table, FrameTable::MAX_IDS, overflow, ok);
    if (!ok) return io.error(HttpStatus::UNAVAILABLE, "busy");
    const uint32_t now = millis();          // AFTER copying the table: age never negative

    JsonWriter j(io.buf(), io.cap());
    j.beginObject();
    j.key("nowMs"); j.unum(now);
    j.key("overflow"); j.unum(overflow);
    j.key("ids");
    j.beginArray();
    for (uint8_t i = 0; i < n; i++) {
        const TableEntry& e = s_table[i];
        j.beginArray();
        j.hexId(e.id);
        j.unum(e.count);
        j.unum(e.periodMs);
        j.unum(ageMs(now, e.lastMs));
        j.hex(e.data, e.len <= 8 ? e.len : 8);
        j.endArray();
    }
    j.endArray();
    j.endObject();
    return io.json(j);
}

// ---------- GET /api/keymap ----------

static esp_err_t apiKeymapGet(ApiIo& io) {
    esp_err_t ret = ESP_OK;
    if (!loadSnapshot(io, ret)) return ret;
    const StatusSnapshot& s = s_snap;
    const uint32_t now = millis();

    JsonWriter j(io.buf(), io.cap());
    j.beginObject();
    j.key("max"); j.unum(xp::KeyCustomizer::MAP_SIZE);
    j.key("map");
    j.beginArray();
    uint8_t cnt = s.keyMapCount <= xp::KeyCustomizer::MAP_SIZE ? s.keyMapCount : xp::KeyCustomizer::MAP_SIZE;
    for (uint8_t i = 0; i < cnt; i++) {
        j.beginArray(); j.hexByte(s.keyMap[i].from); j.hexByte(s.keyMap[i].to); j.endArray();
    }
    j.endArray();
    j.key("defaults");
    j.beginArray();
    // Defaults of the active car profile (const data; the same table the Decoder got in decoder.begin), only
    // for the radio protocol they are written for (CarProfile::keyRemapProtocol).
    const vehicle::CarProfile& car = activeCar();
    const bool defaultsApply = !car.keyRemapProtocol || strcmp(car.keyRemapProtocol, activeRadio().id) == 0;
    for (uint8_t i = 0; defaultsApply && i < car.keyRemapDefaultCount && i < xp::KeyCustomizer::MAP_SIZE; i++) {
        const vehicle::KeyRemapDefault& d = car.keyRemapDefaults[i];
        if (d.from == d.to) continue;
        j.beginArray(); j.hexByte(d.from); j.hexByte(d.to); j.endArray();
    }
    j.endArray();
    j.key("lastKey");
    if (s.haveLastKey) {
        j.beginObject();
        j.key("code"); j.hexByte(s.lastKeyCode);
        j.key("state"); j.unum(s.lastKeyState);
        j.key("ageMs"); j.unum(ageMs(now, s.lastKeyMs));
        j.endObject();
    } else {
        j.null();
    }
    j.endObject();
    return io.json(j);
}

// ---------- GET /api/trace.log ----------

// Sends the collected text as a response chunk. false = send error (connection to be closed).
static bool flushChunk(httpd_req_t* req, size_t& fill) {
    if (fill == 0) return true;
    esp_err_t e = httpd_resp_send_chunk(req, httpBuf(), (ssize_t)fill);
    fill = 0;
    vTaskDelay(1);                          // yield the processor (core 0 idle task watchdog)
    return e == ESP_OK;
}

static esp_err_t traceLogLocked(httpd_req_t* req) {
    bool mask = true;                       // VIN masking enabled by default
    {
        char v[4];
        if (httpQueryValue(req, "mask", v, sizeof(v)) && strcmp(v, "0") == 0) mask = false;
    }
    // End of file = number of the next frame at the moment of starting.
    uint32_t logHead = 0, logOldest = 0, endSeq = 0, trOldest = 0;
    if (!diagHeads(logHead, logOldest, endSeq, trOldest)) {
        return httpSendError(req, HttpStatus::UNAVAILABLE, "busy");
    }

    httpd_resp_set_type(req, "text/plain; charset=utf-8");
    httpd_resp_set_hdr(req, "Content-Disposition", "attachment; filename=\"" PROJECT_SLUG "_can.log\"");  // version.h -> project_identity.h
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "X-Content-Type-Options", "nosniff");

    char* out = httpBuf();
    size_t fill = 0;
    const FwIdent& id = fwIdent();
    int w = snprintf(out, HTTP_BUF_SIZE, "# %.*s %.*s %s; time in seconds since the device started\n",
                     (int)strnlen(id.product, sizeof(id.product)), id.product,
                     (int)strnlen(id.version, sizeof(id.version)), id.version, fwModeName(id.mode));
    if (w > 0) fill = (size_t)w;

    // From this moment every error ends with the connection being dropped (the headers may already have gone out).
    uint32_t cursor = trOldest;
    // Longest line: "(4294967.295) can0 7FF#0011223344556677\n" = 41 characters; "# lost N frames\n" < 40.
    const size_t LINE_MAX_LEN = 48;
    while ((int32_t)(endSeq - cursor) > 0) {
        if (httpStopRequested()) return ESP_FAIL;
        uint32_t want = endSeq - cursor;
        if (want > HTTP_FRAME_BATCH) want = HTTP_FRAME_BATCH;
        uint32_t dropped = 0;
        bool ok = false;
        size_t n = diagReadFrames(cursor, s_frames, want, dropped, FrameTrace::NO_FILTER, ok);
        if (!ok) return ESP_FAIL;
        if (dropped > 0) {
            if (HTTP_BUF_SIZE - fill < LINE_MAX_LEN && !flushChunk(req, fill)) return ESP_FAIL;
            w = snprintf(out + fill, HTTP_BUF_SIZE - fill, "# lost %lu frames\n", (unsigned long)dropped);
            if (w > 0) fill += (size_t)w;
        }
        for (size_t i = 0; i < n; i++) {
            const TraceRecord& r = s_frames[i];
            if (HTTP_BUF_SIZE - fill < LINE_MAX_LEN && !flushChunk(req, fill)) return ESP_FAIL;
            if (mask && isVinFrameId(r.id)) {
                w = snprintf(out + fill, HTTP_BUF_SIZE - fill, "# masked\n");
            } else {
                char hex[17];
                uint8_t len = r.len <= 8 ? r.len : 8;
                static const char digits[] = "0123456789ABCDEF";
                for (uint8_t k = 0; k < len; k++) {
                    hex[2 * k] = digits[r.data[k] >> 4];
                    hex[2 * k + 1] = digits[r.data[k] & 0x0F];
                }
                hex[2 * len] = 0;
                w = snprintf(out + fill, HTTP_BUF_SIZE - fill, "(%lu.%03lu) can0 %03X#%s\n",
                             (unsigned long)(r.ms / 1000), (unsigned long)(r.ms % 1000), (unsigned)(r.id & 0x7FF), hex);
            }
            if (w > 0) fill += (size_t)w;
        }
        if (n < want) break;                // the ring has no more (should not happen before endSeq)
    }
    if (!flushChunk(req, fill)) return ESP_FAIL;
    // An empty chunk ends the response.
    return httpd_resp_send_chunk(req, nullptr, 0);
}

// Mutex for the whole sending (s_frames is shared with USB); USB gets 503 busy in the meantime.
static esp_err_t handleTraceLog(httpd_req_t* req) {
    esp_err_t ret = ESP_OK;
    if (!httpRequireAuth(req, ret, HttpAccess::READ)) return ret;
    if (s_apiLock == nullptr || xSemaphoreTake(s_apiLock, HTTP_API_LOCK_WAIT) != pdTRUE) {
        return httpSendError(req, HttpStatus::UNAVAILABLE, "busy");
    }
    esp_err_t e = traceLogLocked(req);
    xSemaphoreGive(s_apiLock);
    return e;
}

// ---------- POST /api/cmd ----------

// Whether the first word of the line is "wifi" (case-insensitive, after leading whitespace).
static bool startsWithWifi(const char* line) {
    while (*line == ' ') line++;
    const char* w = "wifi";
    for (int i = 0; i < 4; i++) {
        char c = line[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        if (c != w[i]) return false;
    }
    return line[4] == 0 || line[4] == ' ';
}

static esp_err_t sendQueued(httpd_req_t* req, const char* extraKey = nullptr, uint32_t extraVal = 0) {
    char b[64];
    JsonWriter j(b, sizeof(b));
    j.beginObject();
    j.key("queued"); j.boolean(true);
    if (extraKey != nullptr) {
        j.key(extraKey);
        j.unum(extraVal);
    }
    j.endObject();
    return httpSendJson(req, j);
}

// ApiIo version (HTTP and USB).
static esp_err_t sendQueuedIo(ApiIo& io, const char* extraKey = nullptr, uint32_t extraVal = 0) {
    char b[64];
    JsonWriter j(b, sizeof(b));
    j.beginObject();
    j.key("queued"); j.boolean(true);
    if (extraKey != nullptr) { j.key(extraKey); j.unum(extraVal); }
    j.endObject();
    return io.json(j);
}

// Form body in io.body / io.bodyLen (HTTP: httpReadForm, USB: the rest of the "api" line).
static esp_err_t apiCmd(ApiIo& io) {
    const char* body = io.body;
    size_t len = io.bodyLen;

    memset(&s_cmdReq, 0, sizeof(s_cmdReq));
    char* line = s_cmdReq.text;
    if (!webauth::formValue(body, len, "line", line, CON_LINE_MAX)) {
        return io.error(HttpStatus::BAD_REQUEST, "bad_request", "line");
    }
    size_t n = strlen(line);
    if (n == 0 || n > CON_LINE_MAX - 1) {
        return io.error(HttpStatus::BAD_REQUEST, "bad_request", "line");
    }
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)line[i];
        if (c < 32 || c > 126) return io.error(HttpStatus::BAD_REQUEST, "bad_request", "line");
    }
    // Wi-Fi commands contain passwords: USB only. The line reaches neither the queue nor the log.
    // "ota ..." (firmware update over the USB console, ota_usb.h): USB only as well; the panel has POST /api/ota.
    const char* first = line;
    while (*first == ' ') first++;
    // "restart" / "restart force": USB only too (console_cmds.cpp); the panel has POST /api/restart, which waits
    // for the ignition off.
    if (startsWithWifi(line) || usbota::isOtaLine(first) || cantx::parseRestart(line) != cantx::RestartCmd::NONE) {
        memset(&s_cmdReq, 0, sizeof(s_cmdReq));
        return io.error(HttpStatus::BAD_REQUEST, "bad_request", "usb_only");
    }
    // CAN transmission: arming ("cantx on|off") and the item mask ("vset on|off NN") from the panel only from
    // a client in the device's OWN network (address of the other side of the connection, not headers), never via
    // the home network, even with "wifi lan on" enabled. "cantx reset" and "set NN VV": USB only.
    // The main loop (console_cmds.cpp) checks the same again by the fromAp marker.
    const bool fromAp = io.peerIsAp();
    const cantx::Parsed txc = cantx::parse(line);
    if (cantx::changesState(txc.cmd)) {
        if (!cantx::allowed(txc.cmd, cantx::Source::PANEL_AP)) {
            memset(&s_cmdReq, 0, sizeof(s_cmdReq));
            return io.error(HttpStatus::BAD_REQUEST, "bad_request", "usb_only");
        }
        if (!fromAp) {
            memset(&s_cmdReq, 0, sizeof(s_cmdReq));
            conLogf("[www] refused: CAN transmit command from outside the device's own network");
            return io.error(HttpStatus::FORBIDDEN, "ap_only");
        }
    }
    s_cmdReq.fromAp = fromAp;
    s_cmdReq.kind = NetReqKind::CONSOLE_LINE;
    if (!diagPostRequest(s_cmdReq)) return io.error(HttpStatus::UNAVAILABLE, "busy");
    return sendQueuedIo(io);
}

// ---------- HTTP handlers: login, then the shared function under the mutex ----------

static esp_err_t handleHello(httpd_req_t* req) {
    HttpIo io(req);
    return runLocked(io, HTTP_API_LOCK_WAIT, apiHello);
}

// Read requests with login (READ).
static esp_err_t httpRead(httpd_req_t* req, esp_err_t (*fn)(ApiIo&)) {
    esp_err_t ret = ESP_OK;
    if (!httpRequireAuth(req, ret, HttpAccess::READ)) return ret;
    HttpIo io(req);
    return runLocked(io, HTTP_API_LOCK_WAIT, fn);
}
static esp_err_t handleStatus(httpd_req_t* req) { return httpRead(req, apiStatus); }
static esp_err_t handleLog(httpd_req_t* req) { return httpRead(req, apiLog); }
static esp_err_t handleFrames(httpd_req_t* req) { return httpRead(req, apiFrames); }
static esp_err_t handleTable(httpd_req_t* req) { return httpRead(req, apiTable); }
static esp_err_t handleKeymapGet(httpd_req_t* req) { return httpRead(req, apiKeymapGet); }

static esp_err_t handleCmd(httpd_req_t* req) {
    esp_err_t ret = ESP_OK;
    if (!httpRequireAuth(req, ret, HttpAccess::WRITE)) return ret;
    HttpIo io(req);
    if (!httpReadForm(req, io.body, io.bodyLen, ret)) return ret;
    return runLocked(io, HTTP_API_LOCK_WAIT, apiCmd);
}

// ---------- POST /api/keymap, POST /api/lang, GET/POST /api/settings (HTTP and USB) ----------
// Shared functions under s_apiLock: the request goes through s_cmdReq (not s_req, which the Wi-Fi-only handlers
// below use from the web task without the lock), s_keyCheck is used only under the lock.

// HTTP: login (WRITE), form body, then the shared function under the mutex.
static esp_err_t httpWrite(httpd_req_t* req, esp_err_t (*fn)(ApiIo&)) {
    esp_err_t ret = ESP_OK;
    if (!httpRequireAuth(req, ret, HttpAccess::WRITE)) return ret;
    HttpIo io(req);
    if (!httpReadForm(req, io.body, io.bodyLen, ret)) return ret;
    return runLocked(io, HTTP_API_LOCK_WAIT, fn);
}

static esp_err_t apiKeymapPost(ApiIo& io) {
    memset(&s_cmdReq, 0, sizeof(s_cmdReq));
    char v[4];
    if (webauth::formValue(io.body, io.bodyLen, "reset", v, sizeof(v)) && strcmp(v, "1") == 0) {
        s_cmdReq.kind = NetReqKind::RESET_KEYMAP;
    } else {
        // An empty value ("map=") is valid: a table without remaps. The NET_REQ_TEXT_MAX buffer also holds
        // 16 pairs with a semicolon at the end (96 characters).
        if (!webauth::formValue(io.body, io.bodyLen, "map", s_cmdReq.text, sizeof(s_cmdReq.text))) {
            return io.error(HttpStatus::BAD_REQUEST, "bad_request", "map");
        }
        // Trial parseMap on our own instance: an invalid table does not reach the queue.
        if (!s_keyCheck.parseMap(s_cmdReq.text, strlen(s_cmdReq.text))) {
            return io.error(HttpStatus::BAD_REQUEST, "bad_request", "map");
        }
        s_cmdReq.kind = NetReqKind::SET_KEYMAP;
    }
    if (!diagPostRequest(s_cmdReq)) return io.error(HttpStatus::UNAVAILABLE, "busy");
    return sendQueuedIo(io);
}
static esp_err_t handleKeymapPost(httpd_req_t* req) { return httpWrite(req, apiKeymapPost); }

// Panel language stored in the device. Body: lang=<code from the image's dictionaries> or lang= (forget).
static esp_err_t apiLang(ApiIo& io) {
    memset(&s_cmdReq, 0, sizeof(s_cmdReq));
    if (!webauth::formValue(io.body, io.bodyLen, "lang", s_cmdReq.text, SET_UI_LANG_CAP) ||
        (s_cmdReq.text[0] != 0 && !uilang::inList(s_cmdReq.text, netUiLangs()))) {
        return io.error(HttpStatus::BAD_REQUEST, "bad_request", "lang");
    }
    s_cmdReq.kind = NetReqKind::SET_LANG;
    if (!diagPostRequest(s_cmdReq)) return io.error(HttpStatus::UNAVAILABLE, "busy");
    return sendQueuedIo(io);
}
static esp_err_t handleLang(httpd_req_t* req) { return httpWrite(req, apiLang); }

// ---------- car and radio choice (panel "Car and radio"; src/profile_select.h) ----------
// What a profile gives, for the list ("signals"): names of the decode functions it has.
static void writeCarSignals(JsonWriter& j, const vehicle::CarProfile& c) {
    j.beginArray();
    if (c.decodeBody) j.str("reverse");
    if (c.decodeDoors) j.str("doors");
    if (c.decodeLights) j.str("lights");
    if (c.decodeSpeed) j.str("speed");
    if (c.decodeOutsideTemp) j.str("temp");
    if (c.keyCount || c.knobCount) j.str("keys");
    if (c.decodeParking) j.str("parking");
    if (c.decodeSteering) j.str("steering");
    j.endArray();
}

static void writeLive(JsonWriter& j, const char* name, bool have, uint32_t ms, uint32_t now) {
    j.key(name);
    if (!have) {
        j.null();
        return;
    }
    j.beginObject();
    j.key("age_ms"); j.unum(now - ms);
}

// GET /api/profile: this start's choice, the stored one, the lists of this image and the signal check.
static esp_err_t apiProfileGet(ApiIo& io) {
    esp_err_t ret = ESP_OK;
    if (!loadSnapshot(io, ret)) return ret;
    const StatusSnapshot& s = s_snap;
    const uint32_t now = millis();
    static char stored[profchoice::TEXT_MAX];
    profchoice::Choice sc;
    const bool haveStored = settingsGetProfile(stored, sizeof(stored)) && profchoice::parse(stored, sc);

    JsonWriter j(io.buf(), io.cap());
    j.beginObject();
    j.key("locked"); j.boolean(profileLocked());
    j.key("active");
    j.beginObject();
    j.key("car"); j.str(activeCar().id);
    j.key("radio"); j.str(activeRadio().id);
    j.key("bitrate"); j.unum(activeBitrate());
    j.endObject();
    j.key("stored");
    if (haveStored) {
        j.beginObject();
        j.key("car"); j.str(sc.car);
        j.key("radio"); j.str(sc.radio);
        j.key("bitrate"); j.unum(sc.bitrate);           // 0 = the profile's own speed
        j.endObject();
    } else {
        j.null();
    }
    // The stored choice differs from what runs now: a restart applies it (unless it falls back, see "fallback").
    const bool pending = haveStored && profileFallback() == ProfileFallback::NONE &&
                         (strcmp(sc.car, activeCar().id) != 0 || strcmp(sc.radio, activeRadio().id) != 0 ||
                          (sc.bitrate ? sc.bitrate : profileFindCar(sc.car) ? profileFindCar(sc.car)->canBitrate : 0) !=
                              activeBitrate());
    j.key("restart"); j.boolean(pending);
    j.key("fallback"); j.str(profileFallbackName(profileFallback()));
    j.key("cars");
    j.beginArray();
    for (size_t i = 0; i < profileCarCount(); i++) {
        const vehicle::CarProfile& c = profileCarAt(i);
        j.beginObject();
        j.key("id"); j.str(c.id);
        j.key("title"); j.str(c.title ? c.title : c.id);
        j.key("bitrate"); j.unum(c.canBitrate);
        j.key("bus"); j.str(c.bus ? c.bus : "");
        j.key("source"); j.str(c.source ? c.source : "");
        j.key("experimental"); j.boolean(c.experimental);
        j.key("signals"); writeCarSignals(j, c);
        j.endObject();
    }
    j.endArray();
    j.key("radios");
    j.beginArray();
    for (size_t i = 0; i < profileRadioCount(); i++) {
        const RadioProtocol& r = profileRadioAt(i);
        j.beginObject();
        j.key("id"); j.str(r.id);
        j.key("title"); j.str(r.title ? r.title : r.id);
        j.key("baud"); j.unum(r.uartBaud);
        j.key("experimental"); j.boolean(r.experimental);
        j.endObject();
    }
    j.endArray();
    j.key("bitrates");
    j.beginArray();
    for (size_t i = 0; i < profchoice::BITRATE_COUNT; i++) j.unum(profchoice::BITRATES[i]);
    j.endArray();
    // Signal check: last value of each signal of the ACTIVE profile and its age (null = never seen since start).
    const Decoder::LiveSignals& l = s.live;
    const uint32_t at = s.ms;                         // the values are as old as the snapshot plus their own age
    j.key("live");
    j.beginObject();
    writeLive(j, "reverse", l.haveReverse, l.reverseMs, at);
    if (l.haveReverse) { j.key("on"); j.boolean(l.reverse); j.endObject(); }
    writeLive(j, "doors", l.haveDoors, l.doorsMs, at);
    if (l.haveDoors) { j.key("open"); j.hexByte(l.doors); j.endObject(); }
    writeLive(j, "lights", l.haveLights, l.lightsMs, at);
    if (l.haveLights) { j.key("on"); j.boolean(l.lights); j.endObject(); }
    writeLive(j, "speed", l.haveSpeed, l.speedMs, at);
    if (l.haveSpeed) { j.key("kmh"); j.fixed(l.centiKmh / 100.0f, 2); j.endObject(); }
    writeLive(j, "temp", l.haveTemp, l.tempMs, at);
    if (l.haveTemp) { j.key("c"); j.fixed(l.halfDegC / 2.0f, 1); j.endObject(); }
    j.key("snapshot_age_ms"); j.unum(now - s.ms);
    j.endObject();
    j.endObject();
    return io.json(j);
}
static esp_err_t handleProfileGet(httpd_req_t* req) { return httpRead(req, apiProfileGet); }

// POST /api/profile: car=<id>&radio=<id>[&bitrate=<bit/s>] stores a choice, reset=1 forgets it (the build's own
// pair). Checked HERE against this image, then queued as the console line "profile set ..." / "profile default",
// which the main loop executes (the same checks again; refused while the car needs the device). Takes effect after
// a restart (POST /api/restart).
static esp_err_t apiProfilePost(ApiIo& io) {
    if (profileLocked()) return io.error(HttpStatus::BAD_REQUEST, "bad_request", "locked");
    char reset[4] = "";
    memset(&s_cmdReq, 0, sizeof(s_cmdReq));
    if (webauth::formValue(io.body, io.bodyLen, "reset", reset, sizeof(reset)) && strcmp(reset, "1") == 0) {
        snprintf(s_cmdReq.text, sizeof(s_cmdReq.text), "profile default");
    } else {
        profchoice::Choice c;
        char rate[12] = "";
        if (!webauth::formValue(io.body, io.bodyLen, "car", c.car, sizeof(c.car)) ||
            !profchoice::validId(c.car, strlen(c.car)))
            return io.error(HttpStatus::BAD_REQUEST, "bad_request", "car");
        if (!webauth::formValue(io.body, io.bodyLen, "radio", c.radio, sizeof(c.radio)) ||
            !profchoice::validId(c.radio, strlen(c.radio)))
            return io.error(HttpStatus::BAD_REQUEST, "bad_request", "radio");
        if (webauth::formValue(io.body, io.bodyLen, "bitrate", rate, sizeof(rate)) && rate[0] && strcmp(rate, "0") != 0) {
            uint32_t v = 0;
            for (const char* p = rate; *p; p++) {
                if (*p < '0' || *p > '9' || v > 100000000) return io.error(HttpStatus::BAD_REQUEST, "bad_request", "bitrate");
                v = v * 10 + (uint32_t)(*p - '0');
            }
            c.bitrate = v;
        }
        const char* bad = profileCheck(c);
        if (bad) return io.error(HttpStatus::BAD_REQUEST, "bad_request", bad);
        if (c.bitrate) snprintf(s_cmdReq.text, sizeof(s_cmdReq.text), "profile set %s %s %lu", c.car, c.radio,
                                (unsigned long)c.bitrate);
        else snprintf(s_cmdReq.text, sizeof(s_cmdReq.text), "profile set %s %s", c.car, c.radio);
    }
    s_cmdReq.kind = NetReqKind::CONSOLE_LINE;
    if (!diagPostRequest(s_cmdReq)) return io.error(HttpStatus::UNAVAILABLE, "busy");
    return sendQueuedIo(io);
}
static esp_err_t handleProfilePost(httpd_req_t* req) { return httpWrite(req, apiProfilePost); }


// Backup export.
static esp_err_t apiSettingsGet(ApiIo& io) {
    static backup::Values v;                     // under s_apiLock; ~110 bytes, not on the stack
    settingsExport(v);
    if ((v.present & backup::F_LANG) && !uilang::inList(v.lang, netUiLangs())) v.present &= (uint8_t)~backup::F_LANG;
    JsonWriter j(io.buf(), io.cap());
    backup::write(v, j);
    return io.json(j);                           // checks j.ok() (overflow = 500, a firmware bug)
}
static esp_err_t handleSettingsGet(httpd_req_t* req) { return httpRead(req, apiSettingsGet); }

// Backup import. Body: json=<object of lib/core/settings_backup.h>. Everything is checked HERE, before the queue:
// an import with one bad field changes nothing. "net" and "lan" are ignored (USB console only: they decide who
// can reach the device). The main loop writes the fields one by one (console_cmds.cpp).
static esp_err_t apiSettingsPost(ApiIo& io) {
    static char text[256];                       // longer than any export (TEXT_MAX), white space allowed
    static backup::Values v;
    if (!webauth::formValue(io.body, io.bodyLen, "json", text, sizeof(text))) {
        return io.error(HttpStatus::BAD_REQUEST, "bad_request", "json");
    }
    const backup::ParseError pe = backup::parse(text, strlen(text), v);
    if (pe != backup::ParseError::OK) return io.error(HttpStatus::BAD_REQUEST, "bad_request", backup::errorName(pe));
    const uint8_t given = (uint8_t)(v.present & (uint8_t)~v.isNull);
    if ((given & backup::F_LANG) && !uilang::inList(v.lang, netUiLangs())) {
        return io.error(HttpStatus::BAD_REQUEST, "bad_request", "lang");
    }
    // The device stores a volume only from AUDIO_VOLUME_MIN_SAVED (a stored "vol 0" would mute the sensors).
    if ((given & backup::F_VOL) && v.vol < AUDIO_VOLUME_MIN_SAVED) {
        return io.error(HttpStatus::BAD_REQUEST, "bad_request", "vol");
    }
    if ((given & backup::F_KEYS) && !s_keyCheck.parseMap(v.keys, strlen(v.keys))) {
        return io.error(HttpStatus::BAD_REQUEST, "bad_request", "keys");
    }
    memset(&s_cmdReq, 0, sizeof(s_cmdReq));
    s_cmdReq.kind = NetReqKind::IMPORT_SETTINGS;
    s_cmdReq.setPresent = (uint8_t)(v.present & (backup::F_LANG | backup::F_VOL | backup::F_KEYS));
    s_cmdReq.setNull = (uint8_t)(v.isNull & s_cmdReq.setPresent);
    s_cmdReq.setVol = v.vol;
    memcpy(s_cmdReq.text, v.keys, sizeof(v.keys));               // 96 <= NET_REQ_TEXT_MAX
    memcpy(s_cmdReq.text2, v.lang, sizeof(v.lang));              // 9 <= NET_REQ_TEXT2_MAX
    if (!diagPostRequest(s_cmdReq)) return io.error(HttpStatus::UNAVAILABLE, "busy");
    return sendQueuedIo(io);
}
static esp_err_t handleSettingsPost(httpd_req_t* req) { return httpWrite(req, apiSettingsPost); }

// ---------- POST /api/wifi ----------

static esp_err_t handleWifi(httpd_req_t* req) {
    esp_err_t ret = ESP_OK;
    if (!httpRequireAuth(req, ret, HttpAccess::WRITE)) return ret;
    const char* body = nullptr;
    size_t len = 0;
    if (!httpReadForm(req, body, len, ret)) return ret;

    memset(&s_req, 0, sizeof(s_req));
    char* ssid = s_req.text;
    char* pass = s_req.text2;
    if (!webauth::formValue(body, len, "ssid", ssid, SET_SSID_MAX + 1)) {
        return httpSendError(req, HttpStatus::BAD_REQUEST, "bad_request", "ssid");
    }
    if (ssid[0] == 0) {
        s_req.kind = NetReqKind::CLEAR_STA;     // empty name = forget the home network (password ignored)
    } else {
        for (const char* p = ssid; *p; p++) {
            if ((unsigned char)*p < 0x20) return httpSendError(req, HttpStatus::BAD_REQUEST, "bad_request", "ssid");
        }
        // Password mandatory, 8..63 printable characters or 64 hex digits: an open network cannot be saved.
        bool okPass = webauth::formValue(body, len, "pass", pass, NET_REQ_TEXT2_MAX);
        if (!okPass || !settingsStaAcceptable(ssid, pass)) {
            memset(&s_req, 0, sizeof(s_req));
            return httpSendError(req, HttpStatus::BAD_REQUEST, "bad_request", "pass");
        }
        s_req.kind = NetReqKind::SET_STA;
    }
    bool posted = diagPostRequest(s_req);
    memset(&s_req, 0, sizeof(s_req));            // the password does not stay in the web task buffer
    if (!posted) return httpSendError(req, HttpStatus::UNAVAILABLE, "busy");
    return sendQueued(req, "applyInMs", NET_APPLY_DELAY_MS);
}

// ---------- POST /api/password ----------

static esp_err_t handlePassword(httpd_req_t* req) {
    esp_err_t ret = ESP_OK;
    if (!httpRequireAuth(req, ret, HttpAccess::WRITE)) return ret;
    const char* body = nullptr;
    size_t len = 0;
    if (!httpReadForm(req, body, len, ret)) return ret;

    memset(&s_req, 0, sizeof(s_req));
    char oldPass[webauth::PASSWORD_MAX + 1];
    char cur[webauth::PASSWORD_MAX + 1];
    esp_err_t result;
    if (!webauth::formValue(body, len, "old", oldPass, sizeof(oldPass))) {
        result = httpSendError(req, HttpStatus::BAD_REQUEST, "bad_request", "old");
    } else if (!webauth::formValue(body, len, "new", s_req.text, sizeof(s_req.text))) {
        result = httpSendError(req, HttpStatus::BAD_REQUEST, "bad_request", "new");
    } else if (!settingsGetDevicePassword(cur, sizeof(cur))) {
        result = httpSendError(req, HttpStatus::UNAVAILABLE, "not_ready");
    } else if (!webauth::constantTimeEquals(oldPass, cur)) {
        // Does not count towards the login lockout: the request has already passed the login with the same password.
        result = httpSendError(req, HttpStatus::FORBIDDEN, "wrong_password");
    } else if (!webauth::passwordAcceptable(s_req.text)) {
        result = httpSendError(req, HttpStatus::BAD_REQUEST, "weak_password");
    } else {
        s_req.kind = NetReqKind::SET_PASSWORD;
        if (diagPostRequest(s_req)) {
            conLogf("[www] device password change requested from the panel");
            result = sendQueued(req, "applyInMs", NET_APPLY_DELAY_MS);
        } else {
            result = httpSendError(req, HttpStatus::UNAVAILABLE, "busy");
        }
    }
    // Passwords do not stay in the web task memory (zeroed through a volatile pointer).
    volatile char* p1 = oldPass;
    volatile char* p2 = cur;
    for (size_t i = 0; i < sizeof(oldPass); i++) { p1[i] = 0; p2[i] = 0; }
    memset(&s_req, 0, sizeof(s_req));
    return result;
}

// ---------- POST /api/restart ----------

// The rules shared by Wi-Fi and USB (lib/core/restart_rules.h) on the snapshot in s_snap (under the lock).
static restartrules::Decision restartDecide(bool haveSnap, bool peerAp, bool usb) {
    restartrules::Inputs in;
    in.haveSnapshot = haveSnap;
    in.peerAp = peerAp;
    in.usb = usb;
    // A restart before confirmation would roll back the new firmware; /api/ota/rollback is for that.
    in.runningPending = otaRunningState() == OtaImgState::PENDING;
    if (haveSnap) {
        in.carBusy = carNeedsDevice(s_snap);
        // A silent bus with the ACC still on = the frames just stopped, not a parked car. The ACC given before the
        // ignition ("earlyacc") does not count.
        in.parked = s_snap.ignitionOff || (!s_snap.busAlive && !(s_snap.acc && !s_snap.pre));
        in.motion = s_snap.motion;
        // Transmit arming saved but not active yet: this restart would activate it. Like "cantx on" only from the
        // device's own network, because from the home network it could not be undone ("cantx off" is refused there too).
        const TxState txs = (TxState)s_snap.canTxState;
        in.armsTx = s_snap.canTxArmNext && (txs == TxState::NOT_BUILT || txs == TxState::DISARMED);
    }
    return restartrules::decide(in);
}

// Schedules the restart. false = one is already scheduled, or a rollback / upload to the other slot is in progress.
// The claim stays until the restart: during this time no upload or rollback will start.
static bool restartClaim() {
    if (!otaTryClaim()) return false;
    if (otaScheduleRestart(RestartReason::USER, OTA_RESTART_DELAY_MS)) return true;
    otaRelease();
    return false;
}

static esp_err_t handleRestart(httpd_req_t* req) {
    esp_err_t ret = ESP_OK;
    if (!httpRequireAuth(req, ret, HttpAccess::WRITE)) return ret;
    // The body, if any, is skipped. When it is too long or too slow, the connection is
    // closed after the response.
    bool keepConn = true;
    if (req->content_len > 0) {
        keepConn = req->content_len <= HTTP_FORM_DRAIN_MAX &&
                   httpDiscardBody(req, req->content_len, millis() + HTTP_DRAIN_DEADLINE_MS);
    }
    esp_err_t e;
    // s_snap is shared with USB: read it under the lock, the response is sent after releasing it.
    HttpIo io(req);
    bool locked = s_apiLock != nullptr && xSemaphoreTake(s_apiLock, HTTP_API_LOCK_WAIT) == pdTRUE;
    bool haveSnap = locked && loadSnapshot(io, ret);
    const restartrules::Decision d = restartDecide(haveSnap, io.peerIsAp(), false);
    if (locked) xSemaphoreGive(s_apiLock);
    if (!locked) {
        e = httpSendError(req, HttpStatus::UNAVAILABLE, "busy");
    } else if (!haveSnap) {
        e = ret;
    } else if (d.code != 0) {
        if (d.code == 403) conLogf("[www] refused: a restart that arms CAN transmit, from outside the device's own network");
        e = httpSendError(req, otaHttpStatus(d.code), d.err, d.detail);
    } else if (!restartClaim()) {
        e = httpSendError(req, HttpStatus::CONFLICT, "restart_pending");
    } else {
        conLogf("[www] restart requested from the panel");
        e = sendQueued(req, "restartInMs", OTA_RESTART_DELAY_MS);
    }
    return (keepConn && e == ESP_OK) ? ESP_OK : ESP_FAIL;
}

// ---------- registration ----------

bool apiRegisterRoutes(httpd_handle_t server) {
    apiLockInit();          // normally already created by apiUsbBegin() in setup()
    return httpRegister(server, "/api/hello", HTTP_GET, handleHello) &&
           httpRegister(server, "/api/status", HTTP_GET, handleStatus) &&
           httpRegister(server, "/api/log", HTTP_GET, handleLog) &&
           httpRegister(server, "/api/frames", HTTP_GET, handleFrames) &&
           httpRegister(server, "/api/table", HTTP_GET, handleTable) &&
           httpRegister(server, "/api/keymap", HTTP_GET, handleKeymapGet) &&
           httpRegister(server, "/api/settings", HTTP_GET, handleSettingsGet) &&
           httpRegister(server, "/api/profile", HTTP_GET, handleProfileGet) &&
           httpRegister(server, "/api/trace.log", HTTP_GET, handleTraceLog) &&
           httpRegister(server, "/api/canarchive.log", HTTP_GET, archiveHandle) &&
           httpRegister(server, "/api/watch", HTTP_GET, watchHandle) &&
           httpRegister(server, "/api/cmd", HTTP_POST, handleCmd) &&
           httpRegister(server, "/api/keymap", HTTP_POST, handleKeymapPost) &&
           httpRegister(server, "/api/lang", HTTP_POST, handleLang) &&
           httpRegister(server, "/api/settings", HTTP_POST, handleSettingsPost) &&
           httpRegister(server, "/api/profile", HTTP_POST, handleProfilePost) &&
           httpRegister(server, "/api/wifi", HTTP_POST, handleWifi) &&
           httpRegister(server, "/api/password", HTTP_POST, handlePassword) &&
           httpRegister(server, "/api/restart", HTTP_POST, handleRestart);
}

// ---------- panel over USB: command "api" (api_usb.h) ----------
// Runs in the main loop: builds the response with the same function as HTTP into its own buffer s_usbOut
// and sends it as "#api" lines, a few per loop pass.

// Like the panel from the device's own network (AP): the USB cable is a device in the car, like a tablet on the
// device's network. CAN transmit commands from /api/cmd go through the same checks as from the AP panel
// (cantx::allowed PANEL_AP, then the main loop with the source PANEL_AP), not the USB console permissions.
static const bool API_USB_AS_AP = true;
static const size_t API_USB_LINE_B64 = apiline::LINE_B64;  // 160 base64 characters per line (120 B of content)
static const size_t API_USB_CAR_ROOM = tablet::CAR2_LINE_MAX + 200;   // 200 = "#car" buffer in console_cmds.cpp
static_assert(API_USB_LINE_B64 + 32 + API_USB_CAR_ROOM <= USB_TX_BUFFER, "an api line would never fit");
static const uint8_t API_USB_LINES_PER_POLL = 4;            // lines per loop pass (short, without waiting)
static const uint32_t API_USB_STALL_MS = 10000;             // nobody reading: drop the response after 10 s
static const uint32_t API_USB_TRACE_MAX = 350;              // trace.log over USB: the last 350 frames

static char s_usbOut[HTTP_BUF_SIZE];                        // response content (main loop only)
static size_t s_usbLen = 0;
static uint16_t s_usbId = 0, s_usbCode = 0, s_usbPart = 0, s_usbParts = 0;
static bool s_usbPending = false;
static uint32_t s_usbProgressMs = 0;

static uint16_t httpCode(HttpStatus st) {
    switch (st) {
        case HttpStatus::OK: return 200;
        case HttpStatus::BAD_REQUEST: return 400;
        case HttpStatus::UNAUTHORIZED: return 401;
        case HttpStatus::FORBIDDEN: return 403;
        case HttpStatus::CONFLICT: return 409;
        case HttpStatus::LENGTH_REQUIRED: return 411;
        case HttpStatus::TOO_LARGE: return 413;
        case HttpStatus::TOO_MANY: return 429;
        case HttpStatus::UNAVAILABLE: return 503;
        default: return 500;
    }
}

// USB input / output: parameters from the part after '?', response into s_usbOut.
class UsbIo : public ApiIo {
public:
    const char* query = "";
    size_t queryLen = 0;
    HttpStatus status = HttpStatus::OK;
    size_t outLen = 0;
    // Whether the field 'key' is in the parameters (start or after '&', then '=' or the end of the field).
    bool present(const char* key) const {
        size_t kl = strlen(key);
        size_t i = 0;
        while (i < queryLen) {
            size_t e = i;
            while (e < queryLen && query[e] != '&') e++;
            if (e - i >= kl && strncmp(query + i, key, kl) == 0 && (e - i == kl || query[i + kl] == '=')) return true;
            i = e + 1;
        }
        return false;
    }
    bool queryValue(const char* k, char* o, size_t c) override {
        if (c > 0) o[0] = 0;
        return webauth::formValue(query, queryLen, k, o, c);
    }
    // Like httpQueryU32: decimal digits only, up to 0xFFFFFFFF.
    bool queryU32(const char* k, uint32_t& out, bool& p) override {
        p = present(k);
        char v[12];
        if (!p || !queryValue(k, v, sizeof(v)) || v[0] == 0) return false;
        uint64_t acc = 0;
        for (size_t i = 0; v[i]; i++) {
            if (v[i] < '0' || v[i] > '9') return false;
            acc = acc * 10 + (uint64_t)(v[i] - '0');
            if (acc > 0xFFFFFFFFull) return false;
        }
        out = (uint32_t)acc;
        return true;
    }
    bool peerIsAp() override { return API_USB_AS_AP; }
    char* buf() override { return s_usbOut; }
    size_t cap() override { return sizeof(s_usbOut); }
    esp_err_t json(const JsonWriter& j, HttpStatus st) override {
        if (!j.ok()) return error(HttpStatus::INTERNAL, "overflow", nullptr);
        if (j.c_str() != s_usbOut) memcpy(s_usbOut, j.c_str(), j.length());   // small buffer (sendQueuedIo)
        status = st;
        outLen = j.length();
        return ESP_OK;
    }
    esp_err_t error(HttpStatus st, const char* code, const char* detail) override {
        char b[160];
        JsonWriter j(b, sizeof(b));
        j.beginObject();
        j.key("error"); j.str(code);
        if (detail != nullptr) { j.key("detail"); j.str(detail); }
        j.endObject();
        memcpy(s_usbOut, j.c_str(), j.length());
        status = st;
        outLen = j.length();
        return ESP_OK;
    }
};
static UsbIo s_usbIo;

// trace.log over USB: header and the last API_USB_TRACE_MAX frames (text as over HTTP).
static esp_err_t apiTraceUsb(ApiIo& io) {
    char v[4];
    bool mask = !(io.queryValue("mask", v, sizeof(v)) && strcmp(v, "0") == 0);
    uint32_t logHead = 0, logOldest = 0, endSeq = 0, trOldest = 0;
    if (!diagHeads(logHead, logOldest, endSeq, trOldest)) return io.error(HttpStatus::UNAVAILABLE, "busy");
    char* out = io.buf();
    const size_t cap = io.cap();
    const FwIdent& id = fwIdent();
    int w = snprintf(out, cap, "# %.*s %.*s %s; time in seconds since the device started; last %lu frames\n",
                     (int)strnlen(id.product, sizeof(id.product)), id.product,
                     (int)strnlen(id.version, sizeof(id.version)), id.version, fwModeName(id.mode),
                     (unsigned long)API_USB_TRACE_MAX);
    size_t fill = w > 0 ? (size_t)w : 0;
    uint32_t cursor = trOldest;
    if ((int32_t)(endSeq - cursor) > (int32_t)API_USB_TRACE_MAX) cursor = endSeq - API_USB_TRACE_MAX;
    const size_t LINE_MAX_LEN = 48;
    while ((int32_t)(endSeq - cursor) > 0 && cap - fill > LINE_MAX_LEN) {
        uint32_t want = endSeq - cursor;
        if (want > HTTP_FRAME_BATCH) want = HTTP_FRAME_BATCH;
        uint32_t dropped = 0;
        bool ok = false;
        size_t n = diagReadFrames(cursor, s_frames, want, dropped, FrameTrace::NO_FILTER, ok);
        if (!ok) break;
        for (size_t i = 0; i < n && cap - fill > LINE_MAX_LEN; i++) {
            const TraceRecord& r = s_frames[i];
            if (mask && isVinFrameId(r.id)) {
                w = snprintf(out + fill, cap - fill, "# masked\n");
            } else {
                char hex[17];
                uint8_t len = r.len <= 8 ? r.len : 8;
                static const char digits[] = "0123456789ABCDEF";
                for (uint8_t k = 0; k < len; k++) {
                    hex[2 * k] = digits[r.data[k] >> 4];
                    hex[2 * k + 1] = digits[r.data[k] & 0x0F];
                }
                hex[2 * len] = 0;
                w = snprintf(out + fill, cap - fill, "(%lu.%03lu) can0 %03X#%s\n", (unsigned long)(r.ms / 1000),
                             (unsigned long)(r.ms % 1000), (unsigned)(r.id & 0x7FF), hex);
            }
            if (w > 0) fill += (size_t)w;
        }
        if (n < want) break;
    }
    UsbIo& u = static_cast<UsbIo&>(io);
    u.status = HttpStatus::OK;
    u.outLen = fill;
    return ESP_OK;
}

// Short response right away (request error, or the previous response is still being sent).
static void usbReplyNow(uint16_t id, uint16_t code, const char* errCode) {
    char line[128];
    if (apiline::formatError(id, code, errCode, line, sizeof(line)) == 0) return;
    conUsbPrintln(line);       // line and CR LF
}

// GET /api/ota/status over USB: the same JSON as over Wi-Fi (ota.cpp, otaStatusJson), but without scanning the
// other slot in the main loop (otaGetStatusQuick: the copy from the last scan by the web task). Read only.
static esp_err_t apiOtaStatusUsb(ApiIo& io) {
    OtaStatus st;
    otaGetStatusQuick(st);
    diagGetStatus(s_snap);                   // lock taken: the previous snapshot stays, better than "not busy"
    const bool carBusy = carNeedsDevice(s_snap);
    JsonWriter j(io.buf(), io.cap());
    otaStatusJson(j, st, carBusy, s_snap.motion == restartrules::Motion::MOVING);
    return io.json(j);
}

// POST /api/ota/rollback over USB: the same decision as over Wi-Fi (ota.cpp, otaRollbackDecide), with the state
// from otaGetStatusQuick (the other slot scanned by the main loop in steps; until then 503 busy, ask again).
// Consents force=1 / mode=1 from the query, as over Wi-Fi. USB counts as the device's own network (peerIsAp).
static esp_err_t apiOtaRollbackUsb(ApiIo& io) {
    const bool have = diagGetStatus(s_snap);
    const bool carBusy = have && carNeedsDevice(s_snap);
    uint32_t v = 0;
    bool present = false;
    const bool force = io.queryU32("force", v, present) && present && v == 1;
    v = 0;
    present = false;
    const bool modeOk = io.queryU32("mode", v, present) && present && v == 1;
    OtaStatus st;
    otaGetStatusQuick(st);
    const rollback::Decision d = otaRollbackDecide(st, have, carBusy, force, modeOk, io.peerIsAp());
    if (d.code != 0) return io.error(otaHttpStatus(d.code), d.err);
    const char* err = otaQueueRollback(d.modeMark, "panel over USB");
    if (err != nullptr) return io.error(strcmp(err, "busy") == 0 ? HttpStatus::UNAVAILABLE : HttpStatus::CONFLICT, err);
    JsonWriter j(io.buf(), io.cap());
    otaRollbackQueuedJson(j);
    return io.json(j);
}

// POST /api/restart over USB (body "from=app", checked by apiline::parse): the Wi-Fi rules, and only while the car stands.
static esp_err_t apiRestartUsb(ApiIo& io) {
    const restartrules::Decision d = restartDecide(diagGetStatus(s_snap), io.peerIsAp(), true);
    if (d.code != 0) return io.error(otaHttpStatus(d.code), d.err, d.detail);
    if (!restartClaim()) return io.error(HttpStatus::CONFLICT, "restart_pending");
    conLogf("[api] restart requested by the tablet app over USB");
    return sendQueuedIo(io, "restartInMs", OTA_RESTART_DELAY_MS);
}

void apiUsbBegin() { apiLockInit(); }

void apiUsbRequest(const char* line, bool tooLong) {
    apiLockInit();
    // Line parsing and the list of allowed paths: lib/core/api_line (test_host/api_line.cpp).
    apiline::Request rq;
    if (!apiline::parse(line, tooLong, s_usbPending, rq)) { usbReplyNow(rq.id, rq.errCode, rq.err); return; }
    const uint16_t id = rq.id;
    const char* path = rq.path;
    const size_t routeLen = rq.routeLen;
    UsbIo& io = s_usbIo;
    io.query = rq.query;
    io.queryLen = rq.queryLen;
    io.body = rq.body;
    io.bodyLen = rq.bodyLen;
    io.status = HttpStatus::OK;
    io.outLen = 0;

    esp_err_t (*fn)(ApiIo&) = nullptr;
    switch (rq.route) {
        case apiline::Route::HELLO: fn = apiHello; break;
        case apiline::Route::STATUS: fn = apiStatus; break;
        case apiline::Route::LOG: fn = apiLog; break;
        case apiline::Route::FRAMES: fn = apiFrames; break;
        case apiline::Route::TABLE: fn = apiTable; break;
        case apiline::Route::KEYMAP: fn = apiKeymapGet; break;
        case apiline::Route::TRACE: fn = apiTraceUsb; break;
        case apiline::Route::CMD: fn = apiCmd; break;
        case apiline::Route::KEYMAP_SET: fn = apiKeymapPost; break;
        case apiline::Route::LANG: fn = apiLang; break;
        case apiline::Route::SETTINGS: fn = apiSettingsGet; break;
        case apiline::Route::SETTINGS_SET: fn = apiSettingsPost; break;
        case apiline::Route::OTA_STATUS: fn = apiOtaStatusUsb; break;
        case apiline::Route::OTA_ROLLBACK: fn = apiOtaRollbackUsb; break;
        case apiline::Route::PROFILE: fn = apiProfileGet; break;
        case apiline::Route::PROFILE_SET: fn = apiProfilePost; break;
        case apiline::Route::RESTART: fn = apiRestartUsb; break;
        default: break;
    }
    // parse() rejects Route::NONE (403); this is only a safeguard.
    if (fn == nullptr) { usbReplyNow(id, 403, "usb_forbidden"); return; }

    const uint32_t t0 = micros();
    runLocked(io, 0, fn);
    const uint32_t took = micros() - t0;
    if (took > 5000) conLogf("[api] usb %.*s: %lu us", (int)routeLen, path, (unsigned long)took);

    s_usbId = id;
    s_usbCode = httpCode(io.status);
    s_usbLen = io.outLen;
    s_usbPart = 0;
    s_usbParts = apiline::partCount(s_usbLen);
    s_usbPending = true;
    s_usbProgressMs = millis();
}

void apiUsbPoll(uint32_t now) {
    if (!s_usbPending) return;
    for (uint8_t k = 0; k < API_USB_LINES_PER_POLL; k++) {
        // A whole line or nothing: the port has a 0 ms timeout, an incomplete line would be lost.
        // Room for one "#car2" and one "#car" line is left free, so a long reply does not push them out.
        if (Serial.availableForWrite() < (int)(API_USB_LINE_B64 + 32 + API_USB_CAR_ROOM)) break;
        char line[API_USB_LINE_B64 + 40];
        if (apiline::formatPart(s_usbId, s_usbCode, s_usbPart, s_usbParts, (const uint8_t*)s_usbOut, s_usbLen, line,
                                sizeof(line)) == 0) { s_usbPending = false; return; }
        conUsbPrintln(line);
        s_usbPart++;
        s_usbProgressMs = now;
        if (s_usbPart >= s_usbParts) { s_usbPending = false; return; }
    }
    // Nobody reads the port: do not hold the buffer forever.
    // Signed: s_usbProgressMs from millis() in apiUsbRequest may be later than 'now' from the start of the pass.
    if ((int32_t)(now - s_usbProgressMs) > (int32_t)API_USB_STALL_MS) s_usbPending = false;
}

#endif  // NET_ENABLED
