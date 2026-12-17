# Choose your car

One firmware image knows several cars and radios. You pick yours in the panel or on the console;
nothing has to be compiled. This page says how, what the experimental profiles are, how to check
them in your car and how to report what is wrong.

> [!CAUTION]
> **Experimental profiles are not checked at a radio**
>
> Only the reference profile (`psa_aee2010` with the `xp` radio) was measured in a car. The other
> car profiles are built from public frame descriptions (see "Where the profiles come from") and the
> `raise` radio line from public protocol descriptions. Check every signal in your car before you
> rely on it.

## What cannot go wrong

- Every profile except the transmitting build's own one only listens. The CAN controller does
  not even acknowledge frames, so a wrong car or a wrong bus speed sends nothing to the car.
- An experimental profile never switches the 12 V outputs (ACC, reverse, illumination). The radio
  gets its key presses and door state over the UART only.
- The transmitting builds (`decoder_tx_wifi`, `decoder_tx_wifi_v2`) have no choice at all: their
  car and radio are fixed, because the frames they may send belong to that car.
- Transmitting for another car is not offered. If it ever is, it will be experimental and at your
  own risk, off by default, switched on only with a confirmed warning, and limited to frames
  verified by a recording from that car (source and recording named in the profile). An unverified
  frame never goes into a build. `tools/check_no_can_tx.sh` fails when any profile other than the
  reference one has a transmit list.

## The cars

| Id | Car | Bus speed | Signals | Source |
|---|---|---|---|---|
| `psa_aee2010` | Peugeot / Citroen / DS AEE2010 (reference) | 125 kbit/s, measured | reverse, doors, lights, temperature, keys, parking sensors, steering angle | own measurements |
| `generic` | unknown car: listens, decodes nothing | 125 kbit/s | none | - |
| `psa_aee2004` | Peugeot / Citroen AEE2004 (about 2004-2010) | 125 kbit/s, stated by the source | reverse, ignition, doors, lights, speed, temperature, 6 keys | PSA-RE (Apache-2.0) |
| `psa_aee2010_hs` | Peugeot / Citroen / DS AEE2010, high-speed bus | 500 kbit/s, assumed | reverse, front doors, speed, temperature | opendbc (MIT) |
| `vw_mqb` | Volkswagen / Audi / Skoda / Seat MQB | 500 kbit/s, assumed | reverse, doors, lights, speed, temperature | opendbc (MIT) |
| `vw_pq` | Volkswagen / Audi / Skoda / Seat PQ35 / PQ46 | 500 kbit/s, assumed | reverse, doors, lights, speed, temperature | opendbc (MIT) |
| `hyundai_kia` | Hyundai / Kia (CAN, not CAN FD) | 500 kbit/s, assumed | reverse, lights, speed | opendbc (MIT) |
| `toyota_2017` | Toyota / Lexus 2017+ | 500 kbit/s, assumed | reverse, doors, lights, speed | opendbc (MIT) |
| `honda` | Honda / Acura | 500 kbit/s, assumed | doors, lights, speed | opendbc (MIT) |
| `mazda_2017` | Mazda 2017+ | 500 kbit/s, assumed | reverse, doors, speed, temperature | opendbc (MIT) |
| `subaru_global` | Subaru Global platform | 500 kbit/s, assumed | doors, lights, speed | opendbc (MIT) |
| `stellantis_us` | Chrysler / Jeep / Dodge / Ram | 500 kbit/s, assumed | reverse, doors, speed | opendbc (MIT) |
| `ford_cgea12` | Ford, CGEA 1.2 body CAN (about 2011) | 125 kbit/s, assumed | doors, lights, speed, temperature | opendbc (MIT) |
| `mercedes_e350_2010` | Mercedes-Benz E 350 (2010) | 500 kbit/s, assumed | doors | opendbc (MIT) |

"Assumed" means the source does not state the speed. Most of these descriptions come from the
high-speed bus at the diagnostic connector or behind the gateway, which is often **not** the bus
at the radio. Find the bus first: [Find your CAN bus](find-your-bus.md).

The speed is shown in the panel's signal check only; the radio gets keys and doors.

## The radios

| Id | Radio setting | State |
|---|---|---|
| `xp` | XP (Simple Soft CAN box line, FYT radios) | reference, measured |
| `raise` | Raise, Volkswagen variant (CAN box setting "VW Raise" in the radio) | experimental: keys `01`..`07` and doors only, see [radios/raise-vw](https://github.com/grabowski98/ESPCanBox/blob/main/radios/raise-vw/protocol.md) |
| `none` | no radio: no UART, nothing sent | - |

## Choose in the panel

1. Open the panel, tab **System**, card **Car and radio**.
2. Pick the car, the radio and, only if you measured another one, the bus speed (**As in the car
   profile** otherwise).
3. **Save choice**, then **Restart**. The line "Now: ..." shows the profile in use.

**Back to the default** forgets the choice: after a restart the car and radio the image was built
for.

## Choose on the console

```
profile                                 shows the active choice and the lists
profile set vw_mqb raise                stores a car and a radio
profile set hyundai_kia none 500000     with a bus speed in bit/s
profile default                         forgets the choice
restart                                 USB only; the panel has its own button
```

Over the USB cable a program can do the same with `api <id> GET /api/profile` and
`api <id> POST /api/profile car=...&radio=...` ([Panel API](../reference/panel-api.md#get-apiprofile)).

## Check the signals in your car

The card has a **Signal check**: the last value of each signal of the active profile and how old
it is. With the ignition on:

| Do this | Expect |
|---|---|
| open and close each door, then the boot | **Doors** changes; bits 01 driver, 02 passenger, 04 rear left, 08 rear right, 10 boot |
| switch the dipped beam on and off | **Lights** yes / no |
| engage reverse (engine running, parking brake on) | **Reverse gear** yes |
| drive slowly in a car park | **Speed** follows the speedometer |
| wait a minute | **Outside temperature** matches the car's display |

A signal that stays "not seen since the start" means the frame is not on your bus or the bus speed
is wrong. A value that changes but means something else (another door, a wrong scale) is a profile
error: report it.

## Report a correction

1. Record the bus while you repeat the test, with markers: [Record the bus](record.md).
2. Find the bit that changed: [Decode frames](decode.md).
3. Open an issue or a pull request with the car (make, model, year), the profile id, what was wrong,
   the frame and bit you found and the cleaned recording: [Share your car](contribute.md).

A measured correction moves the signal from "experimental" to "measured" for your car.

## Where the profiles come from

- **opendbc** (github.com/commaai/opendbc), MIT licence, Copyright (c) 2020 Comma.ai, Inc.: the
  frame and bit positions of the DBC files named in the table. Only the positions and scales of the
  signals listed were taken.
- **PSA-RE** (github.com/prototux/PSA-RE), Apache-2.0: the AEE2004 comfort bus frames.
- The `raise` radio line: described in our own words from public descriptions, see
  `radios/raise-vw/protocol.md`.

Licence texts and notices: `NOTICE` and `LICENSES/third-party/` in the repository.
