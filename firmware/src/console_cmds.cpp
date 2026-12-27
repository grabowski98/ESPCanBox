// Console commands (description in console_cmds.h). Code cut out of main.cpp (17.11.2026) without changing
// the line contents: the USB port format is read by tools.
#include "console_cmds.h"

#include <Arduino.h>

#include "app_state.h"
#include "audio_out.h"
#include "can_bus.h"
#include "candump.h"
#include "config.h"
#include "console.h"
#include "line_assembler.h"
#include "loop_policy.h"
#include "net/archive.h"      // "archive": CAN archive and its copy on flash (stubs without network)
#include "net/net.h"
#include "outputs.h"
#include "radio_uart.h"
#include "settings.h"
#include "settings_backup.h"
#include "sleep_ctrl.h"
#include "ui_lang.h"
#include "version.h"
#include "console_args.h"
#include "tablet_lines.h"
#include "supply_min.h"
#include "vbat_cal.h"
#include "beep_tone.h"
#include "fw_variant.h"
#include "parking_beeper.h"
#include "profile_choice.h"
#include "profile_select.h"
#include "net/api_usb.h"
#include "net/ota_usb.h"
#include "net/http_watch.h"   // GET /api/watch: the same lines over Wi-Fi (stubs without network)
#include "usb_ota.h"
#if CAN_TX_MODE == CAN_TX_SETTINGS
#include "can_tx/can_tx_port.h"
#endif

static const bool DECODER_MODE = (WORK_MODE == MODE_DECODER);

#if HAS_VBAT_DIVIDER
// Lowest supply since the start for "stat" (lib/core/supply_min.h): a cranking dip lasts under a second, so
// "stat" typed afterwards still shows it. One ADC reading every SupplyMin::SAMPLE_MS (tens of us).
static SupplyMin s_supplyMin;
static uint32_t s_supplyMs = 0;
#endif

void cmdPollSupply(uint32_t now) {
#if HAS_VBAT_DIVIDER
    if ((uint32_t)(now - s_supplyMs) < SupplyMin::SAMPLE_MS) return;
    s_supplyMs = now;
    s_supplyMin.sample(batteryVolts(), NET_VBAT_VALID_MIN_V);
#else
    (void)now;
#endif
}

float cmdSupplyVolts(uint32_t now) {
#if HAS_VBAT_DIVIDER
    if (s_supplyMin.haveMean() && (uint32_t)(now - s_supplyMs) <= 500) return s_supplyMin.mean();
    return batteryVolts();
#else
    (void)now;
    return 0.0f;
#endif
}

bool cmdSupplyMean(float& volts) {
#if HAS_VBAT_DIVIDER
    volts = s_supplyMin.mean();
    return s_supplyMin.haveMean();
#else
    volts = 0.0f;
    return false;
#endif
}

static void printStat(uint32_t now) {
    CanStats s = canStats();
    conPrintf("[stat] mode=%s can=%s audio=%s radio=%s\n", DECODER_MODE ? "DECODER" : "alongside the box",
              app.canOk ? "ok" : "FAIL", app.audioOk ? "ok" : "FAIL", app.radioOk ? "ok" : "FAIL");
    conPrintf("[stat] rx=%lu lost=%lu errors=%lu bus=%s volume=%u%%",
              (unsigned long)s.received, (unsigned long)s.missed, (unsigned long)s.busErrors,
              decoder.busAlive(now) ? "active" : "quiet", audioVolume());
#if HAS_VBAT_DIVIDER
    // Measurement point from the board header: behind diode D1 on proto_v1 (approx. 0.8 V below the battery),
    // at the input on v2. Below NET_VBAT_VALID_MIN_V it is divider noise when powered from USB, not a voltage:
    // the same threshold as in the panel (field batteryV = null).
    // With a "vcal" calibration the shown value is the battery: "supply=14.70V (calibrated, rail 13.90V)".
    float vbat = cmdSupplyVolts(now);
    const int16_t cal = settingsVcalMv();
    if (vbat >= NET_VBAT_VALID_MIN_V && cal != 0)
        conPrintf(" supply=%.2fV (calibrated, rail %.2fV)", vbatcal::apply(vbat, cal, NET_VBAT_VALID_MIN_V), vbat);
    else if (vbat >= NET_VBAT_VALID_MIN_V)
        conPrintf(" supply=%.2fV (%s)", vbat, BOARD_VBAT_AFTER_DIODE ? "after the diode" : "at the input");
    else conPrintf(" supply=no 12V (%.2fV)", vbat);
    // Lowest value since the start (mean of 200 ms, calibrated like supply), at the end of the line: older tools
    // keep working.
    if (s_supplyMin.have()) conPrintf(" min=%.2fV", vbatcal::apply(s_supplyMin.min(), cal, NET_VBAT_VALID_MIN_V));
#endif
    // overrun = frames lost in the CAN controller itself (during a flash write), dropped = 29-bit and remote frames
    // (only 11-bit data frames are used). At the very end of the line: older tools keep working.
    conPrintf(" overrun=%lu dropped=%lu", (unsigned long)s.overrun, (unsigned long)s.dropped);
    conPrintln();
    const PowerOutputs& po = decoder.power();
    conPrintf("[stat] ignition=%u (0x%02X) acc=%u reverse=%u lights=%u\n", po.ignition, decoder.ignitionRaw(),
              po.acc, po.reverse, po.illumination);
    char park[160];                // "[park] ..." line with the state from the last 0E1 frame
    decoder.formatParking(park, sizeof(park));
    conPrintf("%s", park);
    // CAN transmit gate: in the program without transmission always "can-tx=none" and zeros.
    decoder.formatCanTx(park, sizeof(park));
    conPrintf("%s", park);
    // Overnight record (RTC memory): wake-ups, parking sensors state changes while asleep, 1A9 presses / releases.
    decoder.formatParkDiag(park, sizeof(park));
    conPrintf("%s", park);
    // Console switches (each toggled by its own command, valid until a restart): so that "stat" shows
    // why the console is busy or quiet.
    conPrintf("[stat] switches: dump=%u rxlog=%u keys=%u doorswap=%u\n", app.dumpCan, radioUartLog(),
              decoder.keyLog(), decoder.doorSwap());
}

// ---------- lines for the tablet app over USB (lib/core/tablet_lines.h) ----------
// USB only (conUsbPrintf): frequent polling must not flood the panel log. Read only: nothing is transmitted.

// One "#car" line (the app polls "car" about twice a second, or turns on "car watch").
static int formatCarLine(char* out, size_t cap, uint32_t now) {
    const PowerOutputs& po = decoder.power();
    tablet::CarLine c;
    c.ign = po.ignition;
    c.acc = po.acc;
    c.rev = po.reverse;
    c.pre = po.pre;
    c.ill = po.illumination;
    c.doorsKnown = decoder.doorsKnown();
    c.doors = decoder.doorState().open;           // vehicle::DOOR_* bits, the same mask as in the panel
#if HAS_VBAT_DIVIDER
    // Below NET_VBAT_VALID_MIN_V it is divider noise when powered from USB: "-" (the panel shows null).
    const float v = cmdSupplyVolts(now);
    c.haveVbat = v >= NET_VBAT_VALID_MIN_V;
    c.vbat = vbatcal::apply(v, settingsVcalMv(), NET_VBAT_VALID_MIN_V);   // battery voltage when "vcal" was done
#endif
    if (decoder.frame0F6Fresh(now) && decoder.haveTempByte()) {
        c.haveTemp = true;
        c.tempC = decoder.tempRaw() / 2.0f - 40.0f;
    }
    if (decoder.beeper().frameFresh(now)) {
        const vehicle::ParkingState& p = decoder.beeper().last();
        c.havePark = true;
        c.park[0] = p.rearLeft;
        c.park[1] = p.rearCenter;
        c.park[2] = p.rearRight;
        c.park[3] = p.frontLeft;
        c.park[4] = p.frontCenter;
        c.park[5] = p.frontRight;
    }
    // s260 = the last vehicle settings frame 260 from the BSI (not checked for age, as in 1.0.0).
    const RawFrame& f260 = decoder.car().f260;
    if (f260.seen) {
        c.s260 = f260.d;
        c.s260Len = f260.len;
    }
    return tablet::formatCarLine(c, out, cap);
}

