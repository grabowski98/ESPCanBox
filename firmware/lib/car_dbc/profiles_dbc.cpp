// Experimental car profiles from public signal databases. EVERY profile here is unchecked with this firmware:
// the signals are copied from the named file, nothing else. Listen only (no transmit allow list), no 12 V outputs.
//
// Notation: S(id, start, length, motorola) is the DBC line "SG_ NAME : start|length@order" of frame 'id'
// (order "@0" = motorola true, "@1" = false); the comment names the signal as the source does. A Flag {S, v} is
// "raw value == v". Doors: front left = driver (the sources describe left-hand drive cars).
//
// Bus speed: a .dbc file does not state it. Where the source does not say it either, the speed is marked
// "assumed" and can be changed in the panel ("Car and radio", bus speed) without a new build.
// Sources (licences in THIRD_PARTY.md):
//   opendbc  https://github.com/commaai/opendbc, files opendbc/dbc/..., MIT, Copyright (c) 2020, Comma.ai, Inc.
//   PSA-RE   https://github.com/prototux/PSA-RE, files buses/AEE2004.full/LS.CONF/<ID>.yml, Apache-2.0
//            (bit notation 'byte.bit', byte 1 = first data byte, bit 7 = most significant; converted to DBC numbering).
#include "profiles_dbc.h"

#include "dbc_profile.h"
#include "dbc_signal.h"

