// Board: centralka v2 (hardware/board-v2; KiCad project hardware/centralka/nowa_plytka/kicad, schematic r5,
// frozen and ordered). Module: Waveshare ESP32-S3-DEV-KIT-N16R8 in two 1x22 sockets, 3.3 V from the module.
// Selected with -DBOARD=V2 (environments *_v2 in platformio.ini).
// Pins checked 30.11.2026 against the netlist exported from the frozen schematic (kicad-cli, module sockets
// M1/M2/M3, divider R7-R10, CAN pull-ups R18-R20, jumpers JP2/JP3): every GPIO below matches.
// Earlier audit: hardware/centralka/nowa_plytka/pcb_przygotowanie/AUDYT_PINOW_FIRMWARE.md.
// Schematic references are given in [brackets]. NOT tested on a real v2 board yet.
//
// One transceiver: TJA1051T/3 high-speed (U3). Every GPIO used by the firmware is the SAME as on proto_v1.
//
// This file holds ONLY pin numbers and board components. What the device may send (operating mode,
// CAN transmit, network) stays in src/config.h and is off by default.
// Rules checked at compile time (boards/board_common.h): no GPIO 35-37 (octal PSRAM of the N16R8)
// and no 19/20 (USB); strapping pins 0/3/45/46 only with a BOARD_<PIN>_STRAP_OK macro and a comment.
// No Arduino.h here: the values are expanded in src/config.h, after Arduino.h.
#pragma once

#define BOARD_NAME "v2"
// Differences against proto_v1. Only point 3 changes the firmware (BOARD_VBAT_AFTER_DIODE below); the others are
// hardware facts to remember on the bench and in the car:
//  1. CAN on USB alone does not work: TJA1051T/3 VCC = 5V_CAN, made only from 12 V. For CAN on the bench feed
//     12 V into J5 and close the solder jumpers JP16/JP17 (CAN reaches J5 only through them).
//  2. JP_TX [JP2] is OPEN by default: no frame reaches the transceiver, also in decoder_tx_wifi_v2. Close it only
//     deliberately. With JP2 (and JP3) closed a low pulse of approx. 60 us on GPIO5/GPIO6 at power-up puts approx.
//     7.5 dominant bits on the car bus, with ANY flashed program (AUDYT_A4 / K4 W3, not measured). JP_S [JP3] must carry its jumper cap (closed at assembly), otherwise the TJA1051 stays silent.
//  3. VBAT is measured BEFORE the PTC and the reverse-polarity FET (net 12V_M), not behind a diode as on proto_v1:
//     the reading is the input voltage (BOARD_VBAT_AFTER_DIODE 0 below; console "at the input"). This holds for
//     power from the car harness J1. On the bench through J5 the 12 V goes through D37 (SS34) first, so the
//     reading is then about one Schottky drop (approx. 0.3-0.4 V, not measured) below the bench supply: set the
//     bench supply to 12.3 V or more (better 12.5 V), otherwise the reading stays below NET_MIN_RAIL_V 11.8 V and,
//     with USB unplugged and a quiet bus, the device does not stay awake for a panel client.
//  8. The LM2596 ON/OFF input is tied to GND (R4 0R): 5V_CAN and the TJA1051 (silent, receiver on) stay powered in
//     deep sleep; no GPIO switches them off.
//  4. OUT_4 (GPIO21) drives nothing: OUT4 channel removed 23.11.2026, GPIO21 not connected (the firmware only
//     ever drives it low).
//  5. BUTTON (GPIO3): SW1 removed, pin not connected (the firmware does not use PIN_BUTTON at all).
//  6. GPIO1/2 have 100k pull-downs and BAT54S clamps [D23, D24]; unused by the firmware (harmless).
//  7. GPIO39-42 go to J4 through 1k, GPIO47/48 through 4k7 [R82, R83], with no pull: unused, floating inputs.
// ---------- CAN transceiver ----------
// One transceiver: U3 SO-8 high-speed TJA1051T/3, FITTED (decision 2), same chip as the CAN Pal on proto_v1.
// (The TJA1055T/3 LS-FT footprint U4 was removed from v2 on 23.11.2026.)
// Bus 125 kbit/s, no 120 Ω terminator on the board (original boxes had none: 48 kΩ / 59 kΩ).
//
// Transceiver RXD. RTC-capable pin: deep-sleep wake-up via ext0 on the first low level
// (src/sleep_ctrl.cpp). 10 kΩ pull-up to 3.3 V on the board [R20]. Also: one unrepeated error burst on a bare board without
// transceiver, cause not verified (NOWA L10). The firmware already enables the RTC pull-up on GPIO4
// before deep sleep (src/sleep_ctrl.cpp line 89).
#define BOARD_PIN_CAN_RX GPIO_NUM_4          // [R20 10k pull-up; R22 0R from U3 TJA1051T/3]
// Transceiver TXD, through jumper JP_TX (OPEN by default = hardware transmit block).
// 10 kΩ pull-up to 3.3 V on the transceiver side of JP_TX keeps TXD recessive when the jumper is open
// or the pin is high-impedance in deep sleep.
#define BOARD_PIN_CAN_TX GPIO_NUM_5          // [JP2 = JP_TX, R18 10k pull-up, R21 0R to U3]
// Via jumper JP_S, 10 kΩ pull-up to 3.3 V on the TRANSCEIVER side of JP_S (as for JP_TX), so an open
// jumper still gives S = HIGH (WYMAGANIA C5).
//   U3 TJA1051T/3: pin S, HIGH = silent mode (receiver on, transmitter off). Pin S has an internal
//     pull-down (TJA1051 Rev. 9, sect. 7.2.2), so the external pull-up is mandatory.
//   U3 TJA1042T/3 (fallback): pin STB, HIGH = standby, in which the chip does NOT receive frames
//     normally (TJA1042 Rev. 12, Table 5): the current listen-only firmware would see no frames.
#define BOARD_PIN_CAN_SILENT GPIO_NUM_6      // [JP3 = JP_S closed = as proto after 17.11 rework; R19 10k]

