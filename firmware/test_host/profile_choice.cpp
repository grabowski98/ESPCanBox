// Host test: the stored car / radio / bus speed choice (lib/core/profile_choice.h): parse, format, limits.
#include <cstdio>
#include <cstring>

#include "profile_choice.h"

namespace {

int g_bad = 0;

void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) g_bad++;
}

bool parses(const char* t, const char* car, const char* radio, uint32_t bitrate) {
    profchoice::Choice c;
    if (!profchoice::parse(t, c)) return false;
    return std::strcmp(c.car, car) == 0 && std::strcmp(c.radio, radio) == 0 && c.bitrate == bitrate;
}

bool rejects(const char* t) {
    profchoice::Choice c;
    std::strcpy(c.car, "keep");
    const bool r = !profchoice::parse(t, c);
    return r && std::strcmp(c.car, "keep") == 0;      // nothing written on a refusal
}

bool roundTrip(const char* t) {
    profchoice::Choice c;
    char out[profchoice::TEXT_MAX];
    return profchoice::parse(t, c) && profchoice::format(c, out, sizeof(out)) == std::strlen(t) &&
           std::strcmp(out, t) == 0;
}

}  // namespace

int main() {
    check(parses("psa_aee2010/xp", "psa_aee2010", "xp", 0), "car/radio");
    check(parses("vw_mqb/raise/125000", "vw_mqb", "raise", 125000), "car/radio/bitrate");
    check(parses("a/b/1000000", "a", "b", 1000000), "1 Mbit/s");
    check(parses("a/b/50000", "a", "b", 50000), "50 kbit/s");
    check(rejects(""), "empty");
    check(rejects("psa_aee2010"), "no radio");
    check(rejects("/xp"), "empty car");
    check(rejects("car/"), "empty radio");
    check(rejects("Car/xp"), "upper case");
    check(rejects("car x/xp"), "space");
    check(rejects("car/xp/"), "empty bit rate");
    check(rejects("car/xp/123"), "bit rate not in the list");
    check(rejects("car/xp/0125000"), "leading zero");
    check(rejects("car/xp/500000x"), "bit rate with a letter");
    check(rejects("car/xp/12500000"), "bit rate too long");
    check(rejects("car/xp/125000/1"), "fourth part");
    check(rejects("abcdefghijklmnopqrstuvwx/xp"), "car of 24 characters");
    check(parses("abcdefghijklmnopqrstuvw/xp", "abcdefghijklmnopqrstuvw", "xp", 0), "car of 23 characters");
    check(roundTrip("psa_aee2010/xp"), "round trip without bit rate");
    check(roundTrip("hyundai_kia/none/500000"), "round trip with bit rate");
    profchoice::Choice c;
    std::strcpy(c.car, "a");
    std::strcpy(c.radio, "b");
    c.bitrate = 123;
    char out[8];
    check(profchoice::format(c, out, sizeof(out)) == 0, "format refuses a bit rate not in the list");
    c.bitrate = 1000000;
    check(profchoice::format(c, out, sizeof(out)) == 0, "format refuses a too small buffer");
    check(profchoice::bitrateAllowed(125000) && !profchoice::bitrateAllowed(83333), "bit rate list");
    std::printf("%d failures\n", g_bad);
    return g_bad ? 1 : 0;
}