namespace {

using dbccar::DbcSpec;
using dbccar::Flag;
using vehicle::KeyId;
using vehicle::KeyMapEntry;

constexpr DbcSignal S(uint16_t id, uint8_t start, uint8_t len, bool motorola) {
    return DbcSignal{id, start, len, motorola};
}
constexpr DbcSignal NONE = DbcSignal{0, 0, 0, false};
constexpr Flag NO_FLAG = Flag{NONE, 0};

// ---------------- PSA AEE2004 (Peugeot / Citroen about 2004-2010), PSA-RE LS.CONF ----------------
// 0F6 REVERSE_STATUS '8.7' (1 = engaged); 220 FRONT_LEFT/FRONT_RIGHT/REAR_LEFT/REAR_RIGHT_DOOR_STATUS '1.7'..'1.4',
// TRUNK_STATUS_USER '1.3' (1 = open); 128 LOW_BEAM '5.6'; 0B6 SPEED '3.7-4.0' x0.01 km/h;
// 0F6 EXTERNAL_FILTERED_TEMPERATURE '7.7-7.0' x0.5 -40 C.
constexpr DbcSpec PSA2004 = {
    {S(0x0F6, 63, 1, true), 1},
    {{S(0x220, 7, 1, true), 1}, {S(0x220, 6, 1, true), 1}, {S(0x220, 5, 1, true), 1}, {S(0x220, 4, 1, true), 1},
     {S(0x220, 3, 1, true), 1}},
    {S(0x128, 38, 1, true), 1},
    S(0x0B6, 23, 16, true), 1, 1,
    S(0x0F6, 55, 8, true), 1, 1, -80,
};
// 0F6 MAIN_STATUS '1.4-1.3' (0 off, 1 ignition on, 2 starter) and POWERTRAIN_STATUS '1.1-1.0' (2 engine running).
constexpr DbcSignal PSA2004_MAIN = S(0x0F6, 4, 2, true);
constexpr DbcSignal PSA2004_ENGINE = S(0x0F6, 1, 2, true);

bool psa2004Body(const CanFrame& f, vehicle::BodyState& out) {
    bool have = false;
    if (!dbccar::decodeBody(PSA2004, f, out, have)) return false;
    // The same frame 0F6 carries the ignition: decodeBody gave the reverse with ignition OFF.
    const uint32_t mainStatus = dbc::raw(f, PSA2004_MAIN);
    const uint32_t engine = dbc::raw(f, PSA2004_ENGINE);
    out.ignitionRaw = f.data[0];
    if (mainStatus == 0) out.ignition = vehicle::Ignition::OFF;
    else if (mainStatus == 1) out.ignition = engine == 2 ? vehicle::Ignition::ENGINE : vehicle::Ignition::ON;
    else out.ignition = vehicle::Ignition::TRANSITION;    // 2 = starter, 3 = not named by the source
    return true;
}

// 21F (PSA-RE RADIO_REMOTE): SEEK_UP '1.7', SEEK_DOWN '1.6', VOL_UP '1.3', VOL_DOWN '1.2', SRC '1.1'.
// Volume as in the reference profile AEE2010 (same frame): both bits at once = mute.
const KeyMapEntry PSA2004_KEYS[] = {
    {0x21F, 0, 0x0C, 0x08, KeyId::VOLUME_UP},
    {0x21F, 0, 0x0C, 0x04, KeyId::VOLUME_DOWN},
    {0x21F, 0, 0x0C, 0x0C, KeyId::MUTE},
    {0x21F, 0, 0x80, 0x80, KeyId::NEXT},
    {0x21F, 0, 0x40, 0x40, KeyId::PREV},
    {0x21F, 0, 0x02, 0x02, KeyId::SOURCE},
};

// ---------------- PSA AEE2010, HS bus (opendbc psa_aee2010_r3.dbc) ----------------
// 412 Dat_BSI: P103_Com_bRevGear 2|1@1, DRIVER_DOOR 51|1@0, PASSENGER_DOOR 52|1@0.
constexpr DbcSpec PSA2010HS = {
    {S(0x412, 2, 1, false), 1},
    {{S(0x412, 51, 1, true), 1}, {S(0x412, 52, 1, true), 1}, NO_FLAG, NO_FLAG, NO_FLAG},
    NO_FLAG,
    S(0x38D, 7, 16, true), 1, 1,          // HS2_DYN_ABR_38D VITESSE_VEHICULE_ROUES 7|16@0 x0.01 km/h
    S(0x5B2, 16, 8, false), 1, 1, -80,    // Contexte1_5B2 P146_Com_tEnvT 16|8@1 x0.5 -40 C
};

// ---------------- Volkswagen MQB (opendbc vw_mqb.dbc) ----------------
// 65A BCM_01 BCM1_Rueckfahrlicht_Schalter 30|1@1 (reverse light switch); 3DB Gateway_72: ZV_FT_offen 26 (driver),
// ZV_BT_offen 24 (passenger), ZV_HFS_offen 20 (rear, driver side), ZV_HBFS_offen 21 (rear, passenger side),
// ZV_HD_offen 30 (boot lid), all @1; 3D5 Licht_Anf_01 BCM1_Abblendlicht_Anf 15|1@1 (low beam request);
// 0FD ESP_21 ESP_v_Signal 32|16@1 x0.01 km/h; 6B7 Kombi_02 KBI_Aussen_Temp_gef 56|8@1 x0.5 -50 C.
constexpr DbcSpec VW_MQB = {
    {S(0x65A, 30, 1, false), 1},
    {{S(0x3DB, 26, 1, false), 1}, {S(0x3DB, 24, 1, false), 1}, {S(0x3DB, 20, 1, false), 1},
     {S(0x3DB, 21, 1, false), 1}, {S(0x3DB, 30, 1, false), 1}},
    {S(0x3D5, 15, 1, false), 1},
    S(0x0FD, 32, 16, false), 1, 1,
    S(0x6B7, 56, 8, false), 1, 1, -100,
};

// ---------------- Volkswagen PQ35 / PQ46 (opendbc vw_pq.dbc) ----------------
// 390 Gate_Komf_1 GK1_Rueckfahr 28|1@1, GK1_Abblendlicht 48|1@1; 470 BSG_Kombi Fahrertuer_geoeffnet 8,
// Beifahrertuer_geoeffnet 9, Tuer_hinten_links_geoeffnet 10, Tuer_hinten_rechts_geoeffnet 11 (@1); Heckdeckel_geoeffnet 13 (boot, @1);
// 1A0 Bremse_1 BR1_Rad_kmh 17|15@1 x0.01 km/h; 420 Kombi_2 Aussentemperatur_gefiltert 8|8@1 x0.5 -50 C.
constexpr DbcSpec VW_PQ = {
    {S(0x390, 28, 1, false), 1},
    {{S(0x470, 8, 1, false), 1}, {S(0x470, 9, 1, false), 1}, {S(0x470, 10, 1, false), 1},
     {S(0x470, 11, 1, false), 1}, {S(0x470, 13, 1, false), 1}},   // 13 = Heckdeckel_geoeffnet (boot)
    {S(0x390, 48, 1, false), 1},
    S(0x1A0, 17, 15, false), 1, 1,
    S(0x420, 8, 8, false), 1, 1, -100,
};

// ---------------- Hyundai / Kia, CAN (not CAN FD) (opendbc generator/hyundai/hyundai_can.dbc) ----------------
// 367 LVR12 CF_Lvr_Gear 32|4@1, value 7 = "R"; 541 CGW1 CF_Gway_HeadLampLow 31|1@1; 52A CLU15 CF_Clu_VehicleSpeed
// 0|8@1 x1 (km/h; the .dbc gives no unit). Doors and steering wheel buttons: the file has them as 2-bit
// switches without a value table (which value means open / pressed is not stated), so they are left out.
constexpr DbcSpec HYUNDAI = {
    {S(0x367, 32, 4, false), 7},
    {NO_FLAG, NO_FLAG, NO_FLAG, NO_FLAG, NO_FLAG},
    {S(0x541, 31, 1, false), 1},
    S(0x52A, 0, 8, false), 100, 1,
    NONE, 0, 1, 0,
};

// ---------------- Toyota / Lexus 2017+ (opendbc generator/toyota/_toyota_2017.dbc) ----------------
// 3BC GEAR_PACKET GEAR 13|6@0, value 16 = "R"; 620 BODY_CONTROL_STATE DOOR_OPEN_FL 45, DOOR_OPEN_FR 44,
// DOOR_OPEN_RL 42, DOOR_OPEN_RR 43 (@0; no boot signal); 622 LIGHT_STALK LOW_BEAM 29|1@0; 0B4 SPEED SPEED 47|16@0 x0.01 km/h.
constexpr DbcSpec TOYOTA = {
    {S(0x3BC, 13, 6, true), 16},
    {{S(0x620, 45, 1, true), 1}, {S(0x620, 44, 1, true), 1}, {S(0x620, 42, 1, true), 1},
     {S(0x620, 43, 1, true), 1}, NO_FLAG},
    {S(0x622, 29, 1, true), 1},
    S(0x0B4, 47, 16, true), 1, 1,
    NONE, 0, 1, 0,
};

// ---------------- Honda / Acura (opendbc generator/honda/_honda_common.dbc) ----------------
// 405 DOORS_STATUS DOOR_OPEN_FL 37, DOOR_OPEN_FR 38, DOOR_OPEN_RL 39, DOOR_OPEN_RR 40, TRUNK_OPEN 41 (@0);
// 37B STALK_STATUS_2 LOW_BEAMS 35|1@0; 309 CAR_SPEED CAR_SPEED 7|16@0 x0.01 kph. No reverse signal in this file.
constexpr DbcSpec HONDA = {
    NO_FLAG,
    {{S(0x405, 37, 1, true), 1}, {S(0x405, 38, 1, true), 1}, {S(0x405, 39, 1, true), 1},
     {S(0x405, 40, 1, true), 1}, {S(0x405, 41, 1, true), 1}},
    {S(0x37B, 35, 1, true), 1},
    S(0x309, 7, 16, true), 1, 1,
    NONE, 0, 1, 0,
};

// ---------------- Mazda 2017+ (opendbc mazda_2017.dbc) ----------------
// 43E DOORS FL 37, FR 36, BL 35, BR 34, LEFTGATE 32 (@0); 202 ENGINE_DATA SPEED 23|16@0 x0.01 kph;
// 420 CHECK_AND_TEMP OUTDOOR_TEMP 63|8@0 x0.25 -63 C. 228 GEAR GEAR 2|3@0 (VAL_ 2 = R). No lights signal in this file.
constexpr DbcSpec MAZDA = {
    {S(0x228, 2, 3, true), 2},            // GEAR 2|3@0, VAL_ 1 P 2 R 3 N 4 D
    {{S(0x43E, 37, 1, true), 1}, {S(0x43E, 36, 1, true), 1}, {S(0x43E, 35, 1, true), 1},
     {S(0x43E, 34, 1, true), 1}, {S(0x43E, 32, 1, true), 1}},
    NO_FLAG,
    S(0x202, 23, 16, true), 1, 1,
    S(0x420, 63, 8, true), 1, 2, -126,
};

// ---------------- Subaru Global (opendbc generator/subaru/_subaru_global.dbc) ----------------
// 3AC BodyInfo DOOR_OPEN_FL 32, DOOR_OPEN_FR 33, DOOR_OPEN_RL 34, DOOR_OPEN_RR 35 (@1), DOOR_OPEN_TRUNK 36 (@0),
// LOWBEAM 57|1@1; 139 Brake_Pedal Speed 16|12@1 x0.05625 kph (= raw * 45 / 8 in 0.01 km/h). No reverse in this file.
constexpr DbcSpec SUBARU = {
    NO_FLAG,
    {{S(0x3AC, 32, 1, false), 1}, {S(0x3AC, 33, 1, false), 1}, {S(0x3AC, 34, 1, false), 1},
     {S(0x3AC, 35, 1, false), 1}, {S(0x3AC, 36, 1, true), 1}},
    {S(0x3AC, 57, 1, false), 1},
    S(0x139, 16, 12, false), 45, 8,
    NONE, 0, 1, 0,
};

// ---------------- Chrysler / Jeep / Dodge / Ram, Stellantis US (opendbc generator/chrysler/_stellantis_common.dbc) ----------------
// 170 Transmission_Status Gear_State 2|3@1, value 1 = "R"; 334 BCM_1 DOOR_OPEN_FL 17, DOOR_OPEN_FR 18,
// DOOR_OPEN_RL 19, DOOR_OPEN_RR 20, DOOR_OPEN_TRUNK 22 (@0).
constexpr DbcSpec STELLANTIS = {
    {S(0x170, 2, 3, false), 1},
    {{S(0x334, 17, 1, true), 1}, {S(0x334, 18, 1, true), 1}, {S(0x334, 19, 1, true), 1},
     {S(0x334, 20, 1, true), 1}, {S(0x334, 22, 1, true), 1}},
    NO_FLAG,
    S(0x11C, 39, 16, true), 25, 32,       // ESP_8 Vehicle_Speed 39|16@0 x0.0078125 km/h = raw * 100/128 cent
    NONE, 0, 1, 0,
};

// ---------------- Ford, CGEA 1.2 body CAN about 2011 (opendbc ford_cgea1_2_bodycan_2011.dbc) ----------------
// 3B1 Ajar_Stat DF_Door_Ajar_Status 7, PF_Door_Ajar_Status 6, DR_Door_Ajar_Status 5, PR_Door_Ajar_Status 4,
// LG_Door_Ajar_Status 1 (@0; D = driver, P = passenger, LG = liftgate); 3C3 BCM_to_MS_Body LF_Low_Beam_CKT_CAN 2|1@0;
// 41A Climate_Control_Data Outside_Air_Temp_Stat 23|8@0 x0.5 -40 C. Reverse: no value table in the file, left out.
constexpr DbcSpec FORD = {
    NO_FLAG,
    {{S(0x3B1, 7, 1, true), 1}, {S(0x3B1, 6, 1, true), 1}, {S(0x3B1, 5, 1, true), 1},
     {S(0x3B1, 4, 1, true), 1}, {S(0x3B1, 1, 1, true), 1}},
    {S(0x3C3, 2, 1, true), 1},
    S(0x425, 15, 16, true), 1, 1,         // Engine_Data_2_MS Veh_V_ActlEng 15|16@0 x0.01 kph
    S(0x41A, 23, 8, true), 1, 1, -80,
};

// ---------------- Mercedes-Benz E 350 2010 (opendbc mercedes_benz_e350_2010.dbc) ----------------
// 283 DOOR_SENSORS DOOR_OPEN_FL 1|1@0, DOOR_OPEN_FR 3|1@1, DOOR_OPEN_RL 5|1@0, DOOR_OPEN_RR 7|1@0.
constexpr DbcSpec MERCEDES = {
    NO_FLAG,
    {{S(0x283, 1, 1, true), 1}, {S(0x283, 3, 1, false), 1}, {S(0x283, 5, 1, true), 1},
     {S(0x283, 7, 1, true), 1}, NO_FLAG},
    NO_FLAG,
    NONE, 0, 1,
    NONE, 0, 1, 0,
};

}  // namespace

