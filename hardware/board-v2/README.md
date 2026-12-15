# Board v2

Second ESPCanBox board, replacing [prototype-v1](../prototype-v1/). Status (14.12.2026): **first board (revision r5)
assembled and checked on the bench; first car test on 08.12.2026 passed** (supply current awake and asleep,
switched outputs, speaker, CAN receive and transmit). KiCad sources and fabrication files will be added later.

![assembled render](render_assembled.png)

*Render: KiCad 3D view of the board file; the ESP32 and amplifier modules, J1, L1 and F1 are approximations
(no exact 3D models), not-fitted (DNP) parts are hidden.*

## Photos

Assembled board, revision r5 (December 2026).

![board v2 r5, angled view](photos/board-v2_angle.jpg)

| Top | Bottom |
|---|---|
| ![board v2 r5, top](photos/board-v2_top.jpg) | ![board v2 r5, bottom](photos/board-v2_bottom.jpg) |

## Summary

| Item | Value |
|---|---|
| Size | 100 × 77 mm, 1.6 mm, 4 layers, 3 × M3 mounting holes |
| Controller | Waveshare ESP32-S3-DEV-KIT (N16R8) in two 1 × 22 sockets; antenna over a cut-out in the board |
| Supply | car 12 V through a 2.5 A PTC (F1, RXEF250, mounted upright), a bidirectional TVS and a P-MOSFET reverse-polarity switch; LM2596S-5.0 buck to 5 V |
| CAN | TJA1051T/3 (high speed) on the car harness connector, with a TVS diode at the connector |
| Radio link | UART to the head unit; straight or crossed TX/RX chosen with 0 Ω links |
| Outputs | 3 switched 12 V outputs to the radio (ACC, ILL, REV), each behind a PTC fuse |
| Audio | socket for a MAX98357A I2S amplifier module (parking-sensor beeper), JST-XH speaker connector |

## Connectors

| Ref | Type | Use |
|---|---|---|
| J1 | JST PHD 2 × 8 (S16B-PHDSS), side entry | car harness (same pinout as the original CAN box) |
| J5 | 4-pole screw terminal, 5.08 mm | CANH, CANL, GND, 12 V for bench use (CAN on J5 only after closing JP16 / JP17) |
| J4 | IDC 2 × 10 with latches | expansion: I2C, 6 GPIO, copies of ACC / ILL / REV; supply pins not fitted on the first board |
| J3 | JST-XH 4 | extra keys |
| J6 | JST-XH 4 | I2C (GND, 3V3, SDA, SCL) |
| J2 | JST-XH 2 | speaker |
| USB-C | on the ESP32 module | programming and console |

## Enclosure

[`enclosure/`](enclosure/): two-part 3D-printed case designed for this board.

## Safety

The board can transmit on the car CAN bus only in the dedicated transmit build of the firmware, which is off by
default. See [docs/en/safety](../../docs/en/safety/).