// "#car2": raw frames for the tablet app (trip computer, climate control, sensors state from the BSI, button
// LEDs, Stop and Start, rear window heating, stored speeds, speeds 0B6: stopped / moving). A field is "-" when the frame never came or is
// older than 3 s. The "#car" format is unchanged.
static const uint32_t CAR2_FRESH_MS = 3000;
static void car2Field(const RawFrame& r, uint32_t now, char* out, size_t cap) {
    tablet::hexField(r.d, r.len, fresh(r, now, CAR2_FRESH_MS), out, cap);
}

static int formatCar2Line(char* out, size_t cap, uint32_t now) {
    const CarState& c = decoder.car();
    // In the order of tablet::CAR2_NAMES: t0 t1 t2 air p126 l227 e3E1 h2AD v1E8 v2A7 v267 v0B6.
    const RawFrame* frames[tablet::CAR2_FIELDS] = {&c.f221, &c.f2A1, &c.f261, &c.f350, &c.f126, &c.f227,
                                                   &c.f3E1, &c.f2AD, &c.f1E8, &c.f2A7, &c.f267, &c.f0B6};
    char vals[tablet::CAR2_FIELDS][20];
    const char* v[tablet::CAR2_FIELDS];
    for (size_t i = 0; i < tablet::CAR2_FIELDS; i++) {
        car2Field(*frames[i], now, vals[i], sizeof(vals[i]));
        v[i] = vals[i];
    }
    return tablet::formatCar2Line(v, out, cap);
}

static void printCarLine(uint32_t now) {
    char line[200];
    if (formatCarLine(line, sizeof(line), now) > 0) conUsbLine(line, strlen(line));
}

// "car watch": the device itself sends a "#car" line after every change (checked every 50 ms; a reverse
// change at once, for the rear camera app) and every 2 s as a sign of life, "#car2" every 1 s, "#steer" while
// reverse is engaged and "#key" for every key event. Turned on by the tablet app after connecting; turned off by a
// restart. USB only, not in the panel log.
// One producer, two consumers: the same lines, byte for byte, go to USB (after "car watch") and to the
// Wi-Fi stream GET /api/watch (net/http_watch.h, while a client is connected). The producer runs when either
// consumer is active; each line goes only to the active consumers. Neither waits: USB has a 0 ms timeout,
// the Wi-Fi ring drops a line when full.
static bool s_carWatch = false;
static bool s_carWatchSeen = false;
static uint32_t s_carWatchMs = 0;               // last "car watch" line from USB (the app repeats it every 2 s)
static char s_carLast[200];
static uint32_t s_carSentMs = 0;
static bool s_carUsbMissed = false;             // the last "#car" did not fit on USB: repeated at the next check, USB only
static tablet::CarWatchState s_carWatchState;   // last check / "#car2" times, reverse at the last check
static tablet::SteerState s_steer;              // last "#steer" line (only while reverse is engaged)
static bool s_steerUsbMissed = false;           // the last "#steer" did not go to USB: the current one follows "#car"
static uint32_t s_watchGenSeen = 0;             // last Wi-Fi watch client served with its first lines

// USB: a whole line or nothing (conUsbLine). false = the line did not go to USB although it should have.
// Nothing is queued while the host does not read (app closed, tablet still connected): the lines would come out old.
// The current "#car" follows as soon as it reads again (s_carUsbMissed), "#key" events of that time are dropped.
static bool s_usbReads = true;
static bool watchEmit(const char* line, int len, bool usb, bool wifi) {
    if (len <= 0) return true;
    const bool usbOk = !usb || (s_usbReads && conUsbLine(line, strlen(line)));
    if (wifi) watchPushLine(line, strlen(line));   // strlen: a truncated snprintf result is not the length
    return usbOk;
}

// "#steer" for the rear camera lines, after the "#car" part of the pass (decision: tablet::steerDue). On USB it waits
// while the current "#car" has not got through, so the app never sees the angle before rev=1. checked = this pass
// also checked "#car" (every 50 ms): only then a missed line is tried again.
static void pollSteer(uint32_t now, const tablet::WatchRoute& route, bool checked) {
    const uint8_t rev = decoder.power().reverse;
    const bool known = decoder.steeringFresh(now, tablet::STEER_FRESH_MS);
    const int16_t value = decoder.steeringRaw();
    const bool due = tablet::steerDue(now, rev, known, value, s_steer);
    if (!rev || !route.usb) s_steerUsbMissed = false;
    if (!rev) return;
    const bool usb = route.usb && (due || (s_steerUsbMissed && checked));
    const bool wifi = route.firstLines || (due && route.wifiPeriodic);
    if (!usb && !wifi) return;
    char l[16];
    const int n = tablet::formatSteerLine(known, value, l, sizeof(l));
    const bool ok = watchEmit(l, n, usb && !s_carUsbMissed, wifi);
    if (usb) s_steerUsbMissed = s_carUsbMissed || !ok;
}

bool cmdAppOnUsb(uint32_t now) { return s_usbReads && appLinkRecent(s_carWatchSeen, s_carWatchMs, now); }

static void pollCarLines(uint32_t now, const tablet::WatchRoute& route, bool sendCar2);

void cmdPollCarWatch(uint32_t now) {
    if (s_carWatch) s_usbReads = conUsbHostReads(now);
    // Where the lines of this pass go (decision: tablet::watchRoute, host test test_host/tablet_lines.cpp).
    const tablet::WatchRoute route = tablet::watchRoute(s_carWatch, watchActive(), watchGen(), s_watchGenSeen);
    // Car keys: every event as its own line "#key code state" (XP key code before the swap for the radio,
    // state 1 pressed, 2 held, 0 released). Events lost when the history overflows are skipped. While no
    // consumer is active the cursor follows the history, so old events are not replayed later.
    static uint32_t keyNext = decoder.keySeq();
    if (!route.run) {
        keyNext = decoder.keySeq();
        s_steer.on = false;            // the next consumer gets "#steer" right after its first "#car"
        return;
    }
    while (keyNext < decoder.keySeq()) {
        xp::KeyEvent e;
        char k[16];
        if (decoder.keyAt(keyNext, e)) {
            watchEmit(k, tablet::formatKeyLine(e.code, e.state, k, sizeof(k)), route.usb, route.wifiKeys);
        }
        keyNext++;
    }
    // New Wi-Fi watch client: the current "#car" and "#car2" lines to it at once (not repeated on USB).
    if (route.firstLines) {
        char c[200];   // the size of s_carLast
        const int cn = formatCarLine(c, sizeof(c), now);
        watchEmit(c, cn, false, true);
        if (route.seedCarLast && cn > 0) {   // USB off: the next "#car" check does not repeat this line
            strcpy(s_carLast, c);
            s_carSentMs = now;
        }
        char l[tablet::CAR2_LINE_MAX];   // "#car2" line up to 263 bytes
        watchEmit(l, formatCar2Line(l, sizeof(l), now), false, true);
    }
    // The same reverse value that formatCarLine prints (no extra filtering): a change is checked at once.
    // "#car2" every 1 s (trip computer, climate control), never in the pass of a reverse change, so the
    // "#car" line goes first (decision: tablet::carWatchStep, host test test_host/tablet_lines.cpp).
    const tablet::CarWatchStep step = tablet::carWatchStep(now, decoder.power().reverse, s_carWatchState);
    if (step.checkCar) pollCarLines(now, route, step.sendCar2);
    pollSteer(now, route, step.checkCar);
}

// The "#car2" and "#car" part of one pass.
static void pollCarLines(uint32_t now, const tablet::WatchRoute& route, bool sendCar2) {
    if (sendCar2) {
        char l2[tablet::CAR2_LINE_MAX];   // "#car2" line up to 263 bytes
        watchEmit(l2, formatCar2Line(l2, sizeof(l2), now), route.usb, route.wifiPeriodic);
    }
    char line[200];
    const int n = formatCarLine(line, sizeof(line), now);
    if (n <= 0) return;
    if (strcmp(line, s_carLast) == 0 && now - s_carSentMs < 2000) {
        if (s_carUsbMissed) s_carUsbMissed = !watchEmit(line, n, route.usb, false);
        return;
    }
    strcpy(s_carLast, line);
    s_carSentMs = now;
    s_carUsbMissed = !watchEmit(line, n, route.usb, route.wifiPeriodic);
}

