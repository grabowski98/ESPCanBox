#include "sleep_ctrl.h"

#include <Arduino.h>
#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include <esp_rtc_time.h>
#include <esp_sleep.h>

#include "app_state.h"
#include "audio_out.h"
#include "can_bus.h"
#include "config.h"
#include "console.h"
#include "net/archive.h"
#include "net/net.h"
#include "outputs.h"
#include "sleep_log.h"

static uint32_t lastActiveMs = 0;
static bool netStopAsked = false;      // the network was asked to stop before sleep
static uint32_t netStopAskedMs = 0;    // when (first request)
static bool rxPinReady = false;        // CAN RX pin set up as a plain input (only after a CAN driver failure)

// Deep sleep log ("sleeplog", lib/core/sleep_log.h). RTC_NOINIT: kept through deep sleep and software restarts,
// random after power-on (begin() checks it). No constructor and no initial value: the section is not zeroed.
static RTC_NOINIT_ATTR sleeplog::Record s_sleepLog;

// RTC clock in seconds: runs in deep sleep (esp_rtc_get_time_us), so sleep lengths can be measured.
static uint32_t rtcSeconds() { return (uint32_t)(esp_rtc_get_time_us() / 1000000ULL); }

#if SLEEP_ENABLED
// One sample of the CAN RX pin, used only when the CAN driver failed in setup() (lib/core/loop_policy.h,
// sleepBusActivity). The pin is driven by the transceiver RXD output: HIGH = recessive, LOW = dominant bit.
// The TWAI driver may be not installed (install failed) or installed but stopped (twai_start failed); in both
// cases the pin is set up here once as a plain input with the pull-up, through the ESP-IDF calls (input enable
// in the IO MUX, output off). gpio_get_level reads the pad level from the GPIO_IN register whatever the
// peripheral routing. The pull-up keeps the pin HIGH (no false activity) when the CAN module is not plugged in,
// the same as the RTC pull-up before deep sleep below. No ISR: one read per main loop pass is enough,
// because the running car bus has dominant bits a good part of the time (~218 frames/s at 125 kbit/s).
static bool canRxPinLow() {
    if (PIN_CAN_RX == GPIO_NUM_NC) return false;
    if (!rxPinReady) {
        gpio_set_direction(PIN_CAN_RX, GPIO_MODE_INPUT);
        gpio_pullup_en(PIN_CAN_RX);
        gpio_pulldown_dis(PIN_CAN_RX);
        rxPinReady = true;
    }
    return gpio_get_level(PIN_CAN_RX) == 0;
}
#endif

