// Device program (name: PROJECT_NAME in project.json): replacement for the CAN box in a Peugeot 508 with an Android radio (FYT).
//
// What it does:
//   - listens to the car's INFO-DIV bus (125 kbit/s) and beeps from its own speaker according to the parking sensors;
//   - translates buttons, sensors and ignition state into the radio protocol (UART, "XP");
//   - in MODE_DECODER sends this to the radio and supplies it with ACC and the reverse gear signal;
//   - in the *_wifi environments additionally: web service panel and update over Wi-Fi (src/net/net.h).
//
// CAR SAFETY: in the environments without transmission the program transmits nothing on the CAN
// bus: the controller works in listen-only mode, and the module's SLNT pin is high (transmitter
// disabled). Since 17.11.2026 jumper JP1 is closed and SLNT is wired to GPIO6 (config.h):
// there is no hardware transmitter lock any more, transmission is decided only by the program.
// decoder_tx_wifi and decoder_tx_wifi_v2 (the same program for board v2; CAN_TX_MODE in config.h) can transmit only the frames of the car
// profile's transmit allow list (PSA AEE2010: 15B; 1A9 only with -DCAN_TX_EXPERIMENTAL=1), after arming with the "cantx on" command and a restart; without arming it behaves like the others.
// The operating mode is selected in config.h (WORK_MODE); by default the device sends nothing to the radio either.
//
// USB console (115200): type "help". A CAN frame can be pasted by hand in the sniffer log
// format, e.g. 0E1#B0F000FCFC1EC200, to check the behaviour without the car.
//
// USB output goes only through console.h (conPrintf / conPrintln): in the program without network this gives
// the same bytes as Serial.printf used to, and in the program with network every line also goes to the panel.
// The net*() functions in the program without network are empty inline functions: the compiler removes them entirely.
#include <Arduino.h>
#include "driver/gpio.h"

#include "app_state.h"
#include "app_status.h"
#include "audio_out.h"
#include "beep_tone.h"
#include "can_bus.h"
#include "can_tx_arm.h"
#include "candump.h"
#include "config.h"
#include "console.h"
#include "console_cmds.h"
#include "decoder.h"
#include "net/api_usb.h"
#include "net/archive.h"
#include "net/net.h"
#include "net/ota_usb.h"
#include "outputs.h"
#include "profile_select.h"
#include "radio_uart.h"
#include "settings.h"
#include "sleep_ctrl.h"
#include "usb_host_watch.h"
#include "version.h"
#if CAN_TX_MODE == CAN_TX_SETTINGS
#include "can_tx/can_tx_port.h"     // transmit hardware: only in environment decoder_tx_wifi
#endif

static const bool DECODER_MODE = (WORK_MODE == MODE_DECODER);

// ---------- logic (lib/core, hardware independent) ----------
// All logic (buttons, sensors, radio power, frames for the radio) is in the Decoder class
// (lib/app/decoder.h). What stays here is hardware: CAN, 12 V outputs, UART, sound, LED, network, sleep.
// Console commands: console_cmds.cpp. State snapshot for the web panel: app_status.cpp.
Decoder decoder;

// ---------- program state ----------
// true = the CAN transmitter window is open (gate in state OPENING / SENDING). Read by the web task
// before starting to write the program (ota.cpp); always false in the program without transmission.
volatile bool g_canTxWindow = false;
// The transmitter window lasts at most 20 ms. During that time the loop does nothing that could write the
// flash memory (commands, deferred saves, panel requests, network handling): a flash write stops both cores
// and the window timer, so the transmitter would stay open for the duration of the write (review 18.11.2026).
static bool txWindowOpen() {
    const TxState s = decoder.canTxState();
    const bool open = s == TxState::OPENING || s == TxState::SENDING;
    g_canTxWindow = open;
    return open;
}
extern bool loopTaskWDTEnabled;        // Arduino core (cores/esp32/main.cpp); no header declares it
AppState app;                          // driver startup results, "dump", "test" (app_state.h)
// Overnight parking sensors record (lib/car_psa_aee2010/park_diag.h): in RTC slow memory, which keeps its content
// in deep sleep and loses it on power loss. Zero at power-on (no valid magic): ParkDiag::begin starts it fresh.
// Whether it also survives a software restart was not checked; the magic covers both cases.
RTC_DATA_ATTR static psa::ParkDiagRecord s_parkDiag;
// "earlyacc" (lib/core/early_acc.h): "the car was locked", kept through deep sleep and software restarts. Random after
// power-on: EarlyAcc::begin checks it.
static RTC_NOINIT_ATTR earlyacc::Record s_earlyAcc;
// Amplifier kept on for 2 s after the last sound. A deadline with an "active" flag
// (lib/core/loop_policy.h): a plain time comparison after approx. 24.9 days of running without sleep would say "running" again.
static Deadline ampHold;

