#!/usr/bin/env bash
# Check of CAN transmission in the built programs (after compiling every environment listed below):
#   - environments without transmission (listen, decoder, listen_wifi, decoder_wifi, listen_generic_wifi, listen_wifi_v2,
#     decoder_wifi_v2): firmware.elf MUST NOT contain the functions twai_transmit or
#     twai_transmit_v2 (the linker removes them when nobody calls them);
#   - the transmitting ones, decoder_tx_wifi and decoder_tx_wifi_v2: the function twai_transmit MUST be present (otherwise it
#     is the wrong program);
#   - in the sources (src/, lib/) the word twai_transmit may be called only in src/can_tx/can_tx_port.cpp;
#   - only the reference car profile (lib/car_psa_aee2010) has a transmit allow list; lib/car_dbc has none.
#
#   bash tools/check_no_can_tx.sh      exit code 0 = all three conditions met
#
# Reads only the files .pio/build/<environment>/firmware.elf on disk. Flashes nothing.
# Another nm tool: variable NM (default: the one from the PlatformIO package, with or without .exe,
# so the same script works on Windows, Linux and macOS).
set -u
cd "$(dirname "$0")/.." || exit 2

if [ -z "${NM:-}" ]; then
    NM=$HOME/.platformio/packages/toolchain-xtensa-esp-elf/bin/xtensa-esp32s3-elf-nm
    [ -x "$NM" ] || NM=$NM.exe
fi
if [ ! -x "$NM" ]; then
    echo "FAIL   no nm tool: $NM (build once so PlatformIO installs it, or set NM=<path to xtensa-esp32s3-elf-nm>)"
    exit 2
fi

bad=0
for env in listen decoder listen_wifi decoder_wifi listen_generic_wifi listen_wifi_v2 decoder_wifi_v2; do
    elf=.pio/build/$env/firmware.elf
    if [ ! -f "$elf" ]; then
        echo "FAIL   $env: no $elf (build first)"
        bad=1
        continue
    fi
    syms=$("$NM" "$elf" 2> /dev/null | tr -d '\r')
    total=$(printf '%s\n' "$syms" | wc -l)
    # Check of the check itself: the symbol list must be complete and contain the TWAI driver (receive).
    if [ "$total" -lt 1000 ] || ! printf '%s\n' "$syms" | grep -q ' twai_receive'; then
        echo "FAIL   $env: symbol list not trustworthy ($total symbols, no twai_receive)"
        bad=1
        continue
    fi
    # Both TWAI drivers of the framework: twai_transmit (driver/twai.h) and twai_node_transmit (esp_twai.h).
    hits=$(printf '%s\n' "$syms" | grep -c -e 'twai_transmit' -e 'twai_node_transmit')
    if [ "$hits" -ne 0 ]; then
        echo "HIT    $env: $hits"
        printf '%s\n' "$syms" | grep -e 'twai_transmit' -e 'twai_node_transmit'
        bad=1
    else
        echo "OK     $env: twai_transmit 0 hits ($total symbols)"
    fi
done

# The transmitting environments: the programs that transmit frame 15B. The symbol must be present.
for env in decoder_tx_wifi decoder_tx_wifi_v2; do
elf=.pio/build/$env/firmware.elf
if [ ! -f "$elf" ]; then
    echo "FAIL   $env: no $elf (build first)"
    bad=1
else
    syms=$("$NM" "$elf" 2> /dev/null | tr -d '\r')
    total=$(printf '%s\n' "$syms" | wc -l)
    hits=$(printf '%s\n' "$syms" | grep -c 'twai_transmit')
    if [ "$total" -lt 1000 ] || ! printf '%s\n' "$syms" | grep -q ' twai_receive'; then
        echo "FAIL   $env: symbol list not trustworthy ($total symbols, no twai_receive)"
        bad=1
    elif [ "$hits" -eq 0 ]; then
        echo "FAIL   $env: no twai_transmit (this environment must be able to send frame 15B)"
        bad=1
    else
        echo "OK     $env: twai_transmit present, $hits hits ($total symbols)"
    fi