static void printRadio() {
    const RadioInfo& r = decoder.link().info();
    const xp::ParserStats& p = radioUartParserStats();
    RadioUartStats u = radioUartStats();
    // "bad length" (LEN byte above the frame buffer) and "length mismatch" (the malformed C5 frame of the radio, which
    // no longer counts as a bad checksum plus three garbage bytes) at the end of the line: tools reading the older
    // fields keep working.
    conPrintf("[radio] transmit=%s received frames=%lu acks=%lu bad checksum=%lu truncated=%lu garbage=%lu bad length=%lu "
              "length mismatch=%lu\n",
              radioUartTxEnabled() ? "YES" : "no", (unsigned long)p.frames, (unsigned long)p.acks,
              (unsigned long)p.badChecksum, (unsigned long)p.timeouts, (unsigned long)p.strayBytes,
              (unsigned long)p.badLength, (unsigned long)p.lengthMismatch);
    conPrintf("[radio] sent frames=%lu held back=%lu lost in queue=%lu lost keys=%lu\n",
              (unsigned long)u.framesSent, (unsigned long)u.framesSuppressed,
              (unsigned long)decoder.link().txDropped(), (unsigned long)decoder.keys().dropped());
    // Supervision counters: frames dropped because the radio has no ACC (usually buttons and sensors with
    // the radio off), and status frames skipped for lack of space (should be 0).
    conPrintf("[radio] dropped without ACC=%lu no slot for a state frame=%lu too long to frame=%lu\n",
              (unsigned long)decoder.link().txGated(), (unsigned long)decoder.link().slotsFull(),
              (unsigned long)decoder.radioTxTooLong());
    if (!r.everHeard) {
        conPrintln("[radio] the radio has not spoken yet");
        return;
    }
    conPrintf("[radio] on=%u volume=%u%s", r.radioOn, r.volume, r.muted ? " (muted)" : "");
    if (r.haveTime) conPrintf(" time=20%02u-%02u-%02u %02u:%02u", r.year, r.month, r.day, r.hour, r.minute);
    conPrintf(" source=%02X %02X\n", r.source[0], r.source[1]);
    conPrintf("[radio] settings: %lu (last no. %u = %u), climate: %lu (last no. %u = %u), unknown: %lu\n",
              (unsigned long)r.settingCount, r.lastSettingId, r.lastSettingValue,
              (unsigned long)r.airCount, r.lastAirId, r.lastAirValue, (unsigned long)r.unknownCount);
}

static void printVersion() {
    const FwIdent& id = fwIdent();
    char env[40];          // variant at the end of the line (additive): the environment / release file name
    fwvariant::name(id.mode == 1, id.net == 1, id.canTx, id.variant, env, sizeof(env));
    conPrintf("[ver] %s %s %s, built %s tx=%s net=%s env=%s\n", id.product, id.version, fwModeName(id.mode), id.build,
              id.canTx ? "built" : "none", id.net ? "yes" : "no", env);
}

static void printKeyMap() {
    bool any = false;
    for (uint8_t i = 0; i < xp::KeyCustomizer::MAP_SIZE; i++) {
        const xp::KeyCustomizer::Entry& e = decoder.keyMap().entry(i);
        if (e.used) {
            conPrintf("[key] swap %02X -> %02X\n", e.from, e.to);
            any = true;
        }
    }
    if (!any) conPrintln("[key] swap table empty");
}

// Writes to flash memory (NVS) stop CAN reception for a few ms. When the car needs the device
// (reverse, active sensors), a write from the USB console is deferred: the change takes effect immediately in
// RAM, and goes to flash when that state ends (cmdPollDeferredSaves). Decision: lib/core/loop_policy.h.
// From the web panel such commands are rejected entirely at that time (as before, cmdHandleLine).
static SaveDeferral saves;
static uint8_t pendingVolume = 0;      // volume waiting to be saved (valid with SaveDeferral::VOLUME)

// Saving the remap table to the settings in canonical form (serializeMap), not the raw text.
// Write to flash memory: only on explicit command (stops CAN reception for a few ms).
static bool writeKeyMap() {
    char buf[xp::KeyCustomizer::MAP_TEXT_MAX];
    return decoder.keyMap().serializeMap(buf, sizeof(buf)) && settingsSetKeyMap(buf) == SetResult::OK;
}

// carBusy = true only for USB commands at a time when the car needs the device.
static void saveKeyMap(bool carBusy) {
    if (!saves.request(SaveDeferral::KEYMAP_SAVE, carBusy)) {
        conPrintln("[key] table write deferred until reverse is off and the sensors are idle (works now, stored then)");
        return;
    }
    if (!writeKeyMap()) conPrintln("[key] table write FAILED (works until a restart)");
}

static void clearKeyMap(bool carBusy) {
    if (!saves.request(SaveDeferral::KEYMAP_CLEAR, carBusy)) {
        conPrintln("[key] table write deferred until reverse is off and the sensors are idle (works now, stored then)");
        return;
    }
    if (settingsClearKeyMap() != SetResult::OK) conPrintln("[key] table write FAILED (works until a restart)");
}

// Transmitting on CAN: disarming ("cantx off") takes effect immediately in RAM; when the car
// needs the device, only the write to flash memory waits (like the other settings writes). Other writes
// (arming, item mask) are then rejected entirely.
static bool txClearPending = false;

// Deferred erasing of the CAN transmit arming ("cantx off" while reversing / sensors active).
static void pollTxClear(uint32_t now) {
    if (!txClearPending || decoder.carBusy(now)) return;
    txClearPending = false;
    conPrintf("[cantx] deferred disarm write: %s\n",
              settingsClearCanTxTag() == SetResult::OK ? "done" : "FAILED");
}

// Deferred writes: at most one per loop pass and only when the car does not need the device.
void cmdPollDeferredSaves(uint32_t now) {
    if (saves.pending() == 0) {
        pollTxClear(now);          // at most one write per loop pass
        return;
    }
    uint8_t what = saves.takeDue(decoder.carBusy(now));
    if (what == SaveDeferral::VOLUME) {
        bool ok = settingsSetVolume(pendingVolume) == SetResult::OK;
        conPrintf("[audio] deferred volume write %u%%: %s\n", pendingVolume, ok ? "done" : "FAILED");
    } else if (what == SaveDeferral::KEYMAP_SAVE) {
        conPrintf("[key] deferred table write: %s\n", writeKeyMap() ? "done" : "FAILED");
    } else if (what == SaveDeferral::KEYMAP_CLEAR) {
        conPrintf("[key] deferred table write: %s\n",
                  settingsClearKeyMap() == SetResult::OK ? "done" : "FAILED");
    }
}

// ---------- panel language and settings backup ----------
// Both write flash memory: never while the car needs the device (from USB the command is refused, from the
// panel the request waits in the queue, net.h) and never inside the CAN transmitter window (main.cpp does not
// call the console or the request queue while the window is open). Equal values write nothing (settings.cpp).

static void printLang() {
    const char* list = netUiLangs();
    if (list[0] == 0) {
        conPrintln("[lang] no web panel in this build");
        return;
    }
    char code[SET_UI_LANG_CAP];
    const bool stored = settingsGetUiLang(code, sizeof(code));
    if (stored && uilang::inList(code, list))
        conPrintf("[lang] panel language=%s (stored in the device); available: %s\n", code, list);
    else if (stored)
        conPrintf("[lang] panel language=en (stored %s is not in this image); available: %s\n", code, list);
    else
        conPrintf("[lang] panel language=en (default, nothing stored); available: %s\n", list);
}