// Console lines from the decoder ("[park] ...", "[car] ...", "[key] ..."): ready text with the
// end-of-line character, to USB and to the panel the same way as before.
static void decoderLog(const char* line) { conPrintf("%s", line); }

// ---------- CAN frame handling ----------
// fromBus = frame from the bus or pasted on USB (true, as before); false = pasted from the web panel.
// A frame from the panel goes into the logic like any other, but does not count as bus traffic:
// it does not extend the device's awake time or Wi-Fi operation (net.h).
// usbPaste = pasted on USB: like a bus frame, except for the transmit gate (docs/en/safety/transmit.md).
void handleFrame(const CanFrame& f, uint32_t now, bool fromBus, bool usbPaste) {
    netOnCanFrame(f, now);                 // preview in the panel; does not wait (empty in the program without network)
    if (fromBus) archiveOnFrame(f, now);   // CAN archive in PSRAM: only bus traffic (empty without network)
    if (app.dumpCan) {                         // line format as in sniffer logs: can0 ID#DATA
        // USB only: approx. 218 lines per second would push all other lines out of the panel.
        // One buffer, one write: whole or not at all. Written in pieces, a full USB buffer dropped single pieces
        // and a valid looking line with wrong data came out (audit 23.12.2026). A line that does not fit is lost.
        char line[CANDUMP_LINE_MAX];
        const unsigned n = formatCandumpLine(line, sizeof(line), f, now);
        if (n) conUsbLine(line, n);
    }
    decoder.onCanFrame(f, now, fromBus, usbPaste);   // all the logic: buttons, data for the radio, sensors, ignition
}

// ---------- startup ----------
// Startup reason for the USB greeting (ESP-IDF esp_reset_reason(); the panel shows the same codes).
static const char* startReasonText() {
    if (sleepWokeFromBus()) return "wake-up from the bus";
    switch (esp_reset_reason()) {
        case ESP_RST_POWERON: return "power on";
        case ESP_RST_SW: return "software restart (command, update)";
        case ESP_RST_PANIC: return "program CRASH (panic)";
        case ESP_RST_INT_WDT:
        case ESP_RST_TASK_WDT:
        case ESP_RST_WDT: return "CRASH: the watchdog fired";
        case ESP_RST_BROWNOUT: return "supply voltage drop (brownout)";
        case ESP_RST_USB: return "reset from USB (flashing / port opened)";
        default: return "reset";
    }
}