// Field order: see vehicle::CarProfile (car_profile.h). Every profile: listen only (no transmit list, no
// privacy list known), powerOutputs false, no parking sensors, no car data for the radio except doors and
// the outside temperature where the source has them.
#define DBC_PROFILE(NAME, ID, BITRATE, SPEC, KEYS, KEYCOUNT, BODY, TITLE, BUS, SOURCE)                             \
    const vehicle::CarProfile NAME = {                                                                           \
        ID, BITRATE, vehicle::PhysicalLayer::UNKNOWN,                                                            \
        KEYS, KEYCOUNT,                                                                                           \
        nullptr, 0,                                                                                               \
        nullptr, 0,                                                                                               \
        nullptr, 0,                                                                                               \
        nullptr,                                                                                                  \
        (SPEC.reverse.sig.id ? BODY : nullptr),                                                                   \
        (SPEC.lights.sig.id ? &dbccar::lightsOf<SPEC> : nullptr),                                                 \
        false,                                                                                                    \
        nullptr, 0,                                                                                               \
        nullptr, nullptr,                                                                                         \
        (SPEC.temp.id ? &dbccar::tempOf<SPEC> : nullptr),                                                         \
        nullptr, nullptr,                                                                                         \
        (SPEC.doors[0].sig.id || SPEC.doors[1].sig.id || SPEC.doors[2].sig.id || SPEC.doors[3].sig.id ||           \
         SPEC.doors[4].sig.id ? &dbccar::doorsOf<SPEC> : nullptr),                                                \
        nullptr,                                                                                                  \
        nullptr,                                                                                                  \
        (SPEC.speed.id ? &dbccar::speedOf<SPEC> : nullptr),                                                       \
        TITLE, BUS, SOURCE, true,                                                                                 \
    }