// "lang" = show, "lang CODE" = store, "lang default" = forget (English).
// "earlyacc": show; "earlyacc app": the tablet app says that it knows "#car pre=1" (radio awake, ignition not on yet);
// "earlyacc on" is accepted only after that (since the start), because an app that does not know the field takes ACC for
// the ignition. "on force" = there is no tablet app. "off" always works, at once.
static bool s_appKnowsPre = false;
static void cmdEarlyAcc(const char* arg, bool carBusy, uint32_t now) {
    const bool force = strcmp(arg, "on force") == 0;
    const bool on = force || strcmp(arg, "on") == 0;
    if (strcmp(arg, "app") == 0) {
        s_appKnowsPre = true;
    } else if (on || strcmp(arg, "off") == 0) {
        if (on && !decoder.earlyAccPossible()) {
            conPrintln("[earlyacc] refused: needs decoder mode and a car profile that knows the central locking");
            return;
        }
        if (on && !force && !s_appKnowsPre) {
            conPrintln("[earlyacc] refused: the tablet app has not said that it knows this state (update the app). "
                       "Without a tablet app: earlyacc on force");
            return;
        }
        if (on && carBusy) {
            conPrintln("[earlyacc] skipped: the car needs the device (reverse / sensors), try again shortly");
            return;
        }
        // "off" while reversing works at once and is stored too: a short write is less bad than ACC coming back.
        decoder.setEarlyAcc(on);
        if (settingsSetEarlyAcc(on) != SetResult::OK) {
            decoder.setEarlyAcc(on ? settingsEarlyAcc() : false);
            conPrintln("[earlyacc] settings write failed, the stored value stays");
        }
    } else if (arg[0] != 0) {
        conPrintln("[earlyacc] usage: earlyacc | earlyacc on | earlyacc off | earlyacc app; nothing changed");
        return;
    }
    static const char* const LOCK[] = {"unknown", "open", "locked"};
    const earlyacc::EarlyAcc& e = decoder.earlyAcc();
    conPrintf("[earlyacc] on=%u possible=%u app=%u armed=%u lock=%s active=%u left=%lus start>=%.1fV end<%.1fV\n",
              decoder.earlyAccOn(), decoder.earlyAccPossible(), s_appKnowsPre, e.armed(), LOCK[e.lock()], e.active(),
              (unsigned long)((e.leftMs(now) + 999) / 1000), EARLY_ACC_START_V, NET_MIN_RAIL_V);
}

// "vcal": show; "vcal <volts>": the meter reading at the battery terminals, now; "vcal reset": forget.
// The offset is the meter minus the mean of 16 readings of the rail (one reading is noisy). Measure with the
// engine running or stopped and the same load as later; the diode drop changes a little with current.
// "tone" / "tone 800" / "tone default": beep tone of the sensors and "test" (lib/core/beep_tone.h).
static void cmdTone(const char* arg, bool carBusy) {
    const uint16_t carHz = BeeperConfig().freqFrontHz;
    if (*arg == 0) {
        const uint16_t hz = settingsToneHz();
        if (hz == 0) conPrintf("[audio] tone=%uHz (car default)\n", carHz);
        else conPrintf("[audio] tone=%uHz (set; car default %uHz)\n", hz, carHz);
        return;
    }
    if (carBusy) {       // a flash write stops CAN reception for a moment
        conPrintln("[audio] tone skipped: the car needs the device (reverse / sensors), try again shortly");
        return;
    }
    uint16_t hz = 0;
    if (strcmp(arg, "default") != 0 && !beeptone::parseHz(arg, hz)) {
        conPrintf("[audio] usage: tone %u-%u (Hz) | tone default; tone unchanged\n", beeptone::MIN_HZ, beeptone::MAX_HZ);
        return;
    }
    if (settingsSetToneHz(hz) != SetResult::OK) {
        conPrintln("[audio] tone write failed, nothing changed");
        return;
    }
    if (hz == 0) conPrintf("[audio] tone=%uHz (car default)\n", carHz);
    else conPrintf("[audio] tone=%uHz\n", hz);
}

static void cmdVcal(const char* arg, bool carBusy) {
#if HAS_VBAT_DIVIDER
    const float rail = batteryVolts();
    if (*arg == 0) {
        const int16_t cal = settingsVcalMv();
        if (cal == 0) conPrintf("[vcal] not calibrated; rail %.2fV. Set: vcal <meter volts at the battery>\n", rail);
        else conPrintf("[vcal] offset %+dmV; rail %.2fV, shown %.2fV\n", cal, rail,
                       vbatcal::apply(rail, cal, NET_VBAT_VALID_MIN_V));
        return;
    }
    if (carBusy) {       // a flash write stops CAN reception for a moment
        conPrintln("[vcal] skipped: the car needs the device (reverse / sensors), try again shortly");
        return;
    }
    int16_t mv = 0;
    if (strcmp(arg, "reset") != 0) {
        float meter = 0;
        if (!vbatcal::parseVolts(arg, meter)) {
            conPrintln("[vcal] usage: vcal 14.70 (meter at the battery, 6-20 V) | vcal reset");
            return;
        }
        float sum = 0;
        for (int i = 0; i < 16; i++) sum += batteryVolts();
        const float mean = sum / 16;
        if (!vbatcal::offsetFrom(mean, meter, NET_VBAT_VALID_MIN_V, mv)) {
            conPrintf("[vcal] refused: rail %.2fV, meter %.2fV; needs 12 V on the board and an offset of %d..%d mV\n",
                      mean, meter, vbatcal::OFS_MIN_MV, vbatcal::OFS_MAX_MV);
            return;
        }
    }
    if (settingsSetVcalMv(mv) != SetResult::OK) {
        conPrintln("[vcal] settings write failed, nothing changed");
        return;
    }
    if (mv == 0) conPrintln("[vcal] calibration removed");
    else conPrintf("[vcal] stored offset %+dmV\n", mv);
#else
    (void)arg;
    (void)carBusy;
    conPrintln("[vcal] this board has no supply divider");
#endif
}

static void cmdLang(const char* arg, bool carBusy) {
    const char* list = netUiLangs();
    if (*arg == 0 || list[0] == 0) {
        printLang();
        return;
    }
    if (carBusy) {
        conPrintln("[lang] skipped: the car needs the device (reverse / sensors), try again shortly");
        return;
    }
    SetResult r;
    if (strcmp(arg, "default") == 0) {
        r = settingsClearUiLang();
    } else if (!uilang::inList(arg, list)) {
        conPrintf("[lang] unknown language; available: %s | default\n", list);
        return;
    } else {
        r = settingsSetUiLang(arg);
    }
    if (r != SetResult::OK) conPrintln("[lang] settings write failed, nothing changed");
    else printLang();
}

// "profile": this start's car profile, radio protocol and bus speed, the stored choice and the lists.
static void printProfile() {
    static char stored[profchoice::TEXT_MAX];
    const bool have = settingsGetProfile(stored, sizeof(stored));
    conPrintf("[profile] now car=%s radio=%s bus=%lukbit/s%s; stored=%s\n", activeCar().id, activeRadio().id,
              (unsigned long)(activeBitrate() / 1000), activeCar().experimental ? " (experimental)" : "",
              have ? stored : "none");
    if (profileFallback() != ProfileFallback::NONE) conPrintf("[profile] stored choice not used: %s\n",
                                                             profileFallbackName(profileFallback()));
    if (profileLocked()) {
        conPrintln("[profile] this build transmits on CAN: car and radio are fixed (no choice)");
        return;
    }
    // Lists in lines of at most ~200 characters (panel log line).
    char line[200];
    size_t n = (size_t)snprintf(line, sizeof(line), "[profile] cars:");
    for (size_t i = 0; i < profileCarCount(); i++) {
        const char* id = profileCarAt(i).id;
        if (n + strlen(id) + 2 >= sizeof(line)) {
            conPrintf("%s\n", line);
            n = (size_t)snprintf(line, sizeof(line), "[profile] cars:");
        }
        n += (size_t)snprintf(line + n, sizeof(line) - n, " %s", id);
    }
    conPrintf("%s\n", line);
    n = (size_t)snprintf(line, sizeof(line), "[profile] radios:");
    for (size_t i = 0; i < profileRadioCount(); i++)
        n += (size_t)snprintf(line + n, sizeof(line) - n, " %s", profileRadioAt(i).id);
    conPrintf("%s; bus speeds: 50000 100000 125000 250000 500000 1000000 or default\n", line);
}