void setup() {
    // First instruction of the program: SLNT of the CAN module (GPIO6) high = transceiver transmitter disabled.
    // After a restart without power loss (panic, watchdog) the output register keeps its old state, so we do not
    // wait with this until canBegin(). gpio_set_level before pinMode: digitalWrite before pinMode writes nothing.
    gpio_set_level(PIN_CAN_SILENT, 1);
    pinMode(PIN_CAN_SILENT, OUTPUT);
    outputsBegin();                // first the 12 V outputs to the off state
    // Main loop watchdog (5 s, restart) in every build, before the drivers: a program that hangs in setup() restarts, and
    // the bootloader then goes back from an unconfirmed update. setup() takes under 1 s; loop() never waits.
    enableLoopWDT();
    Serial.setRxBufferSize(USB_RX_BUFFER);   // before begin(); the default 256 B lost long lines (console_cmds.h)
    Serial.setTxBufferSize(USB_TX_BUFFER);   // also before begin(): room for a whole "#car2" line (console.h)
    Serial.begin(115200);
    Serial.setTxTimeoutMs(0);      // a missing computer must not block the program
    consoleBegin();                // from now on only this task (main loop) writes to USB
    if (!loopTaskWDTEnabled) conPrintln("# warning: the main loop watchdog is not enabled");
    statusLed(0, 0, 8);
    // Settings from NVS (volume, button table, Wi-Fi). false = NVS unavailable: we run
    // on default values, like a program without settings.
    bool settingsOk = settingsBegin();
    // Car profile, radio protocol and bus speed of this start: the build's pair or the stored choice (NVS).
    // Before the Decoder, the CAN controller and the radio UART: all three take it from here.
    profileSelectBegin();
    DecoderConfig dcfg;
    dcfg.decoderMode = DECODER_MODE;
    dcfg.car = &activeCar();                  // -DCAR_PROFILE or the stored choice (profile_select.h)
    dcfg.radio = &activeRadio();               // -DRADIO_PROTOCOL or the stored choice
    decoder.begin(dcfg, decoderLog);
    decoder.attachParkDiag(&s_parkDiag, sleepWokeFromBus());   // counts the wake-up, compares the state once
    earlyacc::Config eac;
    eac.maxMs = EARLY_ACC_MAX_MS;
    eac.startMinV = EARLY_ACC_START_V;
    eac.runMinV = NET_MIN_RAIL_V;
    decoder.attachEarlyAcc(&s_earlyAcc, eac);
    decoder.setEarlyAcc(settingsEarlyAcc());
    sleepLogBegin();               // deep sleep log: ends the last sleep entry ("sleeplog")

    // --- arming of CAN transmission ---
    // NVS holds the build string of the program in which "cantx on" was entered. It is valid only for THIS
    // SAME program (same string); any other program, including one without transmission, erases it at startup.
    // Thanks to that, after flashing another program (and after returning to the old one) transmission is disarmed.
    char txTag[SET_CANTX_TAG_MAX];
    const bool haveTxTag = settingsGetCanTxTag(txTag, sizeof(txTag));
    bool txArmed = false;
#if CAN_TX_MODE == CAN_TX_SETTINGS
    txArmed = haveTxTag && cantx::armTagValid(txTag, fwIdent().build);
#endif
    const bool txTagDropped = haveTxTag && !txArmed;
    if (txTagDropped) settingsClearCanTxTag();     // flash write in setup(), before CAN reception starts

    // Armed: controller NORMAL + SLNT high. Otherwise (and always in the program without transmission): listen-only.
    app.canOk = canBegin(txArmed);
#if CAN_TX_MODE == CAN_TX_SETTINGS
    // Transmit hardware for the gate. Without the window timer or without the CAN driver the gate stays disarmed.
    const bool txPortOk = canTxPortBegin();
    app.txArmed = txArmed && app.canOk && txPortOk;
    app.txArmNext = txArmed;
    decoder.setSettingsMask(vset::sanitizeMask(settingsVsetMask(vset::ENABLED_DEFAULT)));
    decoder.attachCanTx(canTxPort(), app.txArmed);
#endif
    app.audioOk = audioBegin();
    app.radioOk = radioUartBegin(DECODER_MODE);

    // Stored volume, but not lower than AUDIO_VOLUME_MIN_SAVED (sensor beeping must not
    // be muted permanently). Without a stored value AUDIO_VOLUME_DEFAULT applies, as before.
    uint8_t vol = settingsVolume(AUDIO_VOLUME_DEFAULT);
    if (vol < AUDIO_VOLUME_MIN_SAVED) vol = AUDIO_VOLUME_MIN_SAVED;
    audioSetVolume(vol);
    // Button remap table. No stored value = default entries of the car profile (set in decoder.begin).
    char mapText[xp::KeyCustomizer::MAP_TEXT_MAX];
    bool mapSaved = settingsGetKeyMap(mapText, sizeof(mapText));
    bool mapOk = !mapSaved || decoder.keyMap().parseMap(mapText, strlen(mapText));   // on error the table is unchanged

    delay(300);
#if CAN_TX_MODE == CAN_TX_SETTINGS
    // Frames of the allow list (lib/car_psa_aee2010/tx_allowlist.cpp); the default build prints the same line as earlier versions.
#if CAN_TX_EXPERIMENTAL
#define TX_FRAMES_TEXT "15B 1A9 (EXPERIMENTAL)"
#else
#define TX_FRAMES_TEXT "15B"
#endif
    conPrintf("# " PROJECT_NAME ". CAN %lu kbit/s, TRANSMIT " TX_FRAMES_TEXT ": built, armed=%u. Mode: %s.\n",
              (unsigned long)(activeBitrate() / 1000), app.txArmed,
              DECODER_MODE ? "DECODER (sends to the radio, drives ACC)" : "alongside the box (sends nothing)");
    conPrintf("# CAN controller: %s\n", canListenOnly() ? "LISTEN ONLY (transmit disarmed)"
                                                       : "NORMAL, transmitter closed outside the window of one " TX_FRAMES_TEXT " frame");
    if (!txPortOk) conPrintln("# ERROR: the transmitter window timer was not created, transmit stays disarmed");
#else
    conPrintf("# " PROJECT_NAME ". CAN %lu kbit/s LISTEN ONLY. Mode: %s.\n",
              (unsigned long)(activeBitrate() / 1000),
              DECODER_MODE ? "DECODER (sends to the radio, drives ACC)" : "alongside the box (sends nothing)");
#endif
    conPrintf("# profile: car=%s radio=%s board=%s\n", activeCar().id, activeRadio().id, BOARD_NAME);
    if (txTagDropped) conPrintln("# CAN transmit arming stored by another program: cleared");
    const FwIdent& id = fwIdent();
    conPrintf("# version: %s %s, built %s, network=%s, volume=%u%%\n", id.product, id.version, id.build,
              id.net ? "yes" : "no", audioVolume());
    conPrintf("# can=%s audio=%s radio=%s\n", app.canOk ? "ok" : "FAIL", app.audioOk ? "ok" : "FAIL",
              app.radioOk ? "ok" : "FAIL");
    conPrintf("# start: %s\n", startReasonText());
    if (!settingsOk) conPrintln("# settings unavailable (NVS): defaults, changes will not be stored");
    if (!mapOk) conPrintln("# stored key swap table is invalid: the fixed entries apply");
#if CAN_TX_MODE == CAN_TX_SETTINGS
    if (txArmed && !app.txArmed) conPrintln("# CAN transmit arming is stored but NOT active: CAN driver or window timer failed");
#endif
    // Safe state: 12 V outputs off, amplifier asleep (loop_policy.h). It does not cover the CAN transmit gate,
    // which depends only on the CAN driver (line above), so the line does not claim "nothing sent".
    if (!app.canOk || !app.audioOk || !app.radioOk)
        conPrintln("# SAFE STATE: 12 V outputs off, amplifier asleep, no automatic restart (driver error above)");
    conPrintln("# commands: help");
    // Driver error: we stay in the safe state (12 V outputs off, amplifier asleep: outputsAllowed / ampAllowed
    // in loop()) and signal it with the red LED (statusLedState keeps it red in loop()).
    // No restart loop: the radio and the car must not receive ACC pulses.
    if (!app.canOk || !app.audioOk || !app.radioOk) statusLed(16, 0, 0);

    // Network (only *_wifi environments; without network both functions are empty). At the end of setup(): netBegin
    // enables the main loop time watchdog (5 s), and earlier delay() calls would bring it needlessly closer.
    apiUsbBegin();                // lock shared by the panel and the USB "api" command, before the web server starts
    archiveBegin(millis());       // CAN archive: takes its PSRAM once, here (off without PSRAM; net/archive.h)
    netBegin();
    netBootCheck(app.canOk && app.audioOk && app.radioOk);    // may not return: rollback of a faulty program
}

