// Firmware identity marker (description and rules: version.h). Compiled in all environments.
#include "version.h"
#include "config.h"
#include "fw_variant.h"

// Board of this build for the variant byte (lib/core/fw_variant.h): compared by name, at compile time.
static constexpr bool sameText(const char* a, const char* b) { return *a == *b && (*a == 0 || sameText(a + 1, b + 1)); }
static constexpr uint8_t kBoard = sameText(BOARD_NAME, "proto_v1") ? fwvariant::BOARD_PROTO_V1
                                 : sameText(BOARD_NAME, "v2")       ? fwvariant::BOARD_V2
                                                                    : fwvariant::BOARD_OTHER;
#if defined(CAN_TX_EXPERIMENTAL) && CAN_TX_EXPERIMENTAL && defined(CAN_TX_1A9_RELEASE) && CAN_TX_1A9_RELEASE
static constexpr uint8_t kTxExtra = fwvariant::TX_EXTRA_1A9_RELEASE;
#elif defined(CAN_TX_EXPERIMENTAL) && CAN_TX_EXPERIMENTAL
static constexpr uint8_t kTxExtra = fwvariant::TX_EXTRA_1A9;
#else
static constexpr uint8_t kTxExtra = fwvariant::TX_EXTRA_NONE;
#endif

// The only instance of the marker in the image. The "used" attribute keeps the compiler from removing it.
// FW_IDENT_MAGIC, __DATE__ and __TIME__ appear in the whole program ONLY here (see version.h).
__attribute__((used)) static const FwIdent s_ident = {
    FW_IDENT_MAGIC, FW_PRODUCT, FW_VERSION, __DATE__ " " __TIME__,
    (uint8_t)(WORK_MODE == MODE_DECODER ? 1 : 0), (uint8_t)(NET_ENABLED ? 1 : 0),
    // canTx: 1 = the image can transmit frame 15B (only environments decoder_tx_wifi and decoder_tx_wifi_v2), 0 = listen only
    (uint8_t)(CAN_TX_MODE == CAN_TX_SETTINGS ? 1 : 0),
    // variant: board, 1A9 extras (only with transmit), generic profile, own profile or protocol
    fwvariant::pack(kBoard, CAN_TX_MODE == CAN_TX_SETTINGS ? kTxExtra : fwvariant::TX_EXTRA_NONE, CAR_PROFILE_IS_GENERIC != 0,
                    CAR_PROFILE_IS_CUSTOM != 0 || RADIO_PROTOCOL_IS_CUSTOM != 0)};

const FwIdent& fwIdent() { return s_ident; }