// "profile" = show; "profile set CAR RADIO [BITRATE]" = store (takes effect after a restart);
// "profile default" = forget (the build's own pair). A flash write: not while the car needs the device.
static void cmdProfile(const char* arg, bool carBusy) {
    if (*arg == 0) {
        printProfile();
        return;
    }
    if (carBusy) {
        conPrintln("[profile] skipped: the car needs the device (reverse / sensors), try again shortly");
        return;
    }
    if (profileLocked()) {
        conPrintln("[profile] refused: this build transmits on CAN, car and radio are fixed");
        return;
    }
    SetResult r;
    if (strcmp(arg, "default") == 0) {
        r = settingsClearProfile();
    } else {
        // "set CAR RADIO [BITRATE]" -> "CAR/RADIO[/BITRATE]"
        char car[profchoice::ID_MAX] = "", radio[profchoice::ID_MAX] = "";
        unsigned long bitrate = 0;
        char extra = 0;
        const int got = sscanf(arg, "set %23s %23s %lu %c", car, radio, &bitrate, &extra);
        profchoice::Choice c;
        char text[profchoice::TEXT_MAX];
        bool ok = (got == 2 || got == 3) && strlen(car) < sizeof(c.car) && strlen(radio) < sizeof(c.radio);
        if (ok) {
            memcpy(c.car, car, sizeof(c.car));
            memcpy(c.radio, radio, sizeof(c.radio));
            c.bitrate = (uint32_t)bitrate;
            ok = profchoice::format(c, text, sizeof(text)) > 0;
        }
        if (!ok) {
            conPrintln("[profile] usage: profile | profile set CAR RADIO [BITRATE] | profile default; nothing changed");
            return;
        }
        const char* bad = profileCheck(c);
        if (bad) {
            conPrintf("[profile] refused: unknown %s (see \"profile\"); nothing changed\n", bad);
            return;
        }
        r = settingsSetProfile(text);
    }
    if (r != SetResult::OK) {
        conPrintln("[profile] settings write failed, nothing changed");
        return;
    }
    printProfile();
    conPrintln("[profile] stored; takes effect after a restart");
}

static void printSettings() {
    static backup::Values v;       // static, not on the loop stack
    static char text[backup::TEXT_MAX];
    settingsExport(v);
    if ((v.present & backup::F_LANG) && !uilang::inList(v.lang, netUiLangs())) v.present &= (uint8_t)~backup::F_LANG;
    if (backup::format(v, text, sizeof(text))) conPrintf("[settings] %s\n", text);
    else conPrintln("[settings] export failed");
}

// Checks the values an import would write (the same rules as the single commands). nullptr = all fine,
// otherwise the name of the first bad field. Nothing is written.
static const char* importProblem(const backup::Values& v) {
    const uint8_t given = (uint8_t)(v.present & (uint8_t)~v.isNull);
    if ((given & backup::F_LANG) && !uilang::inList(v.lang, netUiLangs())) return "lang";
    // Stored only from AUDIO_VOLUME_MIN_SAVED: a backup must not mute the sensor beeping permanently.
    if ((given & backup::F_VOL) && v.vol < AUDIO_VOLUME_MIN_SAVED) return "vol";
    if ((given & backup::F_KEYS) && !settingsKeyMapAcceptable(v.keys)) return "keys";
    return nullptr;
}

static const char* resultWord(SetResult r) { return r == SetResult::OK ? "ok" : "FAILED"; }

// Writes the checked values one by one; a failed write leaves the others done (reported per field).
// net / lan are never imported: they decide who can reach the device (USB commands wifi on|off, wifi lan on|off).
static void applyImport(const backup::Values& v) {
    const char* langRes = "-";
    const char* volRes = "-";
    const char* keysRes = "-";
    if (v.present & backup::F_LANG)
        langRes = resultWord((v.isNull & backup::F_LANG) ? settingsClearUiLang() : settingsSetUiLang(v.lang));
    if (v.present & backup::F_VOL) {
        if (v.isNull & backup::F_VOL) {
            audioSetVolume((uint8_t)AUDIO_VOLUME_DEFAULT);
            volRes = resultWord(settingsClearVolume());
        } else {
            audioSetVolume(v.vol);                       // audio_out applies AUDIO_VOLUME_MAX
            volRes = resultWord(settingsSetVolume(audioVolume()));
        }
    }
    if (v.present & backup::F_KEYS) {
        if (v.isNull & backup::F_KEYS) {
            decoder.keyMap().resetMap();
            keysRes = resultWord(settingsClearKeyMap());
        } else if (decoder.keyMap().parseMap(v.keys, strlen(v.keys))) {
            keysRes = writeKeyMap() ? "ok" : "FAILED";
        } else {
            keysRes = "FAILED";                          // checked before; should not happen
        }
    }
    conPrintf("[settings] import: lang=%s vol=%s keys=%s\n", langRes, volRes, keysRes);
    if (v.present & (backup::F_NET | backup::F_LAN))
        conPrintln("[settings] net and lan are not imported: USB commands wifi on|off and wifi lan on|off");
}

// "settings import {...}" from the console (USB or panel line).
static void cmdImport(const char* json, bool carBusy) {
    static backup::Values v;
    const backup::ParseError pe = backup::parse(json, strlen(json), v);
    if (pe != backup::ParseError::OK) {
        conPrintf("[settings] import refused (%s), nothing changed\n", backup::errorName(pe));
        return;
    }
    const char* bad = importProblem(v);
    if (bad != nullptr) {
        conPrintf("[settings] import refused (bad %s), nothing changed\n", bad);
        return;
    }
    if (carBusy) {
        conPrintln("[settings] skipped: the car needs the device (reverse / sensors), try again shortly");
        return;
    }
    applyImport(v);
}

// ---------- transmitting on CAN: state, arming, item mask ----------
bool cmdSavesPending() { return saves.pending() != 0 || txClearPending; }

static void printCanTx() {
#if CAN_TX_MODE == CAN_TX_SETTINGS
    conPrintf("[cantx] built=1 armed=%u after_restart=%u controller=%s mask=0x%08lX\n", app.txArmed,
              app.txArmNext, canListenOnly() ? "listen" : "NORMAL", (unsigned long)decoder.settingsMask());
    static char row[200];          // static, not on the loop stack
    decoder.formatCanTxStatus(row, sizeof(row));
    conPrintf("%s", row);
    const CanAlertInfo& ai = canAlertInfo();
    // "no ack=" is the TX_FAILED alert count: every failed transmission (bit error too, e.g. JP2 open on v2), not only
    // a missing ACK. The label stays: the line format is an API for tools (docs/en/reference/console.md).
    conPrintf("[cantx] controller: bus errors=%lu arbitration=%lu no ack=%lu bus-off=%lu recoveries=%lu "
              "window counter=%lu\n",
              (unsigned long)ai.busErrorAlerts, (unsigned long)ai.arbLost, (unsigned long)ai.txFailed,
              (unsigned long)ai.busOff, (unsigned long)ai.recovered, (unsigned long)canTxPortHwTimeouts());
#else
    conPrintln("[cantx] built=0: no CAN transmit in this build (CAN listen only)");
#endif
}