// ---------- Sound (MAX98357A module in a 1x7 socket, pin order as on proto_v1) ----------
#define BOARD_PIN_I2S_BCLK 15
#define BOARD_PIN_I2S_LRC 16
#define BOARD_PIN_I2S_DIN 17
// Module SD: low = amplifier off. Pulled down on the board (10 kΩ on proto_v1; the value must be
// re-checked against the pull-up resistor on the module, measurement M21), so there is silence
// before the program starts and during deep sleep.
#define BOARD_PIN_AMP_SD 18                 // [R67 10k to GND]

// ---------- 12 V outputs to the radio (AO3407A P-MOSFET high-side, NPN driver, high level switches on) ----------
// NPN base pulled down by 100 kΩ: output off at reset and in deep sleep (pin high-impedance).
// Each output has a 0.5 A PTC that MUST be fitted (proto_v1 had them bridged by wire).
#define BOARD_PIN_OUT_ACC 12                // radio ACC (box connector: bottom 3)
#define BOARD_PIN_OUT_ILL 13                // illumination (top 3)
#define BOARD_PIN_OUT_REV 14                // reverse gear (bottom 4)
#define BOARD_PIN_OUT_4 21                  // kept only for firmware compatibility: GPIO21 not connected on v2 (OUT4 removed 23.11.2026)

// ---------- UART to the radio: 38400 8N1, 3.3 V ----------
// Series resistors 1 kΩ (TX) and 4.7 kΩ (RX) plus BAT54S clamp diodes to 3.3 V and GND on both lines
// (on 14-15.11.2026 about 5 V from CANL reached these pins on proto_v1).
// 0 Ω links "straight / crossed" [R62, R63 fitted; R64, R65 DNP] select which connector pin is TX and which is RX.
#define BOARD_PIN_RADIO_TX 10               // to the radio: connector bottom 8
#define BOARD_PIN_RADIO_RX 11               // from the radio: connector top 7

// ---------- Other ----------
#define BOARD_PIN_I2C_SDA 8                 // J6 (JST-XH 4p) and J4 pins 15/16; 4k7 pull-ups on the board [R84, R85]
#define BOARD_PIN_I2C_SCL 9
#define BOARD_PIN_VBAT_SENSE 7              // ADC1; divider [R8/R9] from 12V_M (after JP1, before PTC and Q1), [R10 0R],
                                            // clamp [D5 BAT54S]; divider key [Q2,Q3,R11,R12,R87,D31] DNP, bypass [R7 0R] fitted
