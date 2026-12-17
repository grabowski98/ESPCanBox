// Host test: the experimental Raise (VW) radio protocol, lib/radio_raise. Expected bytes are written by hand from
// the frame layout in protocol_raise.h (2E CMD LEN DATA CHK, CHK = 0xFF - low byte of the sum of CMD, LEN, DATA).
//   radio_raise
#include <cstdio>
#include <cstring>

#include "protocol_raise.h"
#include "vehicle_signals.h"

namespace {

int g_bad = 0;

void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) g_bad++;
}

bool bytesAre(const RadioFrame& f, const uint8_t* want, size_t n) {
    uint8_t out[RADIO_TX_MAX_BYTES];
    const size_t got = kRadioRaise.encodeFrame(f, out, sizeof(out));
    return got == n && std::memcmp(out, want, n) == 0;
}

}  // namespace

int main() {
    const RadioProtocol& p = kRadioRaise;
    check(std::strcmp(p.id, "raise") == 0 && p.uartBaud == 38400 && p.experimental && p.title,
          "table: id raise, 38400 baud, experimental, described");
    check(!p.sendAck && p.encodePower == nullptr && p.encodeParking == nullptr && p.encodeVersion == nullptr,
          "table: no acknowledgement, no power, parking or version frame");

    // Keys.
    check(p.keyCode(vehicle::KeyId::VOLUME_UP) == 0x01 && p.keyCode(vehicle::KeyId::VOLUME_DOWN) == 0x02 &&
              p.keyCode(vehicle::KeyId::NEXT) == 0x03 && p.keyCode(vehicle::KeyId::PREV) == 0x04 &&
              p.keyCode(vehicle::KeyId::PHONE) == 0x05 && p.keyCode(vehicle::KeyId::MUTE) == 0x06 &&
              p.keyCode(vehicle::KeyId::SOURCE) == 0x07,
          "key codes 01..07");
    check(p.keyCode(vehicle::KeyId::NAV) == 0 && p.keyCode(vehicle::KeyId::MIC_MUTE) == 0 &&
              p.keyCode(vehicle::KeyId::MOON) == 0,
          "keys without a Raise code are not sent");
    RadioFrame f;
    RadioKeyEvent e;
    e.code = 0x01;
    e.state = 1;
    check(p.encodeKey(e, f), "key frame built");
    // 2E 20 02 01 01 CHK: 20+02+01+01 = 24 -> FF-24 = DB
    const uint8_t volUp[] = {0x2E, 0x20, 0x02, 0x01, 0x01, 0xDB};
    check(bytesAre(f, volUp, sizeof(volUp)), "volume + pressed = 2E 20 02 01 01 DB");
    e.state = 0;
    p.encodeKey(e, f);
    const uint8_t volUpRel[] = {0x2E, 0x20, 0x02, 0x01, 0x00, 0xDC};
    check(bytesAre(f, volUpRel, sizeof(volUpRel)), "volume + released = 2E 20 02 01 00 DC");
    e.state = 2;
    p.encodeKey(e, f);
    check(f.data[1] == 1, "held (2) is sent as pressed (1)");

    // Doors.
    vehicle::DoorState d;
    vehicle::VehicleSettings s;
    check(!p.encodeCarState(d, s, false, f), "doors unknown: no frame");
    d.valid = true;
    d.open = vehicle::DOOR_DRIVER | vehicle::DOOR_BOOT;
    check(p.encodeCarState(d, s, false, f), "doors frame built");
    // 2E 41 02 01 11 CHK: 41+02+01+11 = 55 -> AA
    const uint8_t doors[] = {0x2E, 0x41, 0x02, 0x01, 0x11, 0xAA};
    check(bytesAre(f, doors, sizeof(doors)), "driver + boot = 2E 41 02 01 11 AA");
    p.encodeCarState(d, s, true, f);
    check(f.data[1] == 0x12, "side swap: driver door reported as front right");
    d.open = vehicle::DOOR_REAR_LEFT | vehicle::DOOR_REAR_RIGHT | vehicle::DOOR_PASSENGER;
    p.encodeCarState(d, s, false, f);
    check(f.data[1] == 0x0E, "front right + both rear = 0E");

    // Parser: a valid frame, a bad checksum, a timeout in the middle, a too long frame.
    RadioRxParser& rx = *p.rxParser;
    RadioFrame got;
    int frames = 0;
    for (uint8_t b : volUp) frames += rx.feed(b, 100, got) == RadioRxParser::FRAME;
    check(frames == 1 && got.cmd == 0x20 && got.len == 2 && got.data[0] == 1 && got.data[1] == 1, "parser: valid frame");
    const uint8_t bad[] = {0x2E, 0x20, 0x02, 0x01, 0x01, 0xDA};
    frames = 0;
    for (uint8_t b : bad) frames += rx.feed(b, 200, got) == RadioRxParser::FRAME;
    check(frames == 0 && rx.stats().badChecksum == 1, "parser: bad checksum counted, no frame");
    frames = 0;
    rx.feed(0x2E, 300, got);
    rx.feed(0x20, 300, got);
    for (size_t i = 0; i < sizeof(doors); i++) frames += rx.feed(doors[i], 400, got) == RadioRxParser::FRAME;
    check(frames == 1 && got.cmd == 0x41, "parser: a frame cut by a 100 ms pause is dropped, the next one is read");
    frames = 0;
    const uint8_t noise[] = {0x55, 0x00};
    for (uint8_t b : noise) frames += rx.feed(b, 500, got) == RadioRxParser::FRAME;
    for (uint8_t b : doors) frames += rx.feed(b, 500, got) == RadioRxParser::FRAME;
    check(frames == 1 && got.cmd == 0x41 && got.data[1] == 0x11, "parser: noise before the header is skipped, the frame is read");

    // Frames from the radio are only counted.
    RadioInfo info;
    p.decodeRadioFrame(got, info);
    check(info.unknownCount == 1, "frame from the radio: counted as unknown, nothing used");

    std::printf("%d failures\n", g_bad);
    return g_bad ? 1 : 0;
}