fi
done

# Sources: outside src/can_tx/can_tx_port.cpp the word twai_transmit does not occur at all (not even in comments),
# and in that file there is exactly one call (comment lines do not count).
# The second TWAI driver (esp_twai.h, twai_node_transmit) and the HAL / LL transmit calls are not used anywhere:
# a frame sent through them would not be seen by the word twai_transmit alone (audit 23.12.2026).
other=$(grep -rn -e 'twai_node_' -e 'esp_twai' -e 'twai_hal_set_tx_buffer' -e 'twai_ll_set_tx_buffer' -e 'twai_hal_.*transmit' src lib web include 2> /dev/null | tr -d '\r')
if [ -n "$other" ]; then
    echo "FAIL   sources: another TWAI transmit interface is named (only twai_transmit in src/can_tx/can_tx_port.cpp is allowed):"
    printf '%s\n' "$other"
    bad=1
else
    echo "OK     sources: no other TWAI transmit interface (twai_node_*, esp_twai, HAL / LL transmit)"
fi
outside=$(grep -rn 'twai_transmit' src lib web 2> /dev/null | tr -d '\r' | grep -v '^src/can_tx/can_tx_port.cpp:')
inside=$(grep -n 'twai_transmit[_v2]*[[:space:]]*(' src/can_tx/can_tx_port.cpp 2> /dev/null | tr -d '\r' |
    grep -v '^[0-9]*:[[:space:]]*//' | grep -c 'twai_transmit')
if [ -n "$outside" ] || [ "$inside" -ne 1 ]; then
    echo "FAIL   sources: twai_transmit calls in src/can_tx/can_tx_port.cpp $inside (must be 1); occurrences outside that file:"
    printf '%s\n' "$outside"
    bad=1
else
    echo "OK     sources: twai_transmit only in src/can_tx/can_tx_port.cpp, one call"
fi

# Transmit allow lists of the car profiles (rule of 2026-12-16): only the reference profile (PSA AEE2010, frames
# measured in its car) has one. Any other profile is listen only: a transmit list (TxAllowEntry) anywhere else in
# lib/ or src/ fails, and every experimental profile of lib/car_dbc must leave txAllow empty (also checked per
# profile by test_host/dbc_profiles.cpp). A list for another car needs frames verified by a recording from that car,
# the "experimental, own risk" flag and the maintainer's consent first (docs: make-it-yours/choose-your-car.md).
allow=$(grep -rln 'TxAllowEntry' src lib 2> /dev/null | tr -d '\r' |
    grep -v -e '^lib/car_psa_aee2010/' -e '^lib/core/car_profile.h$' -e '^lib/core/can_tx_gate.cpp$')
dbc_tx=$(grep -n 'txAllow\|TxAllow' lib/car_dbc/*.cpp lib/car_dbc/*.h 2> /dev/null | tr -d '\r')
dbc_lists=$(sed -n '/#define DBC_PROFILE/,/^$/p' lib/car_dbc/profiles_dbc.cpp 2> /dev/null | grep -c 'nullptr, 0,')
if [ -n "$allow" ] || [ -n "$dbc_tx" ] || [ "$dbc_lists" -lt 3 ]; then
    echo "FAIL   profiles: a transmit allow list outside lib/car_psa_aee2010, or lib/car_dbc not listen only:"
    printf '%s\n' "$allow" "$dbc_tx"
    bad=1
else
    echo "OK     profiles: transmit allow list only in lib/car_psa_aee2010; lib/car_dbc profiles listen only"
fi

if [ $bad -ne 0 ]; then
    echo "Check FAILED."
    exit 1
fi
echo "No twai_transmit in the seven environments without transmit; present in decoder_tx_wifi and decoder_tx_wifi_v2."
exit 0