static void handleTxCommand(const cantx::Parsed& c, uint32_t now, cantx::Source src) {
    if (c.cmd == cantx::Cmd::BAD) {
        conPrintln("[cantx] bad syntax. Commands: cantx | cantx on | cantx off | cantx reset | vset on NN | vset off NN | set NN VV");
        return;
    }
    if (c.cmd == cantx::Cmd::STATUS) {
        printCanTx();
        return;
    }
#if CAN_TX_MODE != CAN_TX_SETTINGS
    (void)now;
    (void)src;
    conPrintln("[cantx] REFUSED: this program cannot transmit on CAN");
#else
    if (!cantx::allowed(c.cmd, src)) {
        // Commands allowed from the panel only on the device's own network; the rest only from USB.
        if (cantx::allowed(c.cmd, cantx::Source::PANEL_AP))
            conPrintln("[cantx] REFUSED: from the panel only through the device's own network (not the home network)");
        else
            conPrintln("[cantx] REFUSED: this command is USB only");
        return;
    }
    const bool busy = decoder.carBusy(now);
    switch (c.cmd) {
        case cantx::Cmd::ARM_ON:
            if (busy) {
                conPrintln("[cantx] skipped: the car needs the device (reverse / sensors), try again shortly");
                break;
            }
            txClearPending = false;
            if (settingsSetCanTxTag(fwIdent().build) != SetResult::OK) {
                conPrintln("[cantx] arm write FAILED, nothing changed");
                break;
            }
            app.txArmNext = true;
            conPrintf("[cantx] arming stored. Takes effect AFTER A RESTART of the device (now armed=%u). "
                      "Flashing another program disarms.\n", app.txArmed);
            conPrintln("[cantx] restart: panel (CAN transmission card or System tab; refused while reversing or with "
                       "sensors active, waits for the ignition off), or a wake-up from sleep");
            break;
        case cantx::Cmd::ARM_OFF:
            decoder.setCanTxArmed(false);          // immediately: the gate refuses, the transmitter is closed
            app.txArmed = false;
            {
                // Disarming is ALWAYS saved immediately, also while reversing / sensors active: a short write
                // is a lesser evil than arming coming back after a reset (review 18.11.2026).
                txClearPending = false;
                // A failed write leaves the arming stored: armNext keeps saying so, and the panel restart from the
                // home network stays refused (api_handlers.cpp handleRestart).
                const bool cleared = settingsClearCanTxTag() == SetResult::OK;
                if (cleared) app.txArmNext = false;
                conPrintf("[cantx] DISARMED immediately%s\n", cleared ? "" : "; flash write FAILED (it may come back after a restart)");
            }
            if (!canListenOnly()) conPrintln("[cantx] until a restart the controller stays in NORMAL mode with the transmitter closed");
            break;
        case cantx::Cmd::RESET: {
            const bool tecFault = decoder.canTxStats().fault == TxFault::TEC;
            decoder.canTxClearFault();
            conPrintln("[cantx] latch cleared");
            // The counter belongs to the controller: with no frame sent it cannot go down.
            if (tecFault)
                conPrintf("[cantx] the transmit error counter is still %u (limit %u): the next frame locks the gate again, "
                          "only a restart clears it\n", decoder.canTxStats().tec, (unsigned)CanTxGate::TEC_LATCH);
            printCanTx();
            break;
        }
        case cantx::Cmd::MASK_ON:
        case cantx::Cmd::MASK_OFF: {
            uint32_t mask = 0;
            const bool on = c.cmd == cantx::Cmd::MASK_ON;
            const vset::MaskResult r = vset::maskChange(decoder.settingsMask(), c.id, on, mask);
            if (r == vset::MaskResult::UNKNOWN_ID) {
                conPrintf("[vset] item %02X is not in the table\n", c.id);
                break;
            }
            if (r == vset::MaskResult::NOT_SENDABLE) {
                conPrintf("[vset] item %02X cannot be enabled: fixed refusal in the program (no measurement or no frame)\n", c.id);
                break;
            }
            if (busy) {
                conPrintln("[vset] skipped: the car needs the device (reverse / sensors), try again shortly");
                break;
            }
            if (settingsSetVsetMask(mask) != SetResult::OK) {
                conPrintln("[vset] mask write FAILED, nothing changed");
                break;
            }
            decoder.setSettingsMask(mask);
            const vset::SettingDef* d = vset::find(c.id);
            conPrintf("[vset] item %02X (%s) %s, mask=0x%08lX\n", c.id, d ? d->name : "?", on ? "ENABLED" : "disabled",
                      (unsigned long)mask);
            break;
        }
        case cantx::Cmd::SET:
            // The same path as the radio command 80 NN VV (the same refusals, the same gate).
            conPrintf("[vset] command set %02X %02X (like radio command 80 %02X %02X)\n", c.id, c.value, c.id, c.value);
            decoder.requestSetting(c.id, c.value, now);
            break;
        default:
            break;
    }
#endif
}

