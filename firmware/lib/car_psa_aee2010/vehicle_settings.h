// Vehicle settings (personalisation) of the PSA AEE2010 car: the language table, the settings item table
// and the pure logic of the setting change frames 15B / 1A9 (used by settings_changer.h).
// Reading the settings for the radio is psa::decodeSettings (psa_signals.h) -> car-neutral
// vehicle::VehicleSettings; the XP frames 38 / 3C are built from it in lib/radio_xp/xp_signals.h.
// The former XP-format functions update38 / features361 are kept as a reference for the tests in
// lib/app/xp_settings.h.
//
// CAN bytes in comments are counted from 1, bits 7..0 (notation "5.7" = byte 5 bit 7), as in settings-map.md.
// No hardware and no Arduino framework header.
#pragma once
#include <stdint.h>

#include "car_state.h"
#include "vehicle_signals.h"

namespace vset {

// Language code of the car (frame 260 bits 1.6-1.2) -> position in the reference radio's language list
// (vehicle::SettingId::LANGUAGE). Only Polish is in the table (measured). 0xFF = code not in the table
// (the previous value stays).
uint8_t radioLanguage(uint8_t psa);

// ====================== Settings table and pure logic of frame 15B ======================
// Everything below is hardware-free functions: they compute bytes and transmit nothing. The program has
// no function that transmits on CAN (tools/check_no_can_tx.sh). build15B is called by the tests, the
// console command "vset" (Decoder::formatSettingRow) and by SettingsChanger (settings_changer.h),
// which in a build without transmit hardware ends every command with a refusal.
// Table and groups: numbers and names recorded 2026-11-19, 15B fields 2026-11-17 / 18 (sources per constant:
// radios/xp-simple-soft/provenance.md).

enum class Kind : uint8_t {
    SENDABLE,        // groups A-C: field of frame 15B known; sendable when enabled in the mask and the car has the feature
    FIXED_REFUSE,    // group D: field known only from a description, or the car lacks the feature; refusal fixed in code
    KNOWN_BLOCKED,   // 80 05, 80 0C: "button" in frame 1A9 (toggles the state); since 2026-11-18 sendable through buildButton
    NO_FRAME,        // group E: no known frame
};

struct SettingDef {
    uint8_t id;          // number from radio command 80
    const char* name;    // text from the radio screen without Polish diacritics (console)
    Kind kind;
    uint8_t minValue;    // smallest command value (for 09: 1, the radio sends 1-4)
    uint8_t maxValue;    // largest command value
    // Bit of frame 361 "the car has this feature": featByte = byte number from 1 (0 = assignment unknown,
    // no condition), featMask = bit mask. Assignments from radios/xp-simple-soft/provenance.md.
    uint8_t featByte;
    uint8_t featMask;
    const char* note;    // "measured" (measured) / "state 17.11" (state 2026-11-17) / "code+description" (code+description) / "description only" (description only) / "frame 1A9" (frame 1A9) / "no frame" (no frame)
};
const SettingDef* find(uint8_t id);   // nullptr = number not in the table
uint8_t count();
const SettingDef& at(uint8_t i);      // i < count()

// Mask of enabled items: the bit whose number equals the item number (item 01 = bit 1).
// By default only the measured item (parking assistant). Applies only to SENDABLE items.
const uint32_t ENABLED_DEFAULT = 1UL << 0x01;
// Mask of all items that can be enabled at all (Kind::SENDABLE). No mask enables items of groups D
// and E: the refusal is a constant in code.
uint32_t sendableMask();
// Mask read from storage: only the bits of SENDABLE items are kept.
inline uint32_t sanitizeMask(uint32_t stored) { return stored & sendableMask(); }
// Command "vset on NN" / "vset off NN": new mask in 'out'. For any result other than OK, 'out' = 'mask'.
enum class MaskResult : uint8_t {
    OK,
    UNKNOWN_ID,      // number not in the table
    NOT_SENDABLE,    // item from group D or E: it cannot be enabled
};
MaskResult maskChange(uint32_t mask, uint8_t id, bool on, uint32_t& out);
const uint32_t FRESH_260_MS = 1500;   // 260 arrives every 500 ms: older than 1.5 s = we do not assemble 15B

enum class Refuse : uint8_t {
    OK,
    UNKNOWN_ID,            // number not in the table
    NO_FRAME_FOR_ID,       // Kind::NO_FRAME
    BLOCKED_OTHER_FRAME,   // Kind::KNOWN_BLOCKED: frame known (1A9), transmission blocked until measured
    FIXED_REFUSE,          // Kind::FIXED_REFUSE
    DISABLED_BY_MASK,
    BAD_VALUE,             // value outside minValue..maxValue
    NO_361,                // the item has a condition from frame 361, and that frame has not arrived yet or is too short
    NO_FEATURE,            // "the car lacks the feature": bit of frame 361 for this item = 0
    NO_260,
    STALE_260,             // 260 older than FRESH_260_MS
    BAD_LEN_260,           // length other than 7
    INVALID_260,           // 2.2 = 0 or byte 7 != 0 or bits 6.1-6.0 != 0 (a state never seen in recordings)
    NO_STATE,              // button item (1A9): no fresh state frame (126 / 227) from the bus, or ignition just on
};
const char* refuseName(Refuse r);     // short console text, no Polish diacritics

// Pure function: bytes of frame 15B for one radio command (80 id value).
// Formula (settings-map.md, section "Changing a setting (measured)"): 00, b2..b5 from frame 260, b6 & F4, 00, 00
// and one field changed. Byte 1 = 00 (language and units validity bit cleared), bit 6.3 (tyre calibration
// request) always 0. On refusal 'out' is zeroed.
Refuse build15B(const RawFrame& f260, const RawFrame& f361, uint32_t nowMs, uint8_t id, uint8_t value,
                uint32_t enabledMask, uint8_t out[8]);
// Mask of bits of 260 / 15B (bytes 2..6, mask[0] = byte 2) that the command (id) may change.
// All zeros for items other than SENDABLE.
void fieldMask(uint8_t id, uint8_t mask[5]);
// Item state read from frame 260, in radio command units (e.g. 09: 1-4; 0F: 1 = all
// doors, i.e. bit 3.6 = 0; 06 / 07: 0 = off, 1-3 = duration). false = no frame 260 of length 7
// or the item has no field in 260.
bool stateOf(const RawFrame& f260, uint8_t id, uint8_t& value);
// Whether 260 already shows the state requested by the command (id, value). SENDABLE items only; handles the
// inverted field (0F) and multi-bit fields (06, 07: for value 0 only the enable bit counts).
bool accepted(const RawFrame& f260, uint8_t id, uint8_t value);

// ====================== Button items: frame 1A9 (design decision 2026-11-18) ======================
// Two items of the radio screen have no field in 15B: in the car they are toggled by "pressing a screen button",
// i.e. ONE frame 1A9 with one bit. The frame TOGGLES the state (does not set it), so before sending
// the state from the bus must be known, and nothing is sent when the car already has what the radio wants. No repetitions.
//   80 05 parking sensors:     1A9 = 00 7F FF 04 FF 00 10 00, state 126 byte 1 bits 4-3 (sound and visual
//         inhibition, PSA-RE PARKING_AID_COMMAND): 18 = off, 00 = on (measurement: Simple Soft box recording from
//         2026-11-10, 4 presses and 4 reactions of the car; 126 stayed 18 through ignition off and on, 19.11.2026).
//         Until 2.0.0-beta.1 the state came from 227 byte 1 bit 6 (button LED), which shows a wrong value for
//         about 95 ms after ignition on and has a 3 s lamp test (centralka_can_20261119_150048.log 487.68 s);
//   80 0C blind spot:          1A9 = 00 7F FF 20 FF 00 10 00, state 227 byte 3 bit 0 (same recording).
// For both items there is no state during the first IGNITION_SETTLE_MS after the ignition comes on (refusal
// NO_STATE, nothing sent): the lamp test of 227 lasts 3.0 s.
// 80 0D (Start/Stop) is NOT a button item: no 1A9 content for it was ever recorded on this car (Kind::NO_FRAME).
// Its state (3E1 byte 4) is only read for the radio screen (psa::decodeSettings).
// Value 1 = the same polarity as the radio data (psa::decodeSettings, psa_signals.h; for 05: 1 = sensors off,
// LED lit), so the value from the radio command is compared with it directly. What the radio is told for 05
// still comes from 227 (unchanged).
const uint32_t ID_BUTTONS = 0x1A9;
const uint32_t FRESH_227_MS = 1500;   // 227 every 500 ms
const uint32_t FRESH_126_MS = 1500;   // 126 every 500 ms
// After ignition on: 227 lamp test plus a margin. Measured 20.11.2026: the 227 byte 1 lamp is lit 2.8-3.0 s and
// starts ~100 ms BEFORE 0F6 = 88, so counted from 0F6 only 0.5-0.8 s of margin is left. Do not shorten.
const uint32_t IGNITION_SETTLE_MS = 3500;
bool isButton(uint8_t id);            // item of Kind::KNOWN_BLOCKED
// The ignition came on (or the first 0F6 with ignition on after startup or after a 2 s gap) less than
// IGNITION_SETTLE_MS ago. false when no such moment was seen.
bool ignitionJustOn(const CarState& car, uint32_t nowMs);
// Blind spot (0C) LED 227 byte 3 bit 0 is cleared about 40 ms after reverse is engaged and returns about 40 ms
// after it is released (measured, can_20261111_151209.log, all 20 reverse cycles, e.g. 504.224 -> 504.265 s and
// 508.174 -> 508.215 s). So item 0C has no state while the last 0F6 shows reverse, and for
// REVERSE_SETTLE_MS after reverse was released.
const uint32_t REVERSE_SETTLE_MS = 500;     // after reverse released: 40 ms measured plus a margin
bool reverseMasksBlindSpot(const CarState& car, uint32_t nowMs);
// Parking sensors state from 126 byte 1 (bits 4-3): 18 -> 1 (off), 00 -> 0 (on), anything else -> false.
bool parkingInhibited(uint8_t byte1, uint8_t& value);
// State of a button item: 05 from frame 126, 0C from frame 227. false = no fresh frame from the bus (a pasted
// one does not count), a value of 126 other than 00 / 18, or the first IGNITION_SETTLE_MS after ignition on;
// for 0C also reverse engaged or released less than REVERSE_SETTLE_MS ago (reverseMasksBlindSpot).
bool buttonState(const CarState& car, uint32_t nowMs, uint8_t id, uint8_t& value);

// Release frame after a press (CAN_TX_1A9_RELEASE=1): 20 7F FF 00 FF 00 50 00, no button bit. Measured: the
// box's periodic 1A9 with ignition on (every ~204 ms, can_20261110_190421.log); a press replaced one periodic
// frame and the next periodic frame followed it. The box sent no separate release. Whether a press without a
// following byte-4 = 00 frame causes a later unwanted toggle is a hypothesis, not measured.
void releaseFrame(uint8_t out[8]);
// Bytes of frame 1A9 for a button item. Refusals: UNKNOWN_ID, FIXED_REFUSE (the item is not
// a button), DISABLED_BY_MASK, BAD_VALUE, NO_STATE. On refusal 'out' is zeroed.
Refuse buildButton(const CarState& car, uint32_t nowMs, uint8_t id, uint8_t value, uint32_t enabledMask,
                   uint8_t out[8]);

// ====================== Button LEDs of 227 shown on the radio screen ======================
// psa::decodeSettings copies two LED bits of frame 227 into the radio data: byte 1 bit 6 (parking sensors,
// "radar") and byte 3 bit 0 (blind spot). The LEDs do not always show the setting:
//   - reverse: byte 3 bit 0 is 0 from ~40 ms after reverse is engaged until ~40 ms after it is released
//     (can_20261111_191045.log 412.881 -> 412.921 s and 420.234 -> 420.271 s; can_20261110_190421.log 605.763 ->
//     605.803 s and 607.963 -> 608.003 s);
//   - ignition off: 0F6 byte 1 = 86 at 746.383 s, 227 byte 3 bit 0 = 0 at 746.427 s (can_20261111_191045.log)
//     and 0 for the whole time the ignition is off (can_20261111_190817.log 187.599 s);
//   - ignition on: lamp test of byte 1 bit 6 for ~3 s (centralka_can_20261119_150048.log 487.778 s, see
//     IGNITION_SETTLE_MS).
// Conditions of a 227 frame (buttonLedCondition):
//   SETTLED      fresh 0F6 with ignition byte 88 or 8E, reverse not engaged, at least BUTTON_LED_SETTLE_MS after
//                reverse was engaged or released and after any change of the ignition byte, at least
//                IGNITION_SETTLE_MS after ignition on;
//   PROVISIONAL  the same without the two ignition settle times (ignition on, no reverse edge nearby);
//   INVALID      anything else (ignition off or cranking, reversing, reverse edge, no fresh 0F6).
// holdButtonLeds: a SETTLED value is remembered and shown. Until the first SETTLED value of an item a
// PROVISIONAL one is remembered and shown too. Otherwise the remembered value stays. Before anything was
// remembered (device start-up) the decoded value passes unchanged, as up to 2.2.0: the frame 38 sent at the
// first 260 then carries the same bits as the box (settings_38 replay, golden_stream); marking the items
// unknown instead would put 0 ("off") into that frame. Only the radio data: buttonState (commands 80 05 /
// 80 0C) has its own rules above.
const uint32_t BUTTON_LED_SETTLE_MS = 500;   // the LED dips last 38-110 ms after a 0F6 edge, plus a margin
const uint32_t FRESH_0F6_LED_MS = 1500;      // 0F6 every 500 ms
enum class LedCondition : uint8_t { INVALID, PROVISIONAL, SETTLED };
LedCondition buttonLedCondition(const CarState& car, uint32_t nowMs);
struct ButtonLedHold {
    // Per item: 0 = nothing remembered, 1 = PROVISIONAL value, 2 = SETTLED value.
    uint8_t parkingLevel = 0;
    uint8_t parking = 0;
    uint8_t blindSpotLevel = 0;
    uint8_t blindSpot = 0;
};
// Call after psa::decodeSettings decoded a frame 227 into 's' (CarModel already holds the 0F6 state).
// Puts the value to show into 's' (see above) and updates 'h'.
void holdButtonLeds(const CarState& car, uint32_t nowMs, vehicle::VehicleSettings& s, ButtonLedHold& h);

}  // namespace vset
