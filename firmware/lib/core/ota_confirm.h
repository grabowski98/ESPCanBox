// What to do with a freshly uploaded program that awaits confirmation (bootloader state PENDING), without hardware:
// confirm it, go back to the previous one, or keep counting. Flash side: src/net/ota.cpp.
// Test on a PC: test_host/ota_rollback.cpp.
#pragma once
#include <stdint.h>
#include <string.h>

namespace otaconfirm {

// ---------- network condition ----------

// A new program without a working network could not be fixed without a cable, so it goes back. A network that is off on
// purpose says nothing about the new program: switched off by the user ("wifi off"), or held after crash restarts of
// an earlier program. In the held state USB is the only way to repair, so a repair over USB must stay.
inline bool networkAccepted(bool serving, bool userEnabled, bool heldAfterCrashes) {
    return serving || !userEnabled || heldAfterCrashes;
}

// ---------- decision at the start (setup) ----------

enum class Boot : uint8_t {
    NONE = 0,    // the program does not await confirmation
    ROLLBACK,    // drivers or network module did not come up: back to the previous program
    CONFIRM,     // uploaded with consent to a mode change: confirm at once, the previous mode must not come back by itself
    COUNTDOWN,   // the normal countdown (Countdown below)
};

inline Boot atBoot(bool pending, bool driversOk, bool modeMark) {
    if (!pending) return Boot::NONE;
    if (!driversOk) return Boot::ROLLBACK;
    return modeMark ? Boot::CONFIRM : Boot::COUNTDOWN;
}

// Mode-change mark in the settings memory: the first 8 bytes of the ELF hash of the target program as hex text.
// Valid only for that program.
const uint8_t MARK_LEN = 16;
inline bool markMatches(const char* stored, const char* runningElf) {
    return stored != nullptr && runningElf != nullptr && strlen(runningElf) == MARK_LEN && strcmp(stored, runningElf) == 0;
}

// ---------- decision in the main loop ----------

enum class Action : uint8_t { WAIT = 0, CONFIRM, ROLLBACK };

class Countdown {
public:
    Countdown(uint32_t confirmAfterMs, uint32_t netTimeoutMs) : after_(confirmAfterMs), timeout_(netTimeoutMs) {}

    void start(uint32_t nowMs) {
        boot_ = nowMs;
        last_ = nowMs;
        held_ = 0;
    }

    // Every loop pass. 'carBusy' = reverse or sensors: no flash write, the time does not count towards the rollback.
    // 'accOn' = the radio has ACC: the confirmation may be written, but the time does not count towards the rollback
    // and there is no rollback (it restarts the device, which would remove power from the radio while driving).
    Action poll(uint32_t nowMs, bool netAccepted, bool carBusy, bool accOn) {
        const uint32_t dt = nowMs - last_;
        last_ = nowMs;
        if (carBusy || accOn) held_ += dt;
        if (carBusy) return Action::WAIT;
        const uint32_t since = sinceBoot(nowMs);
        if (netAccepted) return since >= after_ ? Action::CONFIRM : Action::WAIT;
        const uint32_t counted = since > held_ ? since - held_ : 0;
        return !accOn && counted > timeout_ ? Action::ROLLBACK : Action::WAIT;
    }

    uint32_t sinceBoot(uint32_t nowMs) const {
        const int32_t since = (int32_t)(nowMs - boot_);
        return since < 0 ? 0 : (uint32_t)since;
    }

private:
    uint32_t after_, timeout_;
    uint32_t boot_ = 0, last_ = 0, held_ = 0;
};

}  // namespace otaconfirm
