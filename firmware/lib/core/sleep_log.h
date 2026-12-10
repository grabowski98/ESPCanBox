// Deep sleep log: when the device went to sleep, how long it slept, what woke it. Read with the console
// command "sleeplog" (USB or panel), e.g. in the morning after a night in the car.
//
// The record lives in RTC memory (src/sleep_ctrl.cpp, RTC_NOINIT_ATTR): it survives deep sleep and software
// restarts (update, crash, watchdog), and is lost on power loss. Times are seconds of the RTC clock, which keeps
// running in deep sleep; it counts from power-on and is only roughly accurate (internal RC oscillator, a few %).
// There is no calendar time in the device, so the log gives times relative to "now".
//
// Logic only, no hardware (test: test_host/sleep_log.cpp). Sends nothing.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace sleeplog {

// Why this program start happened, as seen by the caller (esp_sleep_get_wakeup_cause / esp_reset_reason).
enum Start : uint8_t {
    START_BUS = 1,      // wake-up from deep sleep by bus traffic (CAN RX pin)
    START_OTHER = 2,    // any other start with the record intact (restart, update, crash, watchdog, brownout)
};

// One sleep: the RTC second it started, the second the next start happened and how. awakeS = time awake
// before this sleep (from the previous start). wakeS == 0 and how == 0: still asleep (never seen by a reader).
struct Entry {
    uint32_t sleepS;
    uint32_t wakeS;
    uint32_t awakeS;
    uint8_t how;        // Start of the start that ended the sleep
    uint8_t reserved[3];
};

static const uint8_t ENTRIES = 8;

// Plain data, no constructor: the content after power-on is random, begin() checks magic and the fields.
struct Record {
    uint32_t magic;
    uint32_t sleeps;        // sleeps entered since the record was started
    uint32_t wakesBus;      // starts that were a wake-up from sleep by the bus
    uint32_t startsOther;   // other starts with the record intact (restarts)
    uint32_t startS;        // RTC second of the current start
    uint32_t lastS;         // the latest RTC second the record has seen (to notice a clock that started again)
    uint8_t pending;        // 1 = noteSleep() was the last thing before the stop: the next start ends a sleep
    uint8_t head;           // next entry to write (0..ENTRIES-1)
    uint8_t count;          // entries in use (0..ENTRIES)
    uint8_t clockResets;    // the RTC clock went backwards between starts (saturates at 255)
    Entry e[ENTRIES];
};

static const uint32_t MAGIC = 0x534C4731UL;   // "SLG1"

inline bool valid(const Record& r) {
    return r.magic == MAGIC && r.head < ENTRIES && r.count <= ENTRIES && r.pending <= 1;
}

// Called once at program start. nowS = RTC seconds. Starts a fresh record when it is not valid
// (power-on: random content). Returns true when the record was fresh.
inline bool begin(Record& r, uint32_t nowS, Start how) {
    bool fresh = false;
    if (!valid(r)) {
        memset(&r, 0, sizeof(r));
        r.magic = MAGIC;
        fresh = true;
    } else {
        if (nowS < r.lastS && r.clockResets < 255) r.clockResets++;
        if (how == START_BUS) r.wakesBus++;
        else r.startsOther++;
        if (r.pending) {
            Entry& x = r.e[r.head];
            x.wakeS = nowS;
            x.how = (uint8_t)how;
            r.head = (uint8_t)((r.head + 1) % ENTRIES);
            if (r.count < ENTRIES) r.count++;
        }
    }
    r.pending = 0;
    r.startS = nowS;
    r.lastS = nowS;
    return fresh;
}

// Called right before deep sleep starts (nothing runs after it).
inline void noteSleep(Record& r, uint32_t nowS) {
    if (!valid(r)) return;
    Entry& x = r.e[r.head];
    x.sleepS = nowS;
    x.wakeS = 0;
    x.awakeS = nowS >= r.startS ? nowS - r.startS : 0;
    x.how = 0;
    r.sleeps++;
    r.pending = 1;
    r.lastS = nowS;
}

inline const char* howText(uint8_t how) {
    return how == START_BUS ? "bus" : how == START_OTHER ? "restart" : "?";
}

// Line i of the "sleeplog" answer (0 = summary, 1..count = sleeps oldest first, count+1 = now). Returns false
// past the last line. Every line starts with "[sleep] " and ends with '\n'.
inline bool formatLine(const Record& r, uint32_t nowS, uint8_t i, char* buf, size_t n) {
    if (!valid(r)) {
        if (i != 0) return false;
        snprintf(buf, n, "[sleep] log not available\n");
        return true;
    }
    if (i == 0) {
        snprintf(buf, n,
                 "[sleep] sleeps=%lu wake-ups by bus=%lu restarts=%lu clock-resets=%u rtc=%lus"
                 " (since power loss; RTC clock, a few %% off)\n",
                 (unsigned long)r.sleeps, (unsigned long)r.wakesBus, (unsigned long)r.startsOther,
                 (unsigned)r.clockResets, (unsigned long)nowS);
        return true;
    }
    if (i <= r.count) {
        const uint8_t idx = (uint8_t)((r.head + ENTRIES - r.count + (i - 1)) % ENTRIES);
        const Entry& x = r.e[idx];
        const uint32_t slept = x.wakeS >= x.sleepS ? x.wakeS - x.sleepS : 0;
        const uint32_t ago = nowS >= x.wakeS ? nowS - x.wakeS : 0;
        snprintf(buf, n, "[sleep] #%u awake %lus, then slept %lus, woke by %s %lus ago\n", (unsigned)i,
                 (unsigned long)x.awakeS, (unsigned long)slept, howText(x.how), (unsigned long)ago);
        return true;
    }
    if (i == r.count + 1) {
        snprintf(buf, n, "[sleep] now awake %lus (last %u of %lu sleeps shown)\n",
                 (unsigned long)(nowS >= r.startS ? nowS - r.startS : 0), (unsigned)r.count,
                 (unsigned long)r.sleeps);
        return true;
    }
    return false;
}

}  // namespace sleeplog
