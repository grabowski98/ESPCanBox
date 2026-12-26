// Host test: the "[profile] radios:" line of the console command "profile" (src/console_cmds.cpp printProfile) is
// built in a 200 byte buffer without a length check. The longest possible list must fit: every radio protocol of the
// program plus an own one (RADIO=CUSTOM) with the longest name "profile set" accepts (ID_MAX - 1 characters).
// A new protocol goes into the list below, as in src/profile_select.cpp.
//
// Run: bash tools/run_host_tests.sh
#include <cstdio>
#include <cstring>

#include "profile_choice.h"
#include "protocol_none.h"
#include "protocol_raise.h"
#include "protocol_xp.h"

int main() {
    char own[profchoice::ID_MAX];
    std::memset(own, 'x', sizeof(own) - 1);
    own[sizeof(own) - 1] = 0;
    const char* const ids[] = {own, kRadioXp.id, kRadioRaise.id, kRadioNone.id};
    const size_t LINE = 200;                                  // char line[200] in printProfile
    const size_t LIMIT = LINE - 100;                          // room left for the text after the list and new protocols
    size_t n = std::strlen("[profile] radios:");
    bool named = true;
    for (const char* id : ids) {
        named = named && std::strlen(id) < profchoice::ID_MAX;
        n += 1 + std::strlen(id);
    }
    std::printf("longest list: %u of %u characters\n", (unsigned)n, (unsigned)(LINE - 1));
    const bool ok = named && n < LIMIT;
    std::printf("%s  the longest list of radio protocols fits with room to spare\n", ok ? "OK  " : "FAIL");
    return ok ? 0 : 1;
}