#define OPENDBC(FILE) "opendbc " FILE " (MIT, Comma.ai)"
#define ASSUMED_HS "high-speed CAN; 500 kbit/s assumed (not stated in the source)"

DBC_PROFILE(kCarPsaAee2004, "psa_aee2004", 125000, PSA2004, PSA2004_KEYS,
            (uint8_t)(sizeof(PSA2004_KEYS) / sizeof(PSA2004_KEYS[0])), &psa2004Body,
            "Peugeot / Citroen AEE2004 (about 2004-2010)",
            "LS comfort CAN (LS.CONF), 125 kbit/s as stated by the source",
            "PSA-RE buses/AEE2004.full/LS.CONF (Apache-2.0)");
DBC_PROFILE(kCarPsaAee2010Hs, "psa_aee2010_hs", 500000, PSA2010HS, nullptr, 0, &dbccar::bodyOf<PSA2010HS>,
            "Peugeot / Citroen / DS AEE2010, high-speed bus", ASSUMED_HS, OPENDBC("psa_aee2010_r3.dbc"));
DBC_PROFILE(kCarVwMqb, "vw_mqb", 500000, VW_MQB, nullptr, 0, &dbccar::bodyOf<VW_MQB>,
            "Volkswagen / Audi / Skoda / Seat MQB", ASSUMED_HS, OPENDBC("vw_mqb.dbc"));