// Divider resistors in kΩ: VBAT_DIVIDER = (top + bottom) / bottom.
// Change against proto_v1: the divider is taken BEFORE the reverse-polarity protection, so the reading
// is no longer 0.7-0.9 V low. R8 470k / R9 100k (frozen schematic, netlist read 30.11.2026).
#define BOARD_VBAT_R_TOP_K 470.0f
#define BOARD_VBAT_R_BOTTOM_K 100.0f
#define BOARD_HAS_VBAT_DIVIDER 1
// Measurement point: input (12V_M), not behind a diode. Selects the console / panel wording and the Wi-Fi
// stay-awake threshold (boards/board_common.h: 11.8 V at the input instead of 11.0 V behind the diode).
// Not measured on a real v2 board yet: compare with a multimeter at the first start (PIERWSZE_URUCHOMIENIE.md).
#define BOARD_VBAT_AFTER_DIODE 0
// RGB status LED: only the one on the Waveshare module (GPIO38 inside the module; socket pin M2.10 is not
// connected on the board, no LED of its own on v2).
#define BOARD_PIN_STATUS_LED 38
// The LED on this Waveshare module (ESP32-S3-DEV-KIT-NXRX) takes red and green swapped: bench 06.12.2026,
// proto v1 (the same module on v2): green (0,8,0) and dim green (0,2,0) lit red, blue (0,0,8) lit blue.
#define BOARD_STATUS_LED_SWAP_RG 1
// Emergency button: kept on GPIO3 as on proto_v1 so the firmware is unchanged. SW1 removed (20.11.2026), pin not
// connected; the firmware never reads PIN_BUTTON (no pinMode / INPUT_PULLUP in src/).
#define BOARD_PIN_BUTTON 3                   // [not connected]
// GPIO3 is an ESP32-S3 strapping pin (JTAG signal source). Its level is sampled at reset only when
// eFuse STRAP_JTAG_SEL is burned; with default eFuses it is ignored. The button is open at reset.
// Not verified on any unit: read the eFuses (espefuse.py summary, measurement M18) before relying on it.
#define BOARD_PIN_BUTTON_STRAP_OK 1

// ---------- New on v2: NOT used by the current firmware ----------
// board_common.h does not check these for duplicates, so every shared pin gets ONE name only, chosen by
// the board (no assembly variants since 23.11.2026: TJA1055 and microSD removed).
// GPIO39-42 are JTAG pins; free when JTAG goes over USB.
#define BOARD_PIN_EXP_IO39 39               // J4 pin 11 [R28 1k]
#define BOARD_PIN_EXP_IO40 40               // J4 pin 12 [R29 1k]
// Owner's extra buttons (SOS, logo) on connector J3; input circuit depends on measurement M10.
#define BOARD_PIN_IN_SOS 1                  // ADC1, RTC: wakes from deep sleep (X4, 20.11); J3 pin 1 [R76 100k pull-down fitted; R74/R75 DNP until M10 = key NOT connected; D23]
#define BOARD_PIN_IN_LOGO 2                 // ADC1, RTC: wakes from deep sleep; J3 pin 2 [R79 100k pull-down fitted; R77/R78 DNP until M10; D24]
// Expansion header J4: IDC 2x10 with key and latches (owner's decision 20.11.2026 evening, WYMAGANIA E1-E5).
// Pin plan in SCHEMAT_OPIS.md (sheet 8, review 3: survives a badly crimped ribbon). Supplies on J4 (12 V,
// 12 V ACC, 5 V; no 3.3 V since review 3) through limiters [F9, F10, F7], fitted since r4 (20.11.2026).
// GPIO lines: series R only (BAT54S footprints removed 23.11.2026).
// Not wake-capable (not RTC). Reset state: input only, no pull, no power-up glitch (ESP32-S3 datasheet v2.2,
// Tables 2-1 and 2-2). A UART for an expansion board = UART2 routed by the GPIO matrix to any two of these lines.
#define BOARD_PIN_EXP_IO41 41               // J4 pin 13 [R81 1k]
// J4 pins 5/6/7: copies of the OUT_ACC / OUT_ILL / OUT_REV states, open collector from own BC847 [Q12-Q14]
// through 10k [R100-R102], no pull-up on this board (pull-up >= 100k on the expansion board), LOW = output ON.
// No GPIO of their own (driven by GPIO12/13/14). J4 pins 15/16 = I2C (same bus as J6).
// GPIO47/48 are 3.3 V on the N16R8 (1.8 V only on R8V/R16V chips, datasheet v2.2 Table 2-1 note 4).
// microSD card removed from v2 on 23.11.2026 (errors and restarts go to the module flash, firmware later).
#define BOARD_PIN_EXP_IO42 42               // J4 pin 14 [R80 1k]
#define BOARD_PIN_EXP_IO47 47               // J4 pin 17 [R82 4k7: survives 12 V from a reversed ribbon]
#define BOARD_PIN_EXP_IO48 48               // J4 pin 18 [R83 4k7, same reason]
// Not used on purpose: GPIO0 (BOOT on the module), 19/20 (USB), 35-37 (PSRAM), 43/44 (UART0 to the
// module's CH343 bridge; optional watch header J7, DNP), 21 (not connected), 45/46 (strapping).
// Optional debug LEDs [D6/R13, D7/R14, DNP] on the GPIO47 / GPIO48 nets (question X9 answered 20.11.2026).