// The USB host came back (laptop woke up, cable plugged in): the start banner printed while nobody read the port
// is lost, and the first line the host gets may be cut off without '#'. Repeat the identification (USB only, not
// into the panel log). Host presence: HWCDC::isPlugged() (USB start-of-frame packets), debounced in
// lib/core/usb_host_watch.h (test_host/supply_usb.cpp).
static void usbBannerAgain(uint32_t now) {
    static UsbHostWatch watch;
    if (!watch.update(Serial.isPlugged(), now)) return;
    const FwIdent& id = fwIdent();
    conUsbPrintln();             // ends a line that was cut off while nobody read the port
    conUsbPrintf("# USB host back. version: %s %s, built %s, network=%s, mode=%s, up %lu s\n", id.product, id.version,
                 id.build, id.net ? "yes" : "no", DECODER_MODE ? "DECODER" : "alongside the box",
                 (unsigned long)(now / 1000));
    conUsbPrintf("# profile: car=%s radio=%s board=%s; commands: help\n", activeCar().id,
                 activeRadio().id, BOARD_NAME);
}

// ---------- main loop ----------
void loop() {
    uint32_t now = millis();

    CanFrame f;
    while (canReceive(f)) handleFrame(f, now, true);
    if (!txWindowOpen()) cmdPollUsb(now);
    if (!txWindowOpen()) otaUsbPoll(now, restartrules::uploadHold(decoder.carBusy(now), decoder.motion(now)));   // USB firmware update: idle limit, car
    if (!txWindowOpen()) apiUsbPoll(now);   // "#api" responses, a few lines per pass (tablet app)
    // Settings saves from USB deferred while reversing / sensors active (a flash write stops CAN reception).
    if (!txWindowOpen()) cmdPollDeferredSaves(now);
    if (!txWindowOpen()) cmdPollSupply(now);      // lowest supply voltage for "stat" (one ADC reading every 50 ms)
    if (!txWindowOpen()) usbBannerAgain(now);
    consolePoll();                // ESP-IDF error lines (only the program with network)
    if (!txWindowOpen()) cmdPollNetRequests(now);
#if CAN_TX_MODE == CAN_TX_SETTINGS
    // Controller events in NORMAL mode (send result, bus-off and reception recovery); does nothing in listen-only.
    canAlertsPoll(now);
    // Additional transmit gate locks: the whole firmware update session and a pending settings save.
    decoder.setTxBlock(netOtaBusy(), cmdSavesPending());
#endif
    // Writing flash memory (update over Wi-Fi) loses 0F6 frames: during that time a longer
    // freshness limit, so that a lost frame does not turn off the radio's ACC. Without network always false (as before).
    // tick(): buttons -> radio power (ACC, reverse) -> frames for the radio -> sensor sound.
    // The "archive save" copy erases and writes one sector per pass: the same as an update for both.
    float supplyMean = 0.0f;
    const bool haveSupply = cmdSupplyMean(supplyMean);
    decoder.setSupply(haveSupply, supplyMean);    // "earlyacc": battery limits
    const DecoderOutputs& d = decoder.tick(now, flashWriteBusy(netFlashBusy(now), archiveManualBusy()));
    const PowerOutputs& po = d.power;
    // Driver start results (setup()): any failure keeps the safe state (lib/core/loop_policy.h).
    DriverInit drv;
    drv.can = app.canOk;
    drv.audio = app.audioOk;
    drv.radio = app.radioOk;
    // The car profile must allow the 12 V outputs (CarProfile::powerOutputs; generic: never).
    if (outputsAllowed(DECODER_MODE, drv, activeCar().powerOutputs)) outputsSetRadio(po.acc, po.illumination, po.reverse);
    else outputsAllOff();

    radioUartPoll(now, decoder);
    cmdPollCarWatch(now);         // "#car" / "#car2" / "#key" lines for the tablet app (after "car watch" or GET /api/watch)
    txWindowOpen();               // a radio command may have just opened the window: refresh the flag

    // --- sensor sound ---
    const BeeperOutput& out = d.beep;
    bool tone = out.toneOn;
    const uint16_t toneHz = settingsToneHz();     // "tone": 0 = the car profile tone (lib/core/beep_tone.h)
    uint16_t freq = beeptone::effective(toneHz, out.freqHz);
    app.test.poll(now);                           // after the deadline clears the "active" flag
    if (app.test.running(now)) {                  // "test" command: beep every 200 ms
        tone = (app.test.leftMs(now) / 100) % 2 == 0;
        freq = beeptone::effective(toneHz, BeeperConfig().freqFrontHz);   // the tone the sensors use
    }
    // The amplifier is woken when the sensors are active and kept on for 2 s after the last sound.
    // This way the first beep is not cut off by the amplifier startup time.
    if (tone || out.active || d.sensorsOn) ampHold.start(now, 2000);
    ampHold.poll(now);
    audioSetAmp(ampAllowed(drv) && ampHold.running(now));   // after a driver error: amplifier asleep
    audioSetTone(tone, freq);

    // --- CAN controller supervision: state read once per second, a line only on change ---
    // Switches nothing: the 12 V outputs still follow the ignition from the last fresh 0F6 frames.
    // --- CAN archive: a snapshot with the controller counters every 10 s (net/archive.h; empty without network) ---
    if (archiveSnapshotDue(now)) {
        const CanStats cs = canStats();
        archiveSnapshot(now, cs.received, cs.missed + cs.overrun);
    }
    // "archive save" from the console: one flash sector per pass (up to 24 ms, both cores stopped), so never while
    // the CAN transmitter window is open.
    if (!txWindowOpen()) archiveLoop(now);

    if (canHealthPoll(now)) {
        const CanHealthInfo& h = canHealth();
        conPrintf("[can] controller: state=%s tec=%u rec=%u\n", canHealthStateName(), h.tec, h.rec);
    }

    // --- LED (lib/core/loop_policy.h, statusLedState): red = a driver failed in setup() or the CAN controller is
    //     not running (state from canHealthPoll), yellow = sound, green = frames + app, blue = frames without the
    //     app, dim green = app without frames, off = neither. App = a USB line (cmdUsbLastLine) or a panel request
    //     over Wi-Fi (netClientLast) in the last APP_LINK_MS. With the ignition off and no app it stays dark,
    //     so as not to draw current from the battery. ---
    static uint8_t ledState = 255;
    bool busAlive = d.busAlive;
    uint32_t usbMs = 0, wifiMs = 0;
    const bool usbSeen = cmdUsbLastLine(usbMs);
    const bool wifiSeen = netClientLast(wifiMs);
    const bool appLink = appLinkRecent(usbSeen, usbMs, now) || appLinkRecent(wifiSeen, wifiMs, now);
    uint8_t want = statusLedState(drv, canHealth().running, out.active, busAlive, appLink);
    if (want != ledState) {
        ledState = want;
        if (want == LED_RED) statusLed(16, 0, 0);
        else if (want == LED_YELLOW) statusLed(12, 8, 0);
        else if (want == LED_GREEN) statusLed(0, 8, 0);
        else if (want == LED_BLUE) statusLed(0, 0, 8);
        else if (want == LED_DIM_GREEN) statusLed(0, 2, 0);
        else statusLed(0, 0, 0);
    }

    // --- network: everything below is empty in the program without network and disappears at compile time ---
    if (netStatusDue(now)) appPublishStatus(now, busAlive, out);
    // A USB host (tablet) keeps the device awake only while the battery is not low (loop_policy.h). Once per second.
    static UsbHoldSupply usbSupply;
    static uint32_t usbSupplyMs = 0;
    static bool usbMayHold = true;
    if ((uint32_t)(now - usbSupplyMs) >= 1000) {
        usbSupplyMs = now;
        const bool may = usbSupply.poll(HAS_VBAT_DIVIDER, cmdSupplyVolts(now), NET_VBAT_VALID_MIN_V, NET_MIN_RAIL_V, now);
        if (usbMayHold && !may) conPrintln("[sleep] low battery: a USB connection no longer keeps the device awake");
        usbMayHold = may;
    }
    NetLoopInputs ni;
    ni.usbMayHold = usbMayHold;
    ni.appOnUsb = cmdAppOnUsb(now);
    ni.busAlive = busAlive;
    // ACC counts for the network only with real bus traffic in the last 5 s
    // (frames pasted from the panel do not extend the awake time or Wi-Fi).
    ni.accOn = d.accForNet;
    ni.carBusy = d.carBusy;
    ni.motion = decoder.motion(now);
    ni.engineRunning = d.engineRunning;
    // With the transmitter window open we skip network handling on this pass (it may write flash);
    // "hold" = true, so that the device certainly does not fall asleep on this pass.
    bool hold = txWindowOpen() ? true : netLoop(ni, now);
    if (netRestartDue(now)) {
        // Scheduled restart (after an update, a program rollback, from the panel). First the safe
        // state: the radio loses ACC, the amplifier sleeps. We do not stop the network (the restart turns it off anyway).
        decoder.canTxForceClose();     // CAN transmitter closed (does nothing in the program without transmission)
        outputsAllOff();
        audioSetAmp(false);
        statusLed(0, 0, 0);
        ESP.restart();
    }

    sleepPoll(busAlive, po.acc, hold, usbMayHold, now);
    // Last call before yielding the processor. It may write the otadata sector (confirmation or rollback of an
    // update), which stops both cores: not while the CAN transmitter window is open, like netLoop above.
    if (!txWindowOpen()) netConfirmHealthy(now);

    vTaskDelay(1);    // yields the processor to other tasks (sound), loop approx. every 1 ms
}