// src = where the line came from: USB console or web panel (from the device's own network / via the home network).
void cmdHandleLine(char* line, uint32_t now, cantx::Source src) {
    const bool fromUsb = src == cantx::Source::USB;
    // "wifi ..." commands first: "wifi sta AB#..." must not be taken for a frame.
    if (netConsoleCommand(line, fromUsb, now)) return;
    // Firmware update over USB ("ota begin|data|end|abort|status", net/ota_usb.h): USB console only. The panel has
    // its own update over Wi-Fi (System tab); /api/cmd refuses these lines before they reach the queue.
    if (usbota::isOtaLine(line)) {
        if (!fromUsb) conPrintln("[ota] USB console only; the panel updates over Wi-Fi in the System tab");
        else otaUsbLine(line, now, restartrules::uploadHold(decoder.carBusy(now), decoder.motion(now)), cmdSavesPending());
        return;
    }
    // Transmitting on CAN: cantx, cantx on|off|reset, vset on|off NN, set NN VV. A bare "vset" goes below.
    const cantx::Parsed txc = cantx::parse(line);
    if (txc.cmd != cantx::Cmd::NONE) {
        handleTxCommand(txc, now, src);
        return;
    }
    CanFrame f;
    if (parseCandumpLine(line, f)) {          // frame pasted by hand
        handleFrame(f, now, fromUsb, fromUsb);   // pasted: never satisfies a transmit condition
        return;
    }
    // From the panel, when the car needs the device (reverse, sensors): no test beeping (it would drown out
    // the sensors) and no writes to flash memory (CAN reception stops then). From USB as before, immediately.
    // "map FROM TO": both codes parsed once, strictly (conargs), and the same result is used by the
    // "car busy" filter below and by the command itself: "map 9B 1FF" must neither pass the filter nor be saved.
    uint8_t from = 0, to = 0;
    const bool mapCmd = strncmp(line, "map ", 4) == 0 && strcmp(line, "map reset") != 0;
    bool mapSet = mapCmd && conargs::parseHexPair(line + 4, from, to);
    bool mapReset = strcmp(line, "map reset") == 0;     // also a flash write (table removal)
    const bool settingsWrite = strncmp(line, "lang ", 5) == 0 || strncmp(line, "settings import ", 16) == 0;
    if (!fromUsb && decoder.carBusy(now) &&
        (strcmp(line, "test") == 0 || strncmp(line, "vol ", 4) == 0 || mapSet || mapReset || settingsWrite)) {
        conPrintln("[www] skipped: the car needs the device (reverse or sensors active), try again when parked");
        return;
    }
    // From USB the command takes effect immediately, but the flash write waits until the car no longer needs
    // the device. From the panel carBusy is already false at this point (above), so the write goes immediately.
    const bool deferSave = fromUsb && decoder.carBusy(now);
    if (strcmp(line, "stat") == 0) {
        printStat(now);
    } else if (strcmp(line, "sleeplog") == 0) {
        sleepLogPrint();
    } else if (strcmp(line, "car") == 0) {
        printCarLine(now);
    } else if (strcmp(line, "car watch") == 0) {
        s_carWatch = true;
        if (fromUsb) {
            s_carWatchSeen = true;
            s_carWatchMs = now;
        }
        s_carLast[0] = 0;          // the first line right away
        printCarLine(now);
    } else if (strcmp(line, "radio") == 0) {
        printRadio();
    } else if (strcmp(line, "ver") == 0) {
        printVersion();
    } else if (strncmp(line, "vol ", 4) == 0) {
        unsigned req = 0;
        if (!conargs::parseDecimal(line + 4, 100, req)) {
            conPrintf("[audio] usage: vol 0-100 (a number), volume stays %u%%\n", audioVolume());
            return;
        }
        audioSetVolume((uint8_t)req);
        uint8_t v = audioVolume();
        if (req > v) conPrintf("[audio] %u%% is above the maximum, set to %u%%\n", req, v);
        // Stored only from AUDIO_VOLUME_MIN_SAVED: a single "vol 0" must not permanently mute
        // the sensor beeping (in decoder mode it is the only beeping in the car).
        if (v >= AUDIO_VOLUME_MIN_SAVED) {
            conPrintf("[audio] volume=%u%%\n", v);
            if (!saves.request(SaveDeferral::VOLUME, deferSave)) {
                pendingVolume = v;
                conPrintln("[audio] volume write deferred until reverse is off and the sensors are idle (works now, stored then)");
            } else if (settingsSetVolume(v) != SetResult::OK) {
                conPrintln("[audio] volume write FAILED (works until a restart)");
            }
        } else {
            conPrintf("[audio] volume=%u%% (below %d%% only until restart)\n", v, AUDIO_VOLUME_MIN_SAVED);
        }
    } else if (strcmp(line, "test") == 0) {
        app.test.start(now, 1500);                // 1.5 s of test beeping without the car
        conPrintln("[audio] test 1.5 s");
    } else if (strncmp(line, "key ", 4) == 0) {
        // Button code test: sends "pressed" and "released" to the radio (works in decoder mode).
        uint8_t code = 0;
        if (!conargs::parseHexByte(line + 4, code)) {
            conPrintln("[key] usage: key CODE (one hex byte, e.g. key 1F); nothing sent");
            return;
        }
        decoder.injectKey(code, xp::KEY_STATE_PRESSED);
        decoder.injectKey(code, xp::KEY_STATE_RELEASED);
        conPrintf("[key] trial code %02X%s\n", code, radioUartTxEnabled() ? "" : ": not sent (listen mode)");
    } else if (strncmp(line, "kd ", 3) == 0 || strncmp(line, "ku ", 3) == 0) {
        // Only "pressed" (kd) or only "released" (ku): for testing keys that the radio
        // treats differently when held (e.g. screen blanking).
        uint8_t code = 0;
        if (!conargs::parseHexByte(line + 3, code)) {
            conPrintln("[key] usage: kd CODE / ku CODE (one hex byte, e.g. kd 1F); nothing sent");
            return;
        }
        uint8_t state = line[1] == 'd' ? xp::KEY_STATE_PRESSED : xp::KEY_STATE_RELEASED;
        decoder.injectKey(code, state);
        conPrintf("[key] manual code=%02X state=%u%s\n", code, state,
                  radioUartTxEnabled() ? "" : ": not sent (listen mode)");
    } else if (strcmp(line, "map reset") == 0) {
        // Back to the default entries of the car profile (PSA AEE2010: TEL, assistant button; generic: none);
        // save = removal from the settings.
        decoder.keyMap().resetMap();
        clearKeyMap(deferSave);
        printKeyMap();
    } else if (strncmp(line, "map", 3) == 0) {
        // "map 9B 1F": the button with code 9B sends 1F to the radio. "map 9B 9B" reverts. A bare "map" = list.
        // The change is stored in the settings and comes back after a restart.
        if (mapSet) {
            if (!decoder.keyMap().setMap(from, to)) conPrintln("[key] swap table full");
            else saveKeyMap(deferSave);
        } else if (mapCmd) {
            conPrintln("[key] usage: map FROM TO (two hex bytes, e.g. map 9B 1F), map reset; nothing changed");
        }
        printKeyMap();
    } else if (strcmp(line, "lang") == 0 || strncmp(line, "lang ", 5) == 0) {
        cmdLang(line[4] == ' ' ? line + 5 : line + 4, decoder.carBusy(now));
    } else if (strcmp(line, "profile") == 0 || strncmp(line, "profile ", 8) == 0) {
        cmdProfile(line[7] == ' ' ? line + 8 : line + 7, decoder.carBusy(now));
    } else if (strcmp(line, "archive") == 0) {
        archivePrintStatus();
    } else if (strcmp(line, "archive save") == 0) {
        // Bench and measurement: the same copy the device makes before sleep, now. One sector per loop pass
        // (tens of ms each), so not while the car needs the device.
        if (decoder.carBusy(now)) conPrintln("[archive] not now: the car needs the device (reverse, sensors)");
        else if (archiveSaveManual(now)) conPrintln("[archive] copying to flash; \"archive\" shows the result");
        else conPrintln("[archive] no copy: archive off, no partition, nothing to copy or a copy is running");
    } else if (strcmp(line, "settings") == 0) {
        printSettings();
    } else if (strncmp(line, "settings import ", 16) == 0) {
        cmdImport(line + 16, decoder.carBusy(now));
    } else if (cantx::parseRestart(line) != cantx::RestartCmd::NONE) {
        // Restart from the USB console (bench work; earlier only "esptool flash-id" did it). From the panel the
        // System tab is used: it waits for the ignition off (/api/cmd refuses this line with "usb_only" before it
        // gets here). Rule: cantx::restartAllowed (lib/core/can_tx_arm.h, host test can_tx_arm). The same safe state
        // as the scheduled restart in main.cpp: transmitter closed, 12 V outputs off (the radio loses ACC),
        // amplifier asleep, LED off.
        const bool force = cantx::parseRestart(line) == cantx::RestartCmd::FORCE;
        const cantx::RestartRefuse rr =
            cantx::restartAllowed(src, force, decoder.carBusy(now), decoder.power().acc, cmdSavesPending());
        if (rr == cantx::RestartRefuse::NOT_USB) {
            conPrintln("[sys] restart: USB only; in the panel use the System tab (it waits for the ignition off)");
        } else if (rr == cantx::RestartRefuse::CAR_BUSY) {
            conPrintln("[sys] restart skipped: the car needs the device (reverse or sensors active)");
        } else if (rr == cantx::RestartRefuse::ACC_ON) {
            // Like the restart from the panel, which waits for ACC off: in decoder mode a restart takes ACC from the
            // radio for a moment (screen dark, countdown to shutdown) and an arming saved with "cantx on" would
            // become active while driving. "restart force" = on purpose.
            conPrintln("[sys] restart refused: the radio has ACC (ignition on); switch the ignition off or type 'restart force'");
        } else if (rr == cantx::RestartRefuse::SAVE_PENDING) {
            conPrintln("[sys] restart skipped: a settings write to flash is still waiting, try again in a moment");
        } else if (const char* why = netRestartBlocker()) {
            conPrintf("[sys] restart refused: %s\n", why);
        } else {
            // Safe state first, then the message and the flush of the USB buffer, then the restart.
            decoder.canTxForceClose();
            outputsAllOff();
            audioSetAmp(false);
            statusLed(0, 0, 0);
            conPrintln("[sys] restart now (12 V outputs off, the radio loses ACC)");
            // No Serial.flush(): with the transmit timeout 0 (console.cpp) the core's flush() does not wait, it
            // discards the transmit buffer, so the line or its end could be lost (audit 23.12.2026). The USB
            // interrupt drains the buffer by itself; the pause gives it and the host time to take the last packet
            // (without a pause the ROM boot text followed on the same line, bench 05.12.2026). The device restarts
            // right after, so the pause blocks nothing.
            delay(50);
            ESP.restart();
        }
    } else if (strcmp(line, "tone") == 0 || strncmp(line, "tone ", 5) == 0) {
        cmdTone(line[4] == ' ' ? line + 5 : line + 4, decoder.carBusy(now));
    } else if (strcmp(line, "vcal") == 0 || strncmp(line, "vcal ", 5) == 0) {
        cmdVcal(line[4] == ' ' ? line + 5 : line + 4, decoder.carBusy(now));
    } else if (strcmp(line, "earlyacc") == 0 || strncmp(line, "earlyacc ", 9) == 0) {
        cmdEarlyAcc(line[8] == ' ' ? line + 9 : line + 8, decoder.carBusy(now), now);
    } else if (strcmp(line, "doorswap") == 0) {
        decoder.toggleDoorSwap(now);
        conPrintf("[car] door side swap=%u; until restart\n", decoder.doorSwap());
    } else if (strcmp(line, "dump") == 0) {
        app.dumpCan = !app.dumpCan;
        conPrintf("# CAN frame dump=%u\n", app.dumpCan);
    } else if (strcmp(line, "rxlog") == 0) {
        radioUartSetLog(!radioUartLog());
        conPrintf("[radio_rx] printing=%u\n", radioUartLog());
    } else if (strcmp(line, "vset") == 0 || strcmp(line, "ust") == 0) {   // "ust": old name, kept as an alias
        // Vehicle settings table (radio screen "Function settings"): command 80 number, name, state
        // from CAN frame 260, base, mask and the result of the pure 15B frame logic. Read only: transmits nothing.
        static char row[200];      // static, not on the loop stack
        decoder.formatSettingsHeader(now, row, sizeof(row));
        conPrintf("%s", row);
        decoder.formatSettingsDiff(row, sizeof(row));   // difference of 260 relative to the state at startup
        conPrintf("%s", row);
        for (uint8_t i = 0; i < decoder.settingsCount(); i++) {
            decoder.formatSettingRow(i, now, row, sizeof(row));
            conPrintf("%s", row);
        }
    } else if (strcmp(line, "keys") == 0) {
        decoder.setKeyLog(!decoder.keyLog());
        conPrintf("[key] printing=%u\n", decoder.keyLog());
    } else if (line[0] != 0) {
        if (strcmp(line, "help") != 0) {
            const char* text = "Unknown command: \"%s\" (help lists the commands)\n";
            if (fromUsb) {
                // A typo in "wifi pass ..." lands here with the password: the text stays on USB, not in the panel log.
                conUsbPrintf(text, line);
                conLogf("Unknown command on USB (its text is shown only there)");
            } else {
                conPrintf(text, line);
            }
        }
        // One line per group: a single line was longer than the console buffer (CON_PRINTF_MAX 256) and the
        // panel log line (200), so its end was cut. No line may start with "can0 " or "#" (format for tools).
        // The panel rejects "wifi" commands anyway (they contain passwords): from the panel they are left out.
        conPrintln("Commands, state: stat | radio | ver | vset | cantx | settings | map | car | car watch | sleeplog | archive [save]");
        conPrintln("Commands, sound and keys: vol 0-100 | tone [HZ|default] | test | key CODE | kd CODE | ku CODE | map FROM TO | map reset");
        conPrintln("Commands, car and radio: profile | profile set CAR RADIO [BITRATE] | profile default (after a restart) | earlyacc [on|off]");
        conPrintln("Commands, other: lang [CODE|default] | settings import JSON | vcal [VOLTS|reset] | cantx on|off | vset on|off NN"
                   " | USB only: cantx reset, set NN VV, restart [force], ota");
        conPrintf("Commands, debug: keys | rxlog | dump | doorswap | frame e.g. 0E1#B0F000FCFC1EC200%s\n",
                  fromUsb ? netConsoleHelp() : "");
    }
}

