# Raise line, Volkswagen variant (experimental)

The serial line a Raise CAN box speaks to an aftermarket Android radio when the radio's CAN box
setting is a Volkswagen Raise profile. Firmware: `firmware/lib/radio_raise/` (radio protocol id
`raise`). **Experimental**: written from public descriptions, not checked with this firmware at a
radio. Choose it in the panel or with `profile set <car> raise`
([Choose your car](../../docs/en/make-it-yours/choose-your-car.md)).

## The line

UART 38400 8N1, 3.3 V levels, both directions. Every frame:

```
2E  CMD  LEN  DATA[LEN]  CHK        CHK = 0xFF - ((CMD + LEN + sum of DATA) & 0xFF)
```

The byte layout is the same as the XP line of this project; the frame numbers and key codes differ.
The device sends no acknowledgement byte back (the public descriptions show none). Frames from the
radio are checked and counted (`radio` on the console), their content is not used.

## Frames the device sends

| CMD | DATA | Meaning |
|---|---|---|
| `20` | `code state` | key; `state` 1 = pressed, 0 = released (held is sent as 1) |
| `41` | `01 flags` | doors; bit 0 front left, 1 front right, 2 rear left, 3 rear right, 4 boot |

Key codes: `01` volume +, `02` volume -, `03` next, `04` previous, `05` phone, `06` mute,
`07` source. The descriptions also name `08` (mic) and `20` (mode); they are not sent, because no
button of the car profiles has that meaning. Other car keys are not sent to this radio.

Examples (checked in `firmware/test_host/radio_raise.cpp`):

```
2E 20 02 01 01 DB      volume + pressed
2E 20 02 01 00 DC      volume + released
2E 41 02 01 11 AA      driver door and boot open
```

## Not sent

Steering angle, parking sensors, climate, outside temperature, trip computer, version and power
frames: the public descriptions do not agree on them. To add one, measure it on a real Raise box
and radio and send the recording ([Share your car](../../docs/en/make-it-yours/contribute.md)).

## Sources

Facts only, in our own words; no code or tables copied:

- Futyka, Smart451-Waveshare-CANBOX, `protocols/RAISE_UART.md` (MIT): framing, checksum and frame `41`.
- icarome, VwRaiseCanbox, `README` (GPL-3.0): frame layout, key frame `20`, key codes and door bits.