void sleepPoll(bool busAlive, bool accOn, bool holdAwake, bool usbMayHold, uint32_t nowMs) {
#if SLEEP_ENABLED
    // We do not fall asleep when: the bus is alive, the radio still has ACC, the network asks to stay awake, or a computer
    // is connected to USB (then bench work or logging is in progress and the console must work).
    // When the CAN driver failed in setup() no frame arrives, so bus activity comes from sampling the CAN RX pin on
    // every pass (lib/core/loop_policy.h, sleepBusActivity): the device stays awake in the safe state (12 V outputs
    // off, amplifier asleep, LED red) while the car bus is active and sleeps when it is silent, no sleep/wake loop.
    DriverInit drv;
    drv.can = app.canOk;
    drv.audio = app.audioOk;
    drv.radio = app.radioOk;
    const bool rxLow = drv.can ? false : canRxPinLow();
    // Working driver without usable frames (wrong bus speed, only 29-bit frames): the controller counters are read
    // once per second; a change counts as bus activity until the next reading (lib/core/loop_policy.h BusSignWatch).
    static BusSignWatch signWatch;
    static uint32_t signReadMs = 0;
    static bool busSigns = false;
    static uint8_t signsNoFrames = 0;
    if (drv.can && (uint32_t)(nowMs - signReadMs) >= 1000) {
        signReadMs = nowMs;
        const CanStats cs = canStats();
        busSigns = signWatch.poll(cs.busErrors + cs.dropped);
        if (busSigns && !busAlive) {
            if (signsNoFrames < 255) signsNoFrames++;
            if (signsNoFrames == 10) conPrintln("[can] the bus is active but no usable frame arrives (wrong bus speed, or only 29-bit frames?)");
        } else {
            signsNoFrames = 0;
        }
    }
    if (sleepBusActivity(drv, busAlive, rxLow, busSigns) || accOn || holdAwake || (usbMayHold && HWCDC::isPlugged())) {
        lastActiveMs = nowMs;
        netStopAsked = false;      // falling asleep interrupted: next time we count the time from scratch
        archiveSaveAbort();        // a copy of the CAN archive to flash in progress stops (net/archive.h)
        return;
    }
    if ((uint32_t)(nowMs - lastActiveMs) < SLEEP_AFTER_MS) return;

    // No 12 V (powered from USB alone: bench, or a tablet as the USB host that sends no SOF): no sleep, the board
    // must stay visible on USB (lib/core/loop_policy.h, sleepPowerAllows). One ADC reading, only when the timer ran
    // out, then the timer starts again (next check after SLEEP_AFTER_MS). In the car with 12 V: as before.
#if HAS_VBAT_DIVIDER
    const float supplyV = batteryVolts();
#else
    const float supplyV = 0.0f;
#endif
    if (!sleepPowerAllows(HAS_VBAT_DIVIDER, supplyV, NET_VBAT_VALID_MIN_V)) {
        static bool told = false;
        if (!told) {
            told = true;
            conPrintf("[sleep] no 12 V (%.2fV, USB power only): staying awake\n", supplyV);
        }
        lastActiveMs = nowMs;
        netStopAsked = false;
        return;
    }

    // --- CAN archive: copy of its newest part to flash, one sector per pass (net/archive.h) ---
    // The loop keeps running between sectors (the car may wake up: then the branch above stops the copy). At most
    // ARCHIVE_SAVE_MAX_MS; without network, PSRAM or the flash partition it returns true at once.
    if (!archiveSaveBeforeSleep(nowMs)) return;

    // --- network: switching off the Wi-Fi radio before sleep (without network netPrepareSleep() returns true at once) ---
    // netPrepareSleep() does not wait: it asks the net_wifi task to stop and says whether the radio has already stopped.
    // Until it has stopped, we return (the loop keeps running, the car may wake up in the meantime). After
    // NET_STOP_WAIT_MS we fall asleep anyway: deep sleep cuts the radio off anyway, and staying awake drains the battery.
    if (!netPrepareSleep()) {
        if (!netStopAsked) {
            netStopAsked = true;
            netStopAskedMs = nowMs;
            return;
        }
        if ((uint32_t)(nowMs - netStopAskedMs) < NET_STOP_WAIT_MS) return;
        conPrintln("[sleep] network did not stop, sleeping anyway");
    }

    // --- safe state before sleep ---
    decoder.canTxForceClose();     // CAN transmitter closed, SLNT high (does nothing without transmission)
    audioSetAmp(false);            // amplifier asleep (on the board additionally pulled down by a 10k resistor)
    outputsAllOff();               // 12 V outputs off (in sleep they are held by resistors to ground)
    statusLed(0, 0, 0);            // the WS2812 LED remembers its colour, so we turn it off explicitly
    // The only delay() outside setup(), left deliberately: a margin to finish sending the colour to the
    // WS2812 LED (24 bits of 1.25 µs each) before deep sleep stops the chip. Whether rgbLedWrite itself waits for
    // the end of the transmission: not verified, hence the margin. The loop loses nothing by this: these are the last milliseconds
    // before sleep, the bus has been silent for SLEEP_AFTER_MS, ACC and the 12 V outputs are already off.
    delay(5);                      // time to send the data to the LED

    // --- wake-up: the first dominant bit on the bus ---
    // The RX output of the CAN module is high at rest, with traffic on the bus it drops to zero.
    // GPIO4 belongs to the RTC domain, so it can wake from deep sleep.
    // The pull-up keeps the high level also when the CAN module is not plugged in.
    rtc_gpio_pullup_en(PIN_CAN_RX);
    rtc_gpio_pulldown_dis(PIN_CAN_RX);
    if (esp_sleep_enable_ext0_wakeup(PIN_CAN_RX, 0) != ESP_OK) {
        lastActiveMs = nowMs;      // failed to set up the wake-up: we stay awake
        netStopAsked = false;
        return;
    }
    // The SLNT pin of the CAN module is in high impedance during sleep; the 10k resistor on the board
    // pulls it up to 3.3 V, so the transmitter stays disabled. Note: pin S of the TJA1051 itself
    // has an internal pull-down to ground (NXP datasheet sect. 7.2.2), so without R3 this would mean normal mode.
    // The TX line (GPIO5) is also in high impedance during sleep: the chip's TXD has a pull-up to VIO (recessive).
    sleeplog::noteSleep(s_sleepLog, rtcSeconds());   // RAM write only, before the stop
    esp_deep_sleep_start();        // there is no return from here: after wake-up the program starts from scratch
#else
    (void)busAlive;
    (void)accOn;
    (void)holdAwake;
    (void)nowMs;
    (void)lastActiveMs;
    (void)netStopAsked;
    (void)netStopAskedMs;
    (void)rxPinReady;
#endif
}

bool sleepWokeFromBus() { return esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0; }

void sleepLogBegin() {
    sleeplog::begin(s_sleepLog, rtcSeconds(), sleepWokeFromBus() ? sleeplog::START_BUS : sleeplog::START_OTHER);
}

void sleepLogPrint() {
    char buf[160];
    const uint32_t now = rtcSeconds();
    for (uint8_t i = 0; sleeplog::formatLine(s_sleepLog, now, i, buf, sizeof(buf)); i++) conPrintf("%s", buf);
}
