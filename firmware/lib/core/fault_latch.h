// Counter of crash restarts that holds the network back (src/net/net.cpp keeps it in RTC memory). No hardware here.
// Test: test_host/net_policy.cpp.
//
// The reset reason does not say WHICH program crashed. A new program that crashes at its first start is dropped by
// the bootloader, and the previous one starts with the reset reason "crash" of the other. Counted against it, two
// failed updates in five minutes left a healthy program with Wi-Fi held (audit 23.12.2026). So the program that
// switches notes its own slot (noteSwitch), and when that same slot starts again after a crash, the crash belonged
// to the rejected program and is not counted. Only the first start after the switch is excused.
#pragma once
#include <stdint.h>

struct FaultLatch {
    uint32_t magic;
    uint8_t count;         // crash restarts since power-on
    uint8_t blocked;       // 1 = network held back
    uint8_t switched;      // 1 = a program switch was made and its result is not known yet
    uint8_t reserved;
    uint32_t switchedFrom; // flash address of the slot that made the switch

    static const uint32_t MAGIC = 0x46415532;   // "FAU2" ("FAU1" until 2.5.2: shorter record)

    void clear() {
        count = 0;
        blocked = 0;
    }
    void noteSwitch(uint32_t slot) {
        switched = 1;
        switchedFrom = slot;
    }
    // Once at every start. 'crash' = the last reset was a panic or a watchdog; 'slot' = address of the running slot.
    void atBoot(bool powerOn, bool crash, uint32_t slot, uint8_t maxCrashes) {
        if (magic != MAGIC || powerOn) {        // random content after power-on
            magic = MAGIC;
            clear();
            switched = 0;
            reserved = 0;
            switchedFrom = 0;
        }
        const bool rejected = switched == 1 && switchedFrom == slot;   // back where the switch was made
        if (rejected) switched = 0;
        if (crash && !rejected && count < 255) count++;
        if (count >= maxCrashes) blocked = 1;
    }
};