DBC_PROFILE(kCarVwPq, "vw_pq", 500000, VW_PQ, nullptr, 0, &dbccar::bodyOf<VW_PQ>,
            "Volkswagen / Audi / Skoda / Seat PQ35 / PQ46", ASSUMED_HS, OPENDBC("vw_pq.dbc"));
DBC_PROFILE(kCarHyundaiKia, "hyundai_kia", 500000, HYUNDAI, nullptr, 0, &dbccar::bodyOf<HYUNDAI>,
            "Hyundai / Kia (CAN, not CAN FD)", ASSUMED_HS, OPENDBC("generator/hyundai/hyundai_can.dbc"));
DBC_PROFILE(kCarToyota2017, "toyota_2017", 500000, TOYOTA, nullptr, 0, &dbccar::bodyOf<TOYOTA>,
            "Toyota / Lexus 2017+", ASSUMED_HS, OPENDBC("generator/toyota/_toyota_2017.dbc"));
DBC_PROFILE(kCarHonda, "honda", 500000, HONDA, nullptr, 0, nullptr,
            "Honda / Acura", ASSUMED_HS, OPENDBC("generator/honda/_honda_common.dbc"));
DBC_PROFILE(kCarMazda2017, "mazda_2017", 500000, MAZDA, nullptr, 0, &dbccar::bodyOf<MAZDA>,
            "Mazda 2017+", ASSUMED_HS, OPENDBC("mazda_2017.dbc"));
DBC_PROFILE(kCarSubaruGlobal, "subaru_global", 500000, SUBARU, nullptr, 0, nullptr,
            "Subaru Global platform", ASSUMED_HS, OPENDBC("generator/subaru/_subaru_global.dbc"));
DBC_PROFILE(kCarStellantisUs, "stellantis_us", 500000, STELLANTIS, nullptr, 0, &dbccar::bodyOf<STELLANTIS>,
            "Chrysler / Jeep / Dodge / Ram", ASSUMED_HS, OPENDBC("generator/chrysler/_stellantis_common.dbc"));
DBC_PROFILE(kCarFordCgea12, "ford_cgea12", 125000, FORD, nullptr, 0, nullptr,
            "Ford, CGEA 1.2 body CAN (about 2011)",
            "body MS-CAN (frame names in the source); 125 kbit/s assumed (not stated in the source)",
            OPENDBC("ford_cgea1_2_bodycan_2011.dbc"));
DBC_PROFILE(kCarMercedesE350, "mercedes_e350_2010", 500000, MERCEDES, nullptr, 0, nullptr,
            "Mercedes-Benz E 350 (2010)", ASSUMED_HS, OPENDBC("mercedes_benz_e350_2010.dbc"));
