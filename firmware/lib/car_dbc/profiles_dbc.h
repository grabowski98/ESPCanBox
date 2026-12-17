// Experimental car profiles from public signal databases (dbc_profile.h). Listen only, no 12 V outputs.
// Sources and licences: THIRD_PARTY.md; signal by signal: profiles_dbc.cpp.
#pragma once
#include "car_profile.h"

extern const vehicle::CarProfile kCarPsaAee2004;      // PSA-RE (Apache-2.0), LS comfort CAN 125 kbit/s
extern const vehicle::CarProfile kCarPsaAee2010Hs;    // opendbc psa_aee2010_r3.dbc (MIT), HS CAN
extern const vehicle::CarProfile kCarVwMqb;           // opendbc vw_mqb.dbc (MIT)
extern const vehicle::CarProfile kCarVwPq;            // opendbc vw_pq.dbc (MIT)
extern const vehicle::CarProfile kCarHyundaiKia;      // opendbc hyundai_can.dbc (MIT)
extern const vehicle::CarProfile kCarToyota2017;      // opendbc _toyota_2017.dbc (MIT)
extern const vehicle::CarProfile kCarHonda;           // opendbc _honda_common.dbc (MIT)
extern const vehicle::CarProfile kCarMazda2017;       // opendbc mazda_2017.dbc (MIT)
extern const vehicle::CarProfile kCarSubaruGlobal;    // opendbc _subaru_global.dbc (MIT)
extern const vehicle::CarProfile kCarStellantisUs;    // opendbc _stellantis_common.dbc (MIT)
extern const vehicle::CarProfile kCarFordCgea12;      // opendbc ford_cgea1_2_bodycan_2011.dbc (MIT)
extern const vehicle::CarProfile kCarMercedesE350;    // opendbc mercedes_benz_e350_2010.dbc (MIT)
