#!/usr/bin/env python3
"""Write test_data/synthetic/psa_demo.log: an invented PSA AEE2010 recording for the panel demo.

The recordings of the reference car are not published (private data of the car). This file replaces
them where a recording is only needed to see the panel move (tools/mock_device.py, quick start).
Every frame is generated here: no value comes from a car. Layouts follow lib/car_psa_aee2010
(psa_frames.cpp, psa_signals.cpp) and vehicles/peugeot-508-sw-2015/508.dbc.

Story of the 90 s loop:
   0-5 s  ignition off            0F6 byte 1 = 80
   5-10 s ignition on             88
  10 s    engine running          8E, lights on at 15 s
  20-30 s one door open           128 courtesy lamp on, 1A1 door bit 4.7
  35-60 s reverse gear            0F6 8.7, 0E1 rear sensors from far (7) to near (1) and back
  60-75 s driving                 0B6 speed bytes 3-4 non-zero
  80 s    engine off, ignition on 88
  Outside temperature 12.5 degC   0F6 byte 7 = (T + 40) * 2

Usage:
    python -I tools/make_demo_capture.py            (re)writes the file
    python -I tools/make_demo_capture.py --check    exit 1 if the file differs from what this script writes
Uses only the Python standard library.
"""
import os
import sys

OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                   "test_data", "synthetic", "psa_demo.log")
LOOP_S = 90.0


def frame(t, cid, data):
    return "(%.3f) can0 %03X#%s" % (t, cid, bytes(data).hex().upper())


def ignition(t):
    if t < 5:
        return 0x80
    if t < 10 or t >= 80:
        return 0x88
    return 0x8E


def rear_zone(t):
    """Distance zone of the rear sensors (7 = far, 1 = near) during the reverse manoeuvre 35-60 s."""
    if t < 35 or t >= 60:
        return None
    x = t - 35.0
    z = 7 - int(x / 2) if x < 12 else 1 + int((x - 12) / 2)
    return max(1, min(7, z))


def park_frame(zone):
    # decodeParkingAid: byte 1 = rear status << 5 | front status << 2; byte 2 bit 4 = sound;
    # byte 3 = beep interval; bytes 4-6 = three 3-bit zones each (rear left, centre, right; front ...).
    status = 0x5 if zone is not None else 0x4
    z = 7 if zone is None else zone
    interval = 0x3F if zone is None or zone >= 6 else zone * 6
    d = [status << 5 | 0x4 << 2, 0x10 if zone is not None else 0x00, interval,
         z << 5 | z << 2 | 0x00, z << 5 | 7 << 2, 7 << 5 | 7 << 2, 0xC2, 0x00]
    return d


def lines():
    out = ["# Synthetic PSA AEE2010 recording for the panel demo. Not a real vehicle: every frame is generated",
           "# by tools/make_demo_capture.py (story in its header). VIN frames are not sent."]
    steps = int(LOOP_S * 10)
    for i in range(steps):
        t = i / 10.0                                   # every 100 ms
        ign = ignition(t)
        zone = rear_zone(t)
        reverse = zone is not None
        temp = int((12.5 + 40) * 2)
        f6 = [ign, 0, 0, 0, 0, 0, temp, 0x80 if reverse else 0x00]
        out.append(frame(t, 0x0F6, f6))
        lights = 0x20 if 15 <= t < 85 else 0x00
        out.append(frame(t + 0.002, 0x036, [0x0E, 0x00, 0x00, lights | 0x0F, 0x31, 0x00, 0x01, 0x00]))
        if ign != 0x80:
            out.append(frame(t + 0.004, 0x0E1, park_frame(zone)))
        door = 20 <= t < 30
        out.append(frame(t + 0.006, 0x128, [0xC0, 0xB0, 0x01, 0x02, 0x40 if door else 0x00, 0x04, 0x00, 0x00]))
        if door:
            out.append(frame(t + 0.008, 0x1A1, [0x00, 0xDE, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00]))
        if i % 2 == 0:                                 # every 200 ms
            speed = 0x0E10 if 60 <= t < 75 else 0          # invented, scale unverified
            rpm = 0x1C00 if 10 <= t < 80 else 0
            out.append(frame(t + 0.010, 0x0B6, [rpm >> 8, rpm & 0xFF, speed >> 8, speed & 0xFF, 0, 0, 0, 0xD0]))
    return "\n".join(out) + "\n"


def main():
    text = lines()
    if sys.argv[1:] == ["--check"]:
        try:
            with open(OUT, encoding="utf-8", newline="") as f:
                same = f.read() == text
        except OSError:
            same = False
        print("psa_demo.log %s" % ("matches the generator" if same else "differs from the generator"))
        return 0 if same else 1
    if sys.argv[1:]:
        print(__doc__, file=sys.stderr)
        return 2
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    print("wrote %s (%d lines)" % (OUT, text.count("\n")))
    return 0


if __name__ == "__main__":
    sys.exit(main())