// USB lines may be longer than panel lines: "settings import " (16) + the longest export (backup::TEXT_MAX - 1)
// must fit, so that the text printed by "settings" can be pasted back (review: it was cut at 127 characters).
// With networking also the longest "ota data" line (usbota::LINE_CAP: 512 bytes of image as base64).
static const size_t USB_LINE_SETTINGS = 16 + backup::TEXT_MAX;
#if NET_ENABLED
static const size_t USB_LINE_MAX = USB_LINE_SETTINGS > usbota::LINE_CAP ? USB_LINE_SETTINGS : usbota::LINE_CAP;
#else
static const size_t USB_LINE_MAX = USB_LINE_SETTINGS;
#endif
static_assert(USB_LINE_MAX >= CON_LINE_MAX, "a USB line must hold every panel line");
static_assert(USB_RX_BUFFER >= 4 * USB_LINE_MAX, "the USB receive buffer must hold several longest lines");

// Work per call (per main loop pass), like RX_BUDGET in src/radio_uart.cpp: a capture pasted or streamed into the
// USB console must not hold the loop (CAN receive, radio UART, watchdog) until the whole burst is read. The rest
// stays in the USB receive buffer for the next passes. There is no USB flow control (USB_RX_BUFFER in
// console_cmds.h): what does not fit in the buffer is lost, so the hosts wait for an answer per line.
static const int USB_RX_BUDGET = 256;     // bytes per call
static const int USB_LINES_MAX = 2;       // complete lines handled per call

// Start of the current USB line, kept apart from the assembler: an overlong "api <id> ..." request still gets
// its "#api <id> 413" answer (the assembler drops an overlong line whole).
static const size_t USB_LINE_HEAD = 16;     // "api " + up to 6 digits + space fit

static bool s_usbLineSeen = false;
static uint32_t s_usbLineMs = 0;

bool cmdUsbLastLine(uint32_t& lastMs) {
    lastMs = s_usbLineMs;
    return s_usbLineSeen;
}

void cmdPollUsb(uint32_t now) {
    static char buf[USB_LINE_MAX];
    static LineAssembler line(buf, sizeof(buf));    // lib/core/line_assembler.h: an overlong line is dropped whole
    static char head[USB_LINE_HEAD];
    static size_t headLen = 0;
    int budget = USB_RX_BUDGET;
    int lines = 0;
    while (budget-- > 0 && Serial.available() > 0) {
        const int c = Serial.read();
        if (c < 0) break;
        const bool eol = c == '\r' || c == '\n';
        if (!eol && headLen + 1 < sizeof(head)) head[headLen++] = (char)c;
        head[headLen] = 0;
        if (eol) headLen = 0;
        const LineAssembler::Result r = line.feed((char)c);
        if (r == LineAssembler::LINE || r == LineAssembler::TOO_LONG) {
            s_usbLineSeen = true;          // the app (or a terminal) talks to the device: status LED
            s_usbLineMs = now;
        }
        if (r == LineAssembler::TOO_LONG) {
            // "api ..." = a panel request over the cable (tablet, api_usb.h): answered with 413 and its number.
            if (strncmp(head, "api ", 4) == 0) apiUsbRequest(head, true);
            else if (usbota::isOtaLine(head)) otaUsbTooLong();      // "#ota retry data <next>" or "#ota err ..."
            else conPrintf("[con] line longer than %u characters: ignored\n", (unsigned)(USB_LINE_MAX - 1));
        } else if (r == LineAssembler::LINE && strncmp(line.buffer(), "api ", 4) == 0) {
            // Same limit as a panel console line (CON_LINE_MAX, as in 1.0.0): longer = 413 too_large.
            apiUsbRequest(line.buffer(), strlen(line.buffer()) > CON_LINE_MAX - 1);
            if (++lines >= USB_LINES_MAX) return;
        } else if (r == LineAssembler::LINE) {
            const bool ota = usbota::isOtaLine(line.buffer());
            cmdHandleLine(line.buffer(), now, cantx::Source::USB);
            // An "ota data" line may have written a 4096-byte flash block: the next line on a later pass.
            if (ota) return;
            // A line (e.g. "set NN VV") may have opened the transmitter window. The next lines of the same
            // burst could write flash (lang, vol, map, settings import): a flash write stops both cores and
            // the window timer. Leave them in the USB buffer for a later loop pass, when the window is closed.
            const TxState s = decoder.canTxState();
            if (s == TxState::OPENING || s == TxState::SENDING) return;
            if (++lines >= USB_LINES_MAX) return;   // the next lines on a later pass
        }
    }
}

// #if: in the program without network the queue is always empty anyway, but the compiler kept in RAM
// the static buffer of the function below (checked in the memory map 17.11.2026).
#if NET_ENABLED
void cmdPollNetRequests(uint32_t now) {
    static NetRequest rq;          // approx. 200 bytes: static, not on the loop stack
    while (netTakeRequest(rq, now)) {
        switch (rq.kind) {
            case NetReqKind::CONSOLE_LINE:
                conPrintf("# www> %s\n", rq.text);
                // fromAp: the web task checked the address of the other side of the connection (httpPeerIsAp).
                cmdHandleLine(rq.text, now, rq.fromAp ? cantx::Source::PANEL_AP : cantx::Source::PANEL_OTHER);
                break;
            case NetReqKind::SET_KEYMAP:
                // Requests from the panel save immediately, as before: the network keeps them queued as long as the car
                // needs the device (net.cpp, netTakeRequest).
                if (decoder.keyMap().parseMap(rq.text, strlen(rq.text))) saveKeyMap(false);
                else conPrintln("[key] bad table from the panel");
                break;
            case NetReqKind::RESET_KEYMAP:
                decoder.keyMap().resetMap();
                clearKeyMap(false);
                break;
            case NetReqKind::IMPORT_SETTINGS: {
                // Checked by the web task (api_handlers.cpp); checked again here with the same rules.
                // The queue holds this request while the car needs the device (net.h).
                static backup::Values v;
                v = backup::Values();
                v.present = rq.setPresent & (backup::F_LANG | backup::F_VOL | backup::F_KEYS);
                v.isNull = rq.setNull & v.present;
                v.vol = rq.setVol;
                memcpy(v.lang, rq.text2, sizeof(v.lang) - 1);
                memcpy(v.keys, rq.text, sizeof(v.keys) - 1);
                const char* bad = importProblem(v);
                if (bad != nullptr) conPrintf("[settings] import from the panel refused (bad %s)\n", bad);
                else applyImport(v);
                break;
            }
            default:
                break;             // other kinds are handled by net.cpp
        }
    }
}
#endif
