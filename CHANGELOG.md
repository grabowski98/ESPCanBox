# Changelog

All notable changes to this project are documented in this file.
The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the project
uses [Semantic Versioning](https://semver.org/spec/v2.0.0.html). What counts as a breaking change
(console line format, panel API, firmware marker) is described in
[docs/en/reference/versioning.md](docs/en/reference/versioning.md).

## [Unreleased]

## [2.10.0] - 2026-12-27

Updates: the device refuses a new program while the car moves, and asks before a program that transmits other CAN frames or
belongs to another board.

**Status: tried on the bench only.** Every environment compiles and the host tests pass, the driving refusal also on
recordings from a car. On a bare ESP32-S3 module (no CAN, no radio, no 12 V), over USB with pasted frames: an upload refused at
the start and stopped in the middle while the speed frame says moving, accepted with an unknown or missing speed, files for
another board and with CAN transmit refused, a restart from the app only while standing. Not tried: the same over Wi-Fi from a
real device, the new questions of the panel in a browser, the real app, a real CAN bus, and anything in a car.

### Added
- Update: a file that transmits another set of CAN frames than the running program now needs a consent (`mode=1`, only from
  the device's own network), and so does a file for another board (`board=1`). Over USB both are refused (`mode_change`,
  `wrong_board`). Which frames may be sent does not change, and every new program still starts disarmed. The questions come
  from the running program, so they work for updates made on this version or a later one. Images up to 2.1.0: as before.
- USB line `api`: `POST /api/restart` with the body `from=app`, for the tablet app itself, only while the car stands
  (`409 not_parked` otherwise). As over Wi-Fi the restart waits for the ignition off. Any other body: `403 usb_forbidden` as before.
- Update while driving: the device refuses a new program while the car moves, from the web panel, the app and over USB
  (`409 not_parked`), and stops an upload when the car moves off; the running program stays. An unknown speed is not refused.
  `GET /api/ota/status` has a new field `moving`.
- Releases: the licence texts are now one file, `licenses-<version>.zip`, listed in `SHA256SUMS`, so the signature covers it.

### Fixed
- Car profiles other than the PSA one: a speed field with all bits set means "no value" and is no longer shown as a speed.

### Known limitations
- A car that marks "no speed" with another value than all bits set looks like a moving car, so an upload is refused. Then
  disconnect the CAN plug for the update. No such car is known; the profiles other than the PSA one were not tried in a car.

## [2.9.0] - 2026-12-27

New option `earlyacc`: the radio gets ACC from the unlocking of the car, before the ignition. Off by default.

**Status: tried on the bench only.** Every environment compiles and the host tests pass, four of them on recordings from a
car. On a bare ESP32-S3 module (no CAN, no radio, no 12 V): update from 2.7.0 over USB and back with the settings kept, the
option off by default, refused without the tablet app and kept through a restart, the lines `#car`, `#steer` and `#key`. The
ACC output itself was tried there with a separate test build that assumes 12.6 V, with pasted frames: on at the unlocking, no
gap at the ignition, off when locked, off after 180.0 s, not given again after a restart. Not tried: a real CAN bus, the
battery limits with a real supply, deep sleep in between on a device, the real app, and anything in a car.

### Added
- New option `earlyacc`, off by default: the radio gets ACC already when the car is unlocked, for at most 3 minutes, so that it
  and the phone link are ready before the ignition. One start per unlocking, ended by locking the car or by a low battery. Only
  the 12 V output to the radio: nothing new is sent to the car.
- `#car` has a new last field `pre` (`1` = that early ACC, the ignition has not been on yet), and `/api/status` has `car.pre`
  and `car.earlyAcc` (the option: on, off, or `null` = not possible).
  The option can be turned on only after the tablet app has said that it knows the field (`earlyacc app`).

### Fixed
- Panel: the header badge "mode: decoder" is no longer drawn in the warning colour; decoder is a normal mode.

## [2.8.0] - 2026-12-25

New line `#steer` for the tablet app: the steering angle while reverse is engaged.

**Status: tried on the bench only.** Every environment compiles and the host tests pass, two of them on recordings from a
car with reverse engaged. On a bare ESP32-S3 module (no CAN, no radio, no 12 V) the line was read over USB with pasted
frames. Not tried: the line over Wi-Fi from a real device, the real app, the file picker on a tablet or phone, and anything
in a car. The scale of the angle and which sign means left are not measured.

### Added
- New line `#steer V` for the tablet app (USB after `car watch`, Wi-Fi `/api/watch`): the raw steering angle, only while
  reverse is engaged, for guide lines over the rear camera picture. `#steer -` = angle not known. The other lines are
  unchanged; an app that does not know the line skips it. Receiving only: nothing new is sent to the car.

### Fixed
- Panel, update: the file picker no longer filters by file type, because some phones and tablets may grey out a `.bin` file
  then. The panel checks the content of the chosen file, as before, and refuses a too big one without reading it.

## [2.7.0] - 2026-12-24

New mode `wifi auto`: no Wi-Fi of the device while the tablet app uses the USB cable. Off by default.

**Status: tried on the bench only.** Every environment compiles and the host tests pass. On a bare ESP32-S3 module (no CAN,
no radio, no 12 V), with a script in place of the app: Wi-Fi going off and coming back, `wifi auto open` and `close`, start
with and without the app, an update over USB in this mode, the first rollback request over USB. Not tried: the real app over
USB, a phone in the panel delaying the switch-off, and whether CarPlay then runs without losses. Nothing was checked in a car.

### Added
- `wifi auto` (USB console, off by default): the device's own Wi-Fi goes off while the tablet app works over the USB cable
  and comes back about 30 s after the app is gone. For a car radio that shows CarPlay over Wi-Fi and loses picture and
  sound while it is also joined to the device network. After a start Wi-Fi waits up to 20 s for the app. An upload over
  Wi-Fi is never cut, a phone in the panel delays switching off by 10 minutes at most, and a new program has its network
  until it is confirmed. `wifi auto open` turns the network on for 10 minutes, `wifi auto close` ends that.
  `/api/status`: `wifi.auto`, `wifi.autoOff`, `wifi.openLeftS`. `wifi on` and `wifi off` work as before.

### Fixed
- `POST /api/ota/rollback` over USB, sent before anything asked for `/api/ota/status`, answered `409 no_rollback`
  although there was a program to go back to. It now answers `503 busy`, as documented: ask again after about 2 s.

## [2.6.0] - 2026-12-23

Fixes from three reviews of the code: transmit gate, updates, USB, sleep and the web panel. Two new fields in the
status, nothing removed or renamed.

**Status: tried on the bench only.** Every environment compiles and the host tests pass. On a v2 board without a car:
start, panel over USB, live lines with nobody reading the port, copy of the CAN archive to flash, restart, and an update
over USB with Wi-Fi off. Not tried on a board: the panel over Wi-Fi, a power cut during an update, the changes of the
transmit gate. Nothing was checked in a car.

### Added
- Release signature, first step: `tools/release_sign.py` signs `SHA256SUMS` of a release (`SHA256SUMS.sig`, ECDSA P-256)
  with a key that is neither in the repository nor on GitHub, and checks a downloaded release. The device does not
  check it yet. How it works, your own keys and a lost key: `docs/en/safety/signed-releases.md`.
- `/api/status`: `sys.carProfile` (id of the car profile in use) and `can.dropped` (29-bit and remote frames thrown
  away). The `stat` line that starts with `rx=` ends with `overrun=` and `dropped=`. Everything before them is unchanged.

### Security
- Transmit gate: a frame pasted on the USB console no longer satisfies a transmit condition. Ignition, bus traffic and
  the state frames (`260`, `361`, `126`, `227`) must come from the CAN controller, as `docs/en/safety/transmit.md` says;
  before, only frames pasted in the panel were refused. Pasted frames still drive everything else as before.
- With transmit arming saved but not active yet, `POST /api/restart` from the home network is refused (`403 ap_only`):
  that restart would activate it. From the device's own network it works as before; the panel disables both buttons.
- `merge_image.py` refuses a transmit image also by its content (the identity marker), whatever the environment is
  called, and every name that contains `tx`.
- When the stored transmit arming cannot be cleared, a program switch asked for by the user is refused (step `flash`,
  detail `cantx`), so the other program never starts armed. The automatic return after a failed start still happens.
- A mistyped command on USB (for example `wfi pass ...`) no longer lands with its text, and so with the password, in the
  log of the web panel. The text is printed on USB only.

### Fixed
- `archive save` never writes flash while the CAN transmitter window is open, and the gate refuses with
  `flash write in progress` while that copy runs. Before, a setting change during the copy could end in a
  `transmitter window exceeded` latch.
- Transmit gate: the 20 ms window and the settle time before the frame are counted from the moment the transmitter
  opens, not from the start of the loop pass. Before, slow work earlier in the same pass could cause a false latch or a
  settle time that was too short.
- USB: the lines `#car`, `#car2` and `#key` are sent whole or not at all and always start at the beginning of a line.
  The USB transmit buffer is 1024 B (was 256 B, shorter than the longest `#car2` line). The line format is unchanged.
- An update or a rollback over USB is no longer undone after 60 s when Wi-Fi is held after crash restarts: in that state
  USB is the only way to repair the device.
- Update with a change of the operating mode: the mark that keeps the previous mode from coming back by itself now
  survives a power cut before the restart (settings memory; before, only RTC memory).
- The main loop watchdog (5 s) runs from the start of `setup()` and in the builds without network too. An update that
  hangs while starting now goes back to the previous program without cutting the power.
- When a program switch fails after the stored transmit arming was cleared, the state says so (`armNext` false and a
  `[cantx]` line). Before, it still promised an armed next start.
- The panel over USB: the main loop waits at most 2 ms for the shared data (was 100 ms per read), then answers
  `503 busy`; radio, beeps and CAN go first.
- `cantx reset` after `transmit error counter` says that only a restart clears the counter of the controller.
- Panel, CAN tab on a wide window: the live view ends inside the window again (the status tiles had pushed its last
  rows, the newest frames, below the edge). Checked in a browser with `mock_device.py`; test in `panel_logic`.
- Sleep: with a working CAN driver that gets no usable frame from an active bus (wrong bus speed, or only 29-bit
  frames) the device no longer sleeps and wakes again every 30 to 60 s for the whole drive. Bus errors and dropped
  29-bit frames now count as bus activity, and one `[can] the bus is active but no usable frame arrives` line is
  printed. A silent bus sleeps as before.
- `dump` on USB: a `can0 ID#DATA` line is sent whole or not at all. Before, it went out in up to ten pieces, and with
  a full USB buffer a valid looking line with wrong data could come out. The line format is unchanged.
- A firmware upload over USB no longer switches Wi-Fi on when the network is off or held after crash restarts.
- ACC, reverse, lights and the parking beep can no longer come back for a moment 49.7 days after the last frame
  (wrap of the millisecond counter); the same for the app link colour of the LED after 24.9 days.
- `restart` on USB: the last line is no longer discarded together with the transmit buffer.
- A parked car: a tablet that stays connected on USB no longer keeps the device awake and Wi-Fi on with a low battery.
  When 12 V is present and stays below the limit for a panel client for 30 s, USB does not count. On the bench
  (no 12 V) USB keeps it awake as before.
- `car watch` on USB: while nobody reads the port, no lines are queued. Before, up to 1024 B of old lines, old `#key`
  presses included, came out when the app opened the port again.
- A slow Wi-Fi client of the panel no longer blocks the panel over USB: JSON answers are built under the shared lock and
  sent after it.
- Update over Wi-Fi: the state of the car is checked again after the wait before the first erase (reverse or parking
  sensors in that moment now give `409 car_busy`).
- Crash counter that holds Wi-Fi: a crash of a newly uploaded program is no longer counted against the program that
  comes back.
- A short foreign image written over a longer program of this project is no longer offered as the program to go back
  to: the identity marker is searched only up to the end of the image.
- `stackHttpFree` in `/api/status` is that of the web task also when it is read over USB (before, the main loop's).
- Panel, CAN tab: with a car profile other than the one the names belong to, frame names are hidden and a note says
  that only the known VIN frames are masked.
- Download of the saved CAN archive copy stops when a new copy starts meanwhile (before, old and new blocks could mix).
- Panel: a second question while one is open answers the first with "no"; before, one click confirmed both.
- `tools/release_sign.py`: openssl is never taken from the current directory or from the release directory (on
  Windows a file planted next to a downloaded release could fake the result); `verify` names every file the signed
  list does not cover as `NOT CHECKED`.
- Release workflow: a version tag is refused unless the section of that version in this file has a status line that
  names the bench (`tools/check_release_status.py`); the earlier check looked for a phrase no longer used.
- Checks: `scan_private.py` reads UTF-16 text and the members of ZIP containers (3MF); `check_excluded.py` ignores
  letter case; every file in `firmware/test_data/captures` except its README is ignored by git and refused by
  `release_check.sh`; a missing Node fails the release check; the compiler package of the host tests is pinned;
  `check_no_can_tx.sh` also refuses the second TWAI driver interface; `test_panel_auth.py` ends with code 1 on a
  failed check
  and puts the user's key table back; `docs_smoke.sh` works without the private recordings and runs in
  `release_check.sh`.
- Docs: `ROADMAP.md`, the hardware overview and "Future boards" say what is already done (board v2, CI, licences);
  the economy mode bit of `036` in the car description is no longer called "ignition on, engine off".

## [2.5.2] - 2026-12-22

A small panel release: only the look of the web panel changed, everything else behaves as 2.5.1.

**Status: tried on the bench only.** Every environment compiles and the host tests pass; the panel was checked in a
desktop browser against the mock device (tablet, phone and small window sizes). Nothing was checked in a car.

### Changed
- Panel: the status bar (CAN, Radio, Sensors, Transmit) looks like the status strip of the Android app: four equal
  tiles 76 px high, 8 px apart, radius 12, padding 12; caption 17 px normal weight above the value 22 px semibold,
  left aligned, captions in sentence case. A narrow phone screen and the small car window (height up to 420 px) keep
  smaller text. Pressing a tile darkens it as in the app. Only CSS changed; CAN, the radio link and transmission are
  untouched.
- Panel: the warning amber is the one of the app (`#FFB800` dark, `#755500` light, earlier `#FDD835` / `#946000`);
  it is used for every warning in the panel. The panel guides no longer call the armed Transmit tile blue: it is
  filled with the accent colour.

## [2.5.1] - 2026-12-20

A patch release about privacy and the repository; the firmware behaves as 2.5.0 (only the version string changed).
The history of the public repository was rewritten: the commits and the tags v2.0.0 to v2.5.0 have new hashes (tag
v2.5.0 is now commit `784d8fa`, earlier `d271c58`); the files of the earlier releases are unchanged.

**Status: tried on the bench only.** Every environment compiles, the host tests pass with the car recordings on the
maintainer's computer and without them on CI; the desk board runs this build. Nothing was checked in a car.

### Security
- The recordings of the reference car (`firmware/test_data/captures/*.log`, the console file of 2026-11-19) are no
  longer published: they were removed from the whole history of the public repository and stay on the maintainer's
  computer. `.gitignore` names them and `tools/release_check.sh` refuses them (step `captures_untracked`).
- `tools/scan_private.py` keeps no private values in the repository any more, not even as hashes: they come from a
  local list (`--extra`, `SCAN_PRIVATE_LIST` or `~/.espcanbox/private_values.txt`); without it only the generic
  rules run. The old hashed list was removed from the history too.
- The reference car pages no longer give the warranty start date, the engine, the gearbox or the document they were
  read from (also removed from the history).

### Added
- `firmware/test_data/synthetic/psa_demo.log`, a generated PSA AEE2010 recording (90 s: ignition, engine, lights, a
  door, reverse with the rear sensors, driving), and its generator `firmware/tools/make_demo_capture.py`. The panel
  demo in the README and the quick start uses it.

### Changed
- Host tests without the car recordings (CI, a fresh clone): every run on a recording is skipped and the rest is
  compared with the part of the reference that needs none; the summary gives the number skipped.
  `REQUIRE_CAPTURES=1` makes missing recordings a failure; `tools/release_check.sh` sets it outside CI.

## [2.5.0] - 2026-12-20

A minor release: the device keeps a copy of the newest part of the CAN archive in flash before deep sleep, the
tablet line `#car2` carries the speeds frame `0B6`, and the panel follows the look of the tablet apps (minimum
contrast in both themes, parking zones without green, red open doors, shorter messages). The console line formats
and the panel API stay backward compatible (`FW_API_VERSION` 1); the new query parameter, field and console commands
are additive.

**Status: tried on the bench only.** Every environment compiles and the host tests pass (including the copy format
and the `0B6` field on car captures). On the bench (board v2, USB power, no CAN bus) `archive save` with a temporary
synthetic fill copied 383 blocks (1.5 MB) in 4.9 s onto erased flash and 9.5 s over a previous copy, the longest
single step 24 ms; the copy survived a restart and a reflash and a flash dump read back 383 of 383 valid blocks. Over
Wi-Fi with the device password the copy downloaded in 12 pages (`401` without the password, the file name and the
header line as described). **Not checked yet:** the copy started by a real deep sleep (a USB-powered board does not
sleep), `503 no_saved` and `503 saving` over Wi-Fi, the download button clicked in a browser, `v0B6` from a real
bus, the behaviour in a car, the new panel colours on a phone or tablet.

### Added
- CAN archive copy before sleep: before deep sleep the device copies the newest part of the CAN archive (PSRAM) to
  the flash data partition `spiffs` (1.5 MB, up to 383 blocks of 4 KB, about 55 min of bus traffic), only after at
  least 2 min of bus traffic in that run; the copy stays until the next copy. Download: `GET
  /api/canarchive.log?saved=1` (same pages and `mask` as the live archive; `503 no_saved`, `503 saving`) and the
  panel button **Download the copy from before the last sleep** in the CAN tab. Console `archive` (status) and
  `archive save` (make a copy now, bench). Format `lib/core/archive_save.h`; the mock serves it too.
- Tablet line `#car2` (USB `car watch` and `GET /api/watch`): new last field `v0B6` with the raw `0B6` frame
  (speeds), `-` when it never came or is older than 3 s, as the other fields. The tablet app uses it to tell
  "stopped" from "moving" (no app self-update while driving) without the `dump` stream. Additive: older clients
  read the fields by name. The line is now up to 263 bytes, so it is written to USB without the 256-byte printf
  buffer (`conUsbWrite`) and the watch ring accepts lines up to 288 bytes. Receive only, nothing goes to the bus.
  Host tests `tablet_lines` and `car_state` (0B6 on both car captures).
- Panel dictionaries: key `modal.close` ("Close") in all six languages, for the Android app's sheets with nothing to
  save (choice lists, information); "Cancel" stays for discarding changes. The panel itself does not use it yet;
  `tools/check_i18n.py` lists it in `APP_ONLY_KEYS`, so it is not reported as an orphan.

### Changed
- Panel: buttons, fields, cards, status tiles, chips and the header and tab bars have an outline of at least 3:1
  against the background in both themes (new colour `--edge`; before it was about 1.2:1 to 1.4:1 and a button
  was hard to see on a white background). Red text in the dark theme and amber text in the light theme now reach
  4.5:1; the red and amber backgrounds under text have their own colours (`--bad-fill`, `--warn-fill`). Same rule
  as the tablet apps.
- Panel: the parking sensor zones use the near / middle / far palette of the tablet apps: red `#ff3b30` (zones
  0-1), amber `#ffb800` (2-3), white with a dark outline (4-5), nothing lit for 6-7; no green, so the bands stay
  apart for colour-blind users. Before: five colours with green for "far" and a separate orange for zone 1-2.
- Panel: open doors on the top view and in its legend are red (`--bad`), as in the tablet apps (before: the
  accent colour). The question dialog is up to 560 px wide (was 520 px), the text sheet width of the apps.
- Panel: six messages shortened to about 50 characters in every language (a message fits one line):
  `tx.not_saved`, `err.car_busy`, `keymap.saved`, `radio.keytest.beside`, `park.vol_low`, `console.no_wifi`.

## [2.4.0] - 2026-12-17

A minor release: one image for many cars (choose the car profile, the radio protocol and the CAN bus speed in the
panel or on the console, no compiling), 12 experimental listen-only car profiles from public frame descriptions, an
experimental Raise (VW) radio line, a CAN archive in PSRAM and panel improvements for small windows. The console
line formats and the panel API stay backward compatible (`FW_API_VERSION` 1); the new endpoints, commands and
fields are additive. The transmitting builds stay fixed to their car and radio.

**Status: tried on the bench only.** Every environment compiles and the host tests pass. On the bench (board v2,
USB power, no CAN bus) a local build of this tree in `decoder_wifi_v2` stored a choice, restarted with `vw_mqb` /
`raise` at 500 kbit/s and with `hyundai_kia` / `none` at 250 kbit/s (listen only), refused an unknown car and an
unknown bus speed over the USB `api` line, and found 6 MB of PSRAM for the CAN archive. **Not checked yet:** every
experimental car profile and the Raise line in a car and with a radio, the CAN archive under bus load, the panel
over Wi-Fi on real hardware, the images built by the release workflow on real hardware.

### Added
- Car and radio choice without compiling (one image for every car): panel, System tab, card **Car and radio**;
  console `profile`, `profile set CAR RADIO [BITRATE]`, `profile default`; `GET` / `POST /api/profile`, also over
  the USB cable (`api <id> GET /api/profile`). Stored in NVS (key `profile`), takes effect after a restart; a name
  the image does not have falls back to the build's pair. The transmitting builds (`decoder_tx_wifi*`) stay fixed
  to their car and radio (the transmit allow list belongs to them): their list has one entry and `POST` is refused.
  Registry `src/profile_select.cpp`, text format `lib/core/profile_choice.h` (test `test_host/profile_choice.cpp`).
- 12 experimental car profiles, listen only, never drive the 12 V outputs (`lib/car_dbc`): PSA AEE2004 (PSA-RE),
  PSA AEE2010 high-speed bus, VW MQB, VW PQ, Hyundai / Kia, Toyota 2017+, Honda, Mazda 2017+, Subaru Global,
  Chrysler / Jeep / Dodge / Ram, Ford CGEA 1.2, Mercedes E 350 2010 (opendbc, MIT). Reverse gear, doors, lights,
  speed and outside temperature where the source has them (a signal whose meaning the source does not state is left
  out); not checked in those cars. DBC signal reader
  `lib/core/dbc_signal.h` (Intel and Motorola bit order), test `test_host/dbc_profiles.cpp` (frames written by hand
  from the source layout). Guide: `docs/en/make-it-yours/choose-your-car.md`.
- Experimental radio line Raise, Volkswagen variant (`lib/radio_raise`, id `raise`): keys `01`..`07` and doors,
  same framing as XP; no acknowledgement. Test `test_host/radio_raise.cpp`, description `radios/raise-vw/protocol.md`.
- Panel signal check: last value and age of reverse, doors, lights, speed and outside temperature of the active
  profile (`Decoder::liveSignals`, field `live` of `GET /api/profile`). Texts in all six panel languages.
- CAN archive (BUGFIX 35, step 1): the builds with network keep hours of bus traffic in the module's PSRAM
  (up to 6 MB, about 3.5 h at 218 frames/s): a frame only when its data change, plus a snapshot of every ID and
  the controller counters every 10 s. Download in the panel, CAN tab, **Download archive** (`GET
  /api/canarchive.log`, the recording format, in pages of 32 blocks joined by the panel, VIN masked by default;
  `503 no_archive` without PSRAM). Format and
  ring without hardware in `lib/core/can_archive.h` (lock-free reading: a block is copied like a seqlock), test
  `test_host/can_archive.cpp` (two recordings from the car: every change of a value kept with its exact time).
  The archive is in RAM: a restart and deep sleep clear it; a copy to flash before sleep is the next step.
- Build: PSRAM enabled in the builds with network (`-DBOARD_HAS_PSRAM`, `board_build.arduino.memory_type =
  qio_opi` for the octal PSRAM of the N16R8 module). No PSRAM found at start = archive off, the rest runs.

### Changed
- Panel, System tab: when **Roll back to the previous one** is greyed out, a line under the buttons says why (the
  other slot is empty, not scanned yet, holds firmware without this device's marker, will not boot, or was refused
  by the image check). Logic `LOGIC.rollbackWhy` (test `tools/test_panel_logic.js`), texts in all six panel languages.
- Panel: compact layout for a small window (lower than 420 px, e.g. a live app window in a car launcher, about
  400 x 240): the header scrolls with the page, one short row of tabs, smaller status tiles, the login form fits the
  window (password and **Log in** side by side). The full layout returns when the window grows, without a reload.

## [2.3.0] - 2026-12-14

A minor release: a Wi-Fi line stream for tablets (`GET /api/watch`), a faster reverse-gear line, a steadier
blind spot / parking sensors state in the radio, recognition of the radio's `C5` frame, a higher transmit
rate limit (transmit builds only; the release images never transmit) and reworked German, Spanish, Russian
and Ukrainian docs. The console line formats and the panel API stay backward compatible (`FW_API_VERSION` 1);
the new endpoint and field are additive.

**Status: tried on the bench only.** Every environment compiles and the host tests pass. On the bench (board v2,
USB power, no CAN bus) a local build of this tree in `decoder_wifi_v2` sent `#car` 3 ms after a pasted `0F6`
frame changed the reverse gear, and `decoder_tx_wifi_v2` started disarmed and refused `set 01 01`. **Not checked
yet:** anything in a car, the `/api/watch` stream over Wi-Fi on real hardware, the `C5` frame from a real radio,
the images built by the release workflow on real hardware.

### Added
- `GET /api/watch`: a long-lived stream (chunked `text/plain`) of exactly the lines of the USB `car watch` (`#car` on a
  change and every 2 s, `#car2` every 1 s, `#key`), so a tablet over Wi-Fi gets every change at once instead of polling
  `/api/status`. Same login as the other `/api/*`; one client at a time (a new stream closes the older one); lines go
  through a 2 KB ring buffer to a separate sender task with non-blocking sends, so the CAN and radio loop never waits;
  a slow client loses lines and then gets `# watch: dropped N lines`; a client that accepts nothing for 10 s after
  the socket buffer filled is closed. The HTTP server takes 8 connections (was 7; one for the stream).
  `/api/status` `sys.stackWatchFree` (additive). Older firmware answers 404. Logic
  in `lib/core/watch_stream.h` (host test `watch_stream`), the mock device serves it too.

### Changed
- CAN transmission (transmit builds only): the per-minute limit is 30 frames (was 10); fast clicking in the radio's
  vehicle settings was refused in the car. The `1A9` release frame after a confirmed press (build with
  `CAN_TX_1A9_RELEASE=1`) no longer counts against the limit and no longer needs two free slots: it passes every other
  gate check and needs a credit that only an accepted counted frame gives (one, valid 3 s). Allowed frames unchanged.
- Frame `38` to the radio: the blind spot (`227` 3.0) and parking sensors (`227` 1.6) button-LED bits are taken only
  with the ignition on (`0F6` byte 1 `88`/`8E`), not in reverse, at least 500 ms after a reverse or ignition change
  and 3.5 s after ignition on (LED test); otherwise the radio gets the last valid value (right after the device
  starts, before any value was taken, the decoded value passes as before). Before, these LED dips in
  reverse and with the ignition off reached the radio as "blind spot off" (the Simple Soft box did the same). Logic
  `vset::holdButtonLeds` (host test `settings_38`).
- `car watch`: a change of the reverse gear sends `#car` at once instead of at the next 50 ms check; `#car2` moves to
  the following check. Line formats unchanged (`tablet::carWatchStep`, host test `tablet_lines`).

- Docs: the German, Spanish, Russian and Ukrainian pages and READMEs were rewritten to read naturally.

### Fixed
- Radio link: the radio's `C5` frame (length byte 2 but five data bytes, checksum over all five) is recognised as one
  frame and handed to the logic without an acknowledgement; it is no longer counted as a bad checksum plus garbage
  (`length mismatch` keeps counting it). A `C5` whose last bytes held `2E`, `FF` or `F3` no longer loses the next frame.

## [2.2.0] - 2026-12-14

A minor release: the fix of CAN transmission in the car (transmit builds only; the release images never
transmit), the firmware variant in the image, a user beep tone and a sleep log. The console line formats and
the panel API stay backward compatible (`FW_API_VERSION` 1); new fields and lines are additive.

**Status: tried on the bench; the transmit fix was tried in one car.** Every environment compiles and the host tests
pass. On the bench (board v2, USB power, no CAN bus) a local build of this tree in `decoder_wifi_v2` passed a USB self
test (version and `env=`, transmit refused, driver lines, `sleeplog`, `tone`, a pasted `0E1` frame), and
`decoder_tx_wifi_v2` started disarmed and refused `set 01 01`. In the car (board v2) a build of the same transmit
code without the RX pull-up sent 10 frames, all acknowledged, TEC 0. **Not checked yet:** the images built by the
release workflow on real hardware, the web panel of this version on a phone, sound through a speaker on board v2.

### Added
- Beep tone chosen by the user: console `tone 300-2500` / `tone default` and a **Beep tone** slider with a
  **Car tone** button in the web panel (Dashboard, parking card). Used for the parking sensor beeps and the
  `test` beep; stored in the settings (NVS key `tone`), not in the settings backup (older firmware refuses an
  unknown backup field). Default unchanged: the tone of the car's own buzzer (498 Hz). `GET /api/status` gets
  `audio.toneHz`, `toneSet`, `toneDefaultHz`, `toneMinHz`, `toneMaxHz` (additive). Logic in
  `lib/core/beep_tone.h` (host test `beep_tone`), panel command in `LOGIC.toneCmd` (`panel_logic`).
- Console `sleeplog`: deep sleep log kept in RTC memory (survives sleep and restarts, lost on power loss): how many
  times the device slept, was woken by the bus or restarted, and for the last 8 sleeps the time awake before, the
  sleep length, what woke it and how long ago (RTC clock, a few % off; no calendar time). New `[sleep]` lines only
  for this command; `stat` and the other lines are unchanged. Logic in `lib/core/sleep_log.h` (host test `sleep_log`).
- Firmware variant in the image: the last marker byte (until now reserved, 0) says the board, the transmit extras
  (`1A9`, release frame) and the `generic` / `custom` profile. `GET /api/status` gets `sys.env` (variant name, equal to
  the PlatformIO environment and to the release file `<env>-<version>.bin`, `null` for older images) and `sys.board`;
  `GET /api/ota/status` gets `other.env`; console `ver` ends with `env=` (additive). An updater picks the image of exactly the
  same variant. The web panel shows the variant (System) and before an update compares the file with the running
  program: a different variant needs a separate confirmation. Logic in `lib/core/fw_variant.h` (host test
  `fw_variant`) and `LOGIC.fwVariant` (`panel_logic`).

### Changed
- Web panel, restart after an update or from System: when the device holds the restart back (radio ACC on or the car
  needs it, `sys.restartPending` with `car.acc` / `car.busy`), the panel says to switch the ignition off and keeps
  waiting up to 30 min instead of reporting that the device did not come back. After updating to a transmit
  program it says that transmission is disarmed and how to arm it. Texts that read as if the user had to act
  while the device acts by itself were reworded (6 languages). Logic in `LOGIC.restartHeldByCar` (`panel_logic`).
- Panel page budget 64 KB gzip (was 56 KB): the page with the tone and the variant check is about 57 KB.
- Web panel, vehicle settings: the result "refused" no longer says only "firmware without transmission"; in a
  transmit build it also means disarmed or blocked (for example after the transmit error counter lock), so the text
  points to the CAN transmission card.
- Console `test`: the test beep plays the sensor tone (498 Hz, or the chosen `tone`) instead of a fixed 1000 Hz.

### Fixed
- CAN transmission in the car (2.1.0, transmit builds): every frame went unacknowledged and the gate locked after one
  frame (TEC 136). 2.1.0 enabled the internal pull-up of the CAN RX pin after the driver started; without that call
  the same build and 2.0.0-rc.1 were acknowledged in the car (board v2, 08.12.2026). Why the call breaks
  transmission was not found; the call is removed (board v2 has its own 10 k pull-up on RX).

## [2.1.0] - 2026-12-08

A minor release: new features (board v2, firmware update and rollback over USB, `vcal`, the USB `api` line)
and fixes; the console line formats and the panel API stay backward compatible (`FW_API_VERSION` 1).

**Status: tried on one board v2 on the bench and in one car; not every check was run.** Every environment
compiles and the host tests pass. On the bench (board v2, ESP32-S3 module, USB power) a local build of this tree (before the version
number was raised, so it reports 2.0.0) in `decoder_tx_wifi_v2` with transmit disarmed passed a self test over USB (version,
transmit disarmed, CAN driver, audio, radio UART; no bus on the bench). In the car (Peugeot 508 SW 2015, Android
head unit with the XP protocol) the same build on board v2 brought up the radio link, which played with ACC
switched as expected; supply current while working 64-73 mA. **Not checked yet:** the
head unit's backlight control, the sleep current of board v2, sound through a speaker on board v2, and the
images built by the release workflow on real hardware (they are built from the same tree).

### Added
- Firmware update over the USB console (images with the network panel): `ota begin <size> <sha256>`,
  `ota data <offset> <base64>` (up to 512 bytes per line), `ota end`, `ota abort`, `ota status`, answered with
  `#ota ok ...`, `#ota retry offset|data <next>` (the session goes on) or `#ota err <reason>` (the session ends). For a
  tool or the tablet app that reaches the device only through the USB cable; the `api` line still refuses the upload.
  Same rules as `POST /api/ota`: shared claim (never together with an upload over Wi-Fi), CAN transmit gate blocked
  and lost `0F6` tolerated during the session, refused while reversing / sensors active, image header, SHA-256 of
  the whole file, device marker (same product, panel present, same mode and CAN transmit capability: no consent
  parameters over USB), CAN transmit arming cleared before the switch, restart after the ignition is off, then the
  usual confirmation or automatic rollback. 30 s without a line ends the session. USB lines in these images may be
  up to 719 characters. `/api/cmd` refuses `ota` lines (`usb_only`). Logic in `lib/core/usb_ota` and
  `lib/core/fw_sha256` (host test `usb_ota`), flash side in `src/net/ota_usb.cpp`; description in
  `docs/en/reference/console.md`. Tested on the desk board (05.12.2026): full image, restart, `state=valid`.
- `GET /api/ota/status` over the USB `api` line (read only): the same JSON as over Wi-Fi without the slot scan
  (`other` from the last Wi-Fi scan), plus a new `usb` object at the end (`state`, `next`, `size` of the USB
  session); `busy` now also covers the USB session. Host test `api_line`.
- `POST /api/ota/rollback` over the USB `api` line (empty body allowed, consents `force=1` / `mode=1` in the
  query): the same checks as over Wi-Fi, now in one pure function `rollback::decide` (`lib/core/ota_rollback.h`)
  used by both. The other slot is scanned for the marker by the main loop, one 4 KB chunk per pass, after the
  first `GET /api/ota/status` over USB (`SlotScan`, paused while the car needs the device). Host test
  `ota_rollback`. Without it the remote panel through the tablet could not go back to the previous program.
- Board v2: `firmware/boards/board_v2.h` (`-DBOARD=V2`) and the environments `listen_wifi_v2`, `decoder_wifi_v2`,
  `decoder_tx_wifi_v2`. Every GPIO is the same as on prototype v1 (checked against the netlist of the ordered board);
  the 12 V divider measures at the input, so the console says `supply=... (at the input)`, the panel label follows
  the new `/api/status` field `car.batteryPoint`, and the Wi-Fi stay-awake threshold is 11.8 V instead of 11.0 V.
  `tools/check_no_can_tx.sh` covers the new environments. Release images now include `listen_wifi_v2` and
  `decoder_wifi_v2` (still no transmit image). Tested on one v2 board on the bench and in the car (see Status).
- Console: `restart` (USB only; refused while the car needs the device, while the radio has ACC unless `restart force`,
  while a settings write is waiting, and while new firmware awaits confirmation or an upload or rollback runs). The
  rule is a pure function (`cantx::restartAllowed`, `cantx::parseRestart` in `lib/core/can_tx_arm`, host test
  `can_tx_arm`), and `/api/cmd` (panel console and the USB `api` line) now refuses the line with `usb_only` instead
  of queueing it for the main loop to refuse. The start banner names the board
  (`# profile: ... board=proto_v1`).
- USB lines for the ESPCanBox tablet app, ported from 1.0.0 with the same line format (the app parses it):
  `car` prints one `#car ign= acc= rev= ill= doors= vbat= temp= park= s260=` line; `car watch` makes the device send
  `#car` after every change and every 2 s, `#car2 t0= t1= t2= air= p126= l227= e3E1= h2AD= v1E8= v2A7= v267=`
  (raw frames 221 2A1 261 350 126 227 3E1 2AD 1E8 2A7 267, `-` when older than 3 s) every 1 s and `#key KK S` for
  every key event, until a restart. The car state keeps the frames 221 2A1 261 350 2AD 1E8 2A7 267 for this
  (read only). Formatting in `lib/core/tablet_lines` (host test `tablet_lines`).
- USB command `api <id> <GET|POST> <path> [body]`: the web panel over the cable, answered with
  `#api <id> <code> <n>/<total> <base64|->` lines (120 B of content per line). Allowed: GET hello, status, log,
  frames, table, keymap, settings, trace.log (last 350 frames) and POST cmd, keymap, lang, settings, the same
  functions as the web panel; firmware upload and rollback, password, Wi-Fi, restart and page files: 403
  `usb_forbidden` (Wi-Fi and password have their own USB console commands). An allowed POST without a body: 411.
  USB counts as a client on the device's own network (`cantx::Source::PANEL_AP`) for `/api/cmd`. These panel
  handlers now build their response through one interface for HTTP and USB, under a shared lock. Parsing and chunking in
  `lib/core/api_line` (host test `api_line`).
- Console `vcal`: supply voltage calibration. `vcal 14.70` (meter at the battery) stores the offset to the board's
  own measurement (-500..2000 mV, NVS key `vcal`), `vcal reset` removes it. `stat`, `#car` and the panel then show
  the battery voltage (`supply=14.70V (calibrated, rail 13.90V)`, panel label "12 V battery (calibrated)").
  Panel API: `car.batteryV` is the calibrated value, new `car.batteryRailV` (always the measuring point) and
  `car.vbatCal` (mV, 0 = none); additive. Not in the settings backup; the Wi-Fi power policy keeps the
  uncalibrated rail. Logic in `lib/core/vbat_cal.h` (host test `vbat_cal`).
- Panel, System tab: card "Supply voltage calibration" (meter voltage, **Calibrate** = `vcal X.XX`,
  **Remove calibration** = `vcal reset`, sent through `POST /api/cmd`; state from `car.vbatCal`, `car.batteryRailV`,
  `car.batteryV`). The form checks 6-20 V, 12 V present and the offset range before sending, and waits for the
  stored offset in the state. Dictionary keys `vcal.*` in all languages (de, es, ru, uk machine-translated); the
  tablet app uses the same keys. Form logic in `LOGIC` of `web/app.js` (test `panel_logic`); the panel mock
  (`tools/mock_device.py`) answers `vcal`.
- `hardware/board-v2/enclosure/`: two-part printed case for board v2 (black PETG, white logo inlay), generator,
  STL and Bambu 3MF files, checks (collisions, overhangs, FEA load cases).

### Changed
- Supply voltage shown by `#car`, `stat` and the panel (`car.batteryV`, `car.batteryRailV`) is the mean of the last
  16 samples taken every 50 ms (800 ms) instead of one ADC reading, so the three show the same steady value (single
  readings varied by about 0.16 V on board v2). While the mean is not full (12 V just appeared) or the samples are
  older than 500 ms, one reading is used as before, so a supply change is not reported later. Line format
  unchanged. Logic in `lib/core/supply_min.h` (host test `supply_usb`).
- Web panel header: the tab bar (Dashboard, CAN, Radio, Console, System) now sits in the top row next to the
  logo, the four status tiles in their own row under it (controls above, information below); the whole header
  stays sticky. On a phone the tab bar stays at the bottom of the screen.
- Web panel: colours follow the ESPCanBox app brand (accent #B2C246, graphite background #0E0F10 and cards #151617,
  text #F4F3EE); the light theme uses a darker accent (#5F6D12) for contrast, the "far" sensor zone keeps its own green.
  Layout and functions unchanged.
- Web panel: a status bar with four tiles (CAN, Radio, Sensors, Transmit) on every tab replaces the fixed
  "CAN: listen only" badge; everything about CAN transmission moved from the CAN bus card into one
  "CAN transmission" card (state, last radio command, standing "Schedule restart" / "Undo arming" row, "Disarm"
  without a question and apart from "Arm"). `cantx on` and `vset on NN` typed in the Console tab now ask
  like the button does. The panel remembers the last tab; action buttons are no longer small (36 px);
  the Console tab shows one line of car state above the log and has `cantx` / `vset` buttons; a refused
  console command also goes into the log; a recording that was not downloaded is not replaced without a
  question (and the browser asks before the page is closed); the status tiles go grey after 3 s without
  data; restart questions say that a restart is refused while reversing or with the sensors active and
  waits for the ignition off.
- Panel API: `/api/status` has a new field `car.busy` (the car needs the device: reverse or active sensors).
  The panel uses it to disable the test beep and to explain a refused arming. Additive; older panels ignore it.
- CAN: the RX pin keeps its internal pull-up while the driver runs (an empty transceiver socket flooded the
  controller with errors).
- Console: `help` prints four short lines (the single line was longer than the console buffer and was cut);
  `key`, `kd`, `ku`, `vol` and `map` check their arguments (`key ZZ` sent code 00, `vol abc` muted the beeps until a
  restart, `map 9B 1FF` was stored); `ver` ends with `tx=built|none net=yes|no`; `stat` has a line with the console
  switches (`dump`, `rxlog`, `keys`, `doorswap`); refusals and deferred writes say what to do; the start banner names the safe state after a driver
  error and an arming that is stored but not active. The `can0 ID#DATA` line format is unchanged.

- Status LED shows the app link: green = CAN frames and an app connected, blue = frames without an app (was
  green), dim green = app connected without frames. "Connected" = a USB line (the ESPCanBox app sends `car watch`
  every 2 s) or a panel request with the password over Wi-Fi in the last 5 s. Red and yellow keep priority.
  Pure function `statusLedState` / `appLinkRecent` in `lib/core/loop_policy.h` (host test `loop_policy`).

### Fixed
- Status LED on the Waveshare ESP32-S3 module showed red instead of green (the module LED takes red and green
  swapped compared to the WS2812B order of the Arduino core; bench test on proto v1). New board macro
  `BOARD_STATUS_LED_SWAP_RG` (1 on proto_v1 and v2, default 0), pure function `ledWireColour` in
  `lib/core/loop_policy.h` (host test `loop_policy`).
- USB console: lines longer than about 256 characters (`ota data`, long `api` requests) lost bytes. The USB
  receive buffer had the default 256 bytes, and the USB Serial/JTAG port drops what does not fit (no flow
  control). The buffer is now 4096 bytes; hosts still wait for the answer before sending the next line.
- CAN transmit: `cantx` `refused` counted every loop pass in which a setting change or the `1A9` release waited
  for the gate pause after a frame (about 135 per button press). A busy gate is no longer asked, so `refused` counts
  real refusals only (disarmed, no ignition, limit ...). A button press refused because the per-minute limit has
  no room for the press and its release was not counted at all; it is counted now. Limits, pauses and the allow
  list are unchanged, as is the behaviour on the bus; host tests `button_release`, `settings_change`.
- Console, additive fields at the end of existing lines (older tools keep working): `stat` shows the lowest supply
  since the start (`min=`, mean of 200 ms sampled every 50 ms; a cranking dip was not visible before);
  `[diag] ... compared=-|0|1` says whether the parking sensors check after a wake-up already ran
  (`park-flips-asleep=0` before it meant nothing); `radio` prints `bad length=` (was only in the panel API).
- Radio link counters: the malformed `C5` frame some radios send (`2E C5 02` followed by five data bytes and a
  checksum over all five) was counted as one bad checksum and three garbage bytes each time, so both counters rose
  on a healthy line. It is now recognised and counted apart: `length mismatch=` at the end of the first `radio`
  line, `rxLengthMismatch` in `GET /api/status` (both additive). Counters only: the frame is still dropped and not
  acknowledged, and every byte is handled by the state machine as before. Host tests `xp_codec` (7 new checks) and
  the capture replays (`conformance`, `golden_stream`: 8 and 5 such frames, bad checksum now 0).
  When the USB host returns after 1 s or more (laptop waking up), the identification lines are printed again on USB
  (`# USB host back. version: ...`), because the start banner was lost. Logic in `lib/core/supply_min.h`,
  `lib/core/usb_host_watch.h` (host test `supply_usb`), `park_diag` test extended.
- Console `restart`: a 20 ms pause after the flush, so the line end of `[sys] restart now` reaches the host
  before the boot text.
- Web panel: logging in with a password containing characters outside Latin-1 (Polish letters, Cyrillic) failed
  with no message (`btoa` threw); the login header is now built from UTF-8 bytes, so the panel says "Wrong password".
- Deep sleep: a board with a supply divider no longer sleeps without 12 V (powered from USB alone). On a bench
  with a tablet as the USB host (which may send no USB start-of-frame packets until an app opens the port) the
  board fell asleep after 30 s and vanished from USB, and nothing could wake it. The supply is read once when the
  sleep timer runs out; in the car with 12 V nothing changes. The console says once
  `[sleep] no 12 V (x.xxV, USB power only): staying awake`. Rule in `lib/core/loop_policy.h`
  (`sleepPowerAllows`, host test `loop_policy`).
- Documentation: the host tests page lists `button_release`, `park_diag`, `console_alias`, `radio_stub`, `settings_backup`,
  `api_line` and `tablet_lines`. Comments: the 3.5 s settle time after ignition leaves only 0.5-0.8 s of margin
  (measured), engine start may show `89` instead of `92` in `0F6` (host test `settings_change` covers both),
  button state frames are `126` / `227`, the release follows the 500 ms gate pause.
- Web panel, CAN tab: the live preview grew to the height of the frame table (about 2000 px with 60-70 IDs), so
  the newest rows were far below the window; it is now limited to the window height. Auto-scroll of the preview
  and of the console stopped for good after the view changed size (window resize, rotated tablet); the size
  change no longer counts as scrolling away.
- Web panel, CAN tab: the ID filter matched only a full three-digit ID (`E1` showed nothing); it now matches
  every ID containing the typed text. Resume and the VIN switch dropped the rows collected for a filtered ID;
  the preview keeps its own list of the last 300 matching frames.
- Web panel, key swap editor: after a save while the car needed the device, after a settings import or a `map`
  console command the editor kept the old table and the next Save overwrote the newer one. The editor now keeps
  the typed rows after a save and is refilled whenever the device table changes and there are no unsaved rows.
- Web panel, beep volume: the slider could stay detached from the device state (a gesture ending on its
  starting value), the "below 15 %" note replaced a refusal, and a `vol` the device skipped (reverse or sensors
  active) was not reported. The slider now says so before sending, and reports when the new volume does not
  show up in the state within 3 s.
- Web panel, firmware update: the panel kept polling during the upload; the requests waited behind it, timed out
  and could show "No connection to the device" in the middle of flashing. Polling pauses while the image is
  sent. A language change while the chosen file was being checked could show the file summary and the
  acknowledgements twice. The state box showed raw API words (`ok` / `error`, `aborted`, restart reason
  `user` / `ota` / `rollback`); they are translated now (new dictionary keys in all six languages).
- Web panel, radio link counters: new row for `rxLengthMismatch` (frames whose length field does not match).
- New test `tools/test_panel_logic.js` (Node, no packages; run by `tools/run_host_tests.sh` when Node is
  installed) for the page-independent logic of `web/app.js` (object `LOGIC`).

## [2.0.0] - 2026-11-20

First public release: `FW_VERSION` in `firmware/src/version.h` is `2.0.0`, shown as such by the
console (`ver`), the panel and the names of the release files. It was prepared as the release
candidate `2.0.0-rc.1`; every entry of that candidate is in this section. It is a new MAJOR against
the private prototype firmware 1.0.0 that ran in the reference car before it, because the contracts
listed below changed.

**Status: bench-tested and tried in one car.** This tree compiles in every environment and passes
the host tests (the radio and output patterns are identical byte for byte with firmware 1.0.0). It
was bench-tested on an ESP32-S3-WROOM-1-N16R8 board
([bench test protocol](docs/en/testing/bench-test-protocol.md)). In-car trial on 2026-11-20 in
one car (Peugeot 508 SW 2015 with one Android head unit using the XP protocol): bus reception
complete with no lost frames and no bus errors, radio link, ACC timing, steering-wheel and panel
keys, doors, climate display, reverse and parking-sensor beeps, vehicle settings through frame
`15B` (six rows, both directions), deep sleep and wake-up from the bus. The experimental `1A9`
button frames (parking sensors, blind spot) and the optional frame after a press were exercised
only in an experimental build that is not part of the release images. **Not exercised in the
car:** the transmit guards (3.5 s after ignition-on, cranking, reverse); they are covered by host
tests only.

### Breaking changes against the prototype firmware 1.0.0

- **Product name and firmware marker**: firmware product `espcanbox`, marker `ESPC-FWID`, Wi-Fi
  `ESPCanBox-XXXX`, mDNS `espcanbox.local`, NVS namespace `espcanbox`. The Wi-Fi update refuses the
  prototype image in both directions: flash over USB once; the settings start empty.
- **Environment names** in English: `listen`, `decoder`, `listen_wifi`, `decoder_wifi`,
  `decoder_tx_wifi` (plus the new `listen_generic_wifi`); the old names are only comments in
  `firmware/platformio.ini`.
- **Console tags**: `[ust]` -> `[vset]`, `[klima]` -> `[climate]`, `[dzwiek]` -> `[sound]`; texts of the
  lines in English. Names in the lines: radio climate button `8A 09` is "fan" (was "intensity level"),
  the sound rows are "surround", "fader", "balance", "bass", "treble", "sound selection",
  "volume / loudness" (were "sound no. N"); `80 04`, `80 08`, `80 0E` print "unknown setting", and
  `80 0D` (Start/Stop) ends with "no known frame".
- **Panel API**: field `other.known` of `GET /api/ota/status` (was `other.centralka`). `api` stays `1`.
- **Climate trial with frame `364` removed**: the console command `climate` (and its alias `klima`),
  the `364` row of the transmit allow list with its content check, the 200 ms / 25-per-10-s fast lane
  of the transmit gate and the `364` bits are gone. Radio climate commands (`8A`) only print a
  `[climate]` line in every build.
- **Transmit list**: the default `decoder_tx_wifi` sends only `15B`; `1A9` is on the list only with
  `-DCAN_TX_EXPERIMENTAL=1`, and only with its two recorded contents (parking sensors, blind spot).
  The Stop and Start content `00 7F FF 00 FF 00 90 00` is refused by every build.
- **Vehicle settings**: `80 04`, `80 08`, `80 0E` are no longer in the table (the radio of the
  reference car never sent them); `80 0D` is no longer a `1A9` button item. A stored item mask loses
  the bits `08` and `0D` (it is filtered when read).
- **Radio screen data**: car language codes other than Polish are no longer translated for the radio
  (the language field keeps its previous value); the radio frame `C5` is no longer recognised (it is
  counted as unknown; it was always rejected by the parser for its length byte).

### Added

- Panel tour with screenshots (`docs/en/reference/panel-tour.md`, Polish copy): 111 pictures of the
  web panel from the mock device (English and Polish, desktop, phone and tablet), also used on the
  quick start, install, safety and reference pages; a one-command generator
  (`tools/make_screenshots.py` with `tools/screenshots.json`, new mock options `--demo-radio`,
  `--screenshot`, `--supply-v`, `--password-stdin`); an animated README logo
  (`docs/assets/brand/logo-animated.svg` with GIF fallbacks, built by `tools/make_logo_animation.py`).
- Two recordings of the session of 2026-11-19 in `firmware/test_data/captures/`
  (`centralka_konsola_20261119_150048.txt`: the radio frames the device received, with owner markers
  before each action; `centralka_can_20261119_150048.log`: the CAN frames of the same session). They are
  the evidence for 38 protocol constants in `radios/xp-simple-soft/provenance.md`; the host tests do not
  read them.
- `vehicles/peugeot-508-sw-2015/settings-map.md`: the 26 rows of the radio settings screen with their
  command numbers, the buttons of the radio climate screen and the rows of the sound screen; the
  climate panel bits of `350` / `2AD` checked with owner markers (`provenance.md`, `508.dbc`).
- Web panel: **Remember on this device** on the login screen (off by default). Ticked, the password
  is kept in the browser's `localStorage`, so every tab opens the panel without asking, also after a
  browser restart; unticked, it stays in `sessionStorage` of one tab as before. **Log out** forgets
  it in both places, a rejected password (`401`) is forgotten too, and a password change in the
  panel updates the saved copy ([Security](docs/en/safety/security.md#wi-fi-and-the-web-panel)).
- Car profiles chosen at build time (`-DCAR_PROFILE`): `PSA_AEE2010` (reference car, default),
  `GENERIC` (any car: listen only, no keys, no 12 V outputs, empty transmit list) and `CUSTOM`
  for your own profile; `firmware/lib/car_example` as a template compiled only in the host tests.
- Radio protocols chosen at build time (`-DRADIO_PROTOCOL`): `XP` (default), `NONE` and `CUSTOM`
  for your own protocol (`RADIO_PROTOCOL_CUSTOM_HEADER`, `RADIO_PROTOCOL_CUSTOM_OBJECT`; listen only
  on CAN: a transmitting build stops with an error); `firmware/lib/radio_example` as a template with
  an invented framing, compiled only in the host tests.
- `RadioProtocol` carries the whole radio side: framing (`encodeFrame`), parser of the radio frames
  (`rxParser`), acknowledgement byte, gap between frames, the power, key, parking, obstacle and
  version frames, decoding of the radio frames and commands, and two `const` tables (keys with a
  latch, state frames with a rate limit). The queue and state slots moved to the common session
  `firmware/lib/core/radio_session.*` (`RadioLink` is now that session with XP). Host test
  `radio_example`: a foreign protocol gets only its own framing and no XP frame; the stream to the
  radio with XP is unchanged byte for byte and in time (golden files). `tools/check_layering.py`
  rule 9: the radio path of the `Decoder` names no XP framing, parser or frame number.
- Car data for the radio screen through the profile and the protocol: neutral types
  (`SteeringAngle`, `TripData`, `OutsideTemp`, `EcoMode`, `ClimateState`, `DoorState`,
  `VehicleSettings` in `firmware/lib/core/vehicle_signals.h`), `CarProfile::decode...` functions
  (PSA: `firmware/lib/car_psa_aee2010/psa_signals.*`) and `RadioProtocol::encode...` functions
  (XP: `firmware/lib/radio_xp/xp_signals.*`). The template profile shows doors and a trip page;
  the host test `radio_stub` shows a foreign radio protocol getting the neutral data. The stream
  to the radio is unchanged byte for byte. Changing vehicle settings from the radio stays PSA code.
- Environment `listen_generic_wifi`: unknown car, listen only, with the web panel.
- Board pin files in `firmware/boards/` (`-DBOARD=PROTO_V1`), with compile-time checks of the
  pin rules of the ESP32-S3 N16R8 module, and `board_template.h` for a new board.
- `project.json`: the only source of the project name and the compatibility values (firmware
  product, marker, Wi-Fi prefix, NVS namespace); `tools/set_project_name.py`.
- Anonymised recordings of the reference car in `firmware/test_data/captures/` (VIN frames
  overwritten) and a firmware marker fixture in `firmware/test_data/fixtures/`, so the host tests
  run on any computer.
- Tools for publishing: `tools/sanitize_capture.py`, `tools/scan_private.py`,
  `tools/strip_exif.py`, `tools/check_excluded.py`, `tools/check_provenance.py`,
  `tools/check_doc_links.py`; firmware checks `check_layering.py`, `check_board_macros.py`,
  `check_comment_only.py`, `check_tx_profile_lock.sh`.
- Web panel translations: dictionaries `firmware/web/i18n/en.json` (source) and `pl.json`, language
  picker on the login screen and in the System tab (default English, choice stored in the browser
  under `ui_lang`), `firmware/web/i18n/README.md` for translators and
  `docs/en/contributing/glossary.md`.
- Panel dictionaries `de.json`, `es.json`, `ru.json`, `uk.json`: machine translations, marked
  "needs native review".
- Vehicle data of the panel moved to `firmware/web/profiles/psa_aee2010.json` (frame names, car keys,
  radio functions, door bits, ignition values) as dictionary keys.
- `firmware/tools/check_i18n.py` (missing and orphan keys, placeholders, plural forms, text literals
  outside the dictionary) and `firmware/tools/embed_web.py --report` (page size and CSP check).
- Public descriptions: `vehicles/` (reference car, template, supported list), `radios/xp-simple-soft/`
  (protocol from recordings, source of every protocol constant), `hardware/prototype-v1/`
  (KiCad, PDF, BOM, enclosure; proof of concept), `extras/sniffer/`.
- Documentation site skeleton (`mkdocs.yml`, `docs/en/`), README in English and Polish, licence
  files, `NOTICE`, `SECURITY.md`, `CONTRIBUTING.md`, `CODE_OF_CONDUCT.md`, `ROADMAP.md`, issue
  and pull request templates.
- Documentation translations, machine translated and marked "needs review" with a banner on every
  page: Polish (`docs/pl/`, every page), German, Spanish, Russian and Ukrainian (`docs/de/`,
  `docs/es/`, `docs/ru/`, `docs/uk/`: overview, safety, quick start and "Make it yours", 13 pages
  each; other pages fall back to English). The site builds all six languages with a language
  switcher and translated menu sections. READMEs in the same five languages, linked from every
  README.
- `tools/check_translations.py` (a step of `tools/release_check.sh`): every translated page has an
  English page and the banner, the same number of headings, code blocks and table rows, and code
  blocks identical to English.
- Logo and icon (author grabowski98, CC BY 4.0): files in `docs/assets/brand/` (light, dark and
  transparent logo, icon, favicon, README banners, social preview, intro animation), silkscreen
  versions in `hardware/brand/`, rules in `docs/en/contributing/brand.md`. The READMEs and the
  overview open with the SVG logo at a whole dot pitch; the documentation site has the icon, the
  favicon and the logo colours in its header and links, and follows the light or dark setting of
  the system.
- Web panel: the project icon in the header next to the name (inline SVG in the text colour) and a
  tab icon embedded as a `data:` address; the page stays within its size budget.
- Screenshots of the web panel in `docs/assets/screenshots/`, taken from the mock device with a
  recording (English, dark scheme, desktop and phone width): in the READMEs, the overview, First
  boot and the Web panel guide. On the site every screenshot is a link to the full-size file.

- Build flag `-DCAN_TX_1A9_RELEASE=1` (default `0`, only together with `-DCAN_TX_EXPERIMENTAL=1`):
  after a `1A9` button press acknowledged on the bus, one release frame `1A9 20 7F FF 00 FF 00 50 00`
  through the same gate (all interlocks apply), when the gate pause after the press ends (about
  500 ms). The content is the aftermarket box's periodic `1A9` with ignition on (every ~204 ms in
  `can_20261110_190421.log`); the box sent no separate release, a press replaced one periodic frame
  and the next periodic frame followed it. Whether a press without such a following frame causes a
  later toggle is a hypothesis. `00 7F FF 00 FF 00 10 00` (seen only with ignition `80` and once at
  box start-up) is refused with either value of the flag. A busy gate is retried for at most 1 s; a press
  without an acknowledgement gets no release; the press report is not delayed. Console lines
  `[vset] 1A9 ... release sent (acked after N ms, M ms after the press)` and
  `[vset] 1A9 ... release not sent (<reason>)`. With the flag `0` the allow list refuses this content.
  Host test `button_release` (both values), `profile_tables` (third variant).
- Overnight record in RTC memory (survives deep sleep, lost on power loss): last stable parking
  sensors state from `126`, wake-ups, "state changed while asleep", `1A9` presses and releases. New
  `stat` line `[diag] wakes=N park-flips-asleep=N 1A9 press=N release=N` and, once after a wake-up
  with a different state, `[park] sensors state changed while asleep: was ON, now OFF`. Host test
  `park_diag`.

### Changed

- Vehicle setting `80 05` (parking sensors) reads the car state from `126` byte 1 (`18` = off, `00` =
  on) instead of the `227` LED bit, for the "already in this state" and the "accepted" decisions. Both
  button items (`05`, `0C`) are refused (no state, nothing sent) during the first 3.5 s after the
  ignition comes on (the `227` lamp test lasts 3 s; for about 95 ms after ignition on `227` shows the
  value from before). What the radio is told is unchanged (still `227`).
- A waiting vehicle setting command pushed out of its slot by a command for another item now ends
  with a report and the line `[vset] radio: 80 NN VV ...: REFUSED (previous send in progress)`
  (before: dropped without a trace). A newer command for the same item still replaces it silently.
- The device network accepts 4 devices at once instead of 2 (`NET_AP_MAX_STATIONS`): in the car the radio
  could not join while two other devices were connected.
- Code review of 19.11.2026 (fixes; the radio stream and the outputs of the reference pair are
  unchanged byte for byte):
  - after a driver error at startup (CAN, I2S, UART) the 12 V outputs stay off, the amplifier
    asleep and the LED red on every loop pass (before: outputs followed only the CAN result and the
    first loop pass turned the red LED off);
  - the power frame to the radio is never lost in a full queue; a held key without fresh CAN
    frames is released after 2.5 s; the frame timeout of the radio parser is no longer hit by a
    stalled loop pass; a frame the protocol cannot frame is counted (`radio`: `too long to frame`);
  - a USB console line longer than the buffer is dropped whole with a `[con]` line instead of
    being executed cut off, and the buffer holds `settings import` with the longest export;
  - web panel: a total time limit for sending one response (slow readers are disconnected); a
    login lockout cannot come back after the millisecond counter wraps; the last wrong password is
    wiped after a correct login and after 60 s; an upload or rollback that changes the operating
    mode or `canTx` only from the device's own network (`403 ap_only`); the switch to a new image
    is skipped when reverse or sensors appeared during the image check;
  - `RadioProtocol` has `stateKeyBytes` (state frames with a page byte) and
    `commandsUseVsetNumbers` (only XP: other protocols' commands are not interpreted);
    `CarProfile::keyRemapProtocol` (the PSA default remaps are used only with XP);
  - `tools/check_layering.py` also reads `#include_next`, `#import`, digraphs, line continuations
    and digit separators, refuses to include non-header files, checks the XP namespace in any letter
    case and every Decoder file;
  - the panel mock (`firmware/tools/mock_device.py`) follows the device's login lockout and `wifi`
    command rules.

- **Project named ESPCanBox.** The identity values changed (firmware product `espcanbox`, marker
  `ESPC-FWID`, Wi-Fi `ESPCanBox-XXXX`, mDNS `espcanbox.local`, NVS namespace `espcanbox`), so a
  device running the prototype firmware must be flashed over USB once (the Wi-Fi update rejects
  the other image in both directions) and starts with empty settings. Panel API: field
  `other.known` of `GET /api/ota/status` (was `other.centralka`); downloaded logs are named `espcanbox_can*.log`.
- **Protocol constants**: every constant has an own measurement (`tools/check_provenance.py`: 109
  constants, 108 measured, 1 design, none "needs owner decision"). 38 constants were measured on
  2026-11-19; 33 without a measurement were removed (see "Breaking changes").
- **Transmitting:** the transmit gate reads its allow list from the car profile. The default
  `decoder_tx_wifi` allows only frame `15B` (checked by ID and length only). Frame `1A9` is compiled
  only with `-DCAN_TX_EXPERIMENTAL=1` (default `0`).
  A transmit environment does not compile with the `GENERIC`, example or `CUSTOM` profile.
- Code, comments, file names and environment names in English: `listen`, `decoder`,
  `listen_wifi`, `decoder_wifi`, `decoder_tx_wifi` (the old names are kept as comments in
  `firmware/platformio.ini`).
- USB console and panel API codes in English. Console tags renamed: `[ust]` -> `[vset]`,
  `[klima]` -> `[climate]`, `[dzwiek]` -> `[sound]`; the other tags are unchanged. The old Polish
  commands still work as aliases. Scripts that read the old lines must be updated.
- Libraries split into `lib/core`, `lib/car_psa_aee2010`, `lib/car_generic`, `lib/radio_xp`,
  `lib/radio_none` and `lib/app`.
- With the radio protocol `NONE` the car data for the radio screen are not built at all (before:
  built and dropped), so the counter of dropped radio frames is smaller and the panel field
  `car.settings.state38` stays all zeros. No shipped environment combines `NONE` with the
  reference profile.
- With the radio protocol `NONE` the power, key, parking and obstacle frames are not built either
  (before: built as XP frames and dropped), so the counter of dropped radio frames stays `0`
  (host test `radio_none`, column `suppressed`).
- Panel page size with all six languages (en, pl, de, es, ru, uk): 301 214 B raw,
  **81 855 B gzip**, only 65 B under the budget of 81 920 B (before the translations about 31 KB).
  Measured with `python -I tools/embed_web.py --report`.
- Comment lines of a recording saved by the panel are in English, the same as `/api/trace.log`
  (`# masked`, `# lost N frames`, `# device restart`).
- Licences are final: Apache-2.0 for the code, CC BY 4.0 for the documentation, CERN-OHL-S-2.0 for
  the hardware files (which file falls under which: `NOTICE`, README section "Licences"). Release
  archives carry the licence texts, the third-party notices and licence texts of the parts linked
  into the images (`LICENSES/THIRD-PARTY.md`, `LICENSES/third-party/`) and the source archive of
  the LGPL-2.1 library, the Arduino core for ESP32 3.3.12 (`source-arduino-esp32-3.3.12.tar.gz`).

### Fixed

- After a CAN driver start error the device samples the CAN RX pin on every main loop pass instead of
  relying on received frames (a LOW sample = a dominant bit = bus activity): it stays awake in the
  safe state while the car bus is active and deep-sleeps after the usual 30 s of silence, with the
  usual wake-up on that pin. Before, it either repeated the start in a sleep/wake loop while the bus
  was active, or (earlier today) never slept and drained the battery while parked
  (`sleepBusActivity`, host test `loop_policy`).
- The confirmation write of an update (otadata) is no longer done while the CAN transmitter window is
  open, the same as the rest of the network handling.
- The radio screen latch key (moon) is cleared when ACC comes on: a press while ACC was off no longer
  makes the first press after the ignition do nothing. It is also cleared when the radio reports it
  has started (`81 01`): a rebooted radio comes back with the screen on (host test `custom_keys_doors`).
- The USB console reads at most 256 bytes and 2 complete lines per main loop pass (like the radio
  UART budget); a pasted or streamed capture no longer holds the loop (CAN receive, radio UART,
  watchdog) until the whole burst is read.
- Blind spot (`80 0C`): no state while reverse is engaged and for 500 ms after it is released. Bit
  `227` 3.0 clears about 40 ms after reverse is engaged and returns about 40 ms after it is released
  (`can_20261111_151209.log`, all 20 reverse cycles), so in reverse the radio command could toggle the
  setting the wrong way or be taken as ACCEPTED. Now refused with NO_STATE, nothing sent; the data for
  the radio (frame `38`) are unchanged (host test `settings_change`).
- The `[diag]` 1A9 press and release counters count only frames handed to the CAN controller, not a
  send the gate ended as failed before the controller took the frame (`CanTxGate::handedOver`, host
  test `button_release`).
- The installation guide no longer expects `bad checksum=0` from the radio link: some head units
  send a malformed `C5` frame that counts as one bad checksum and three garbage bytes.

### Known limitations

- Frame `15B` has no content check yet.
- Settings sent with `15B` were accepted by the body control unit (seen in frame `260`) for six
  items on the reference car; the visible effect in the car was not checked.
- Climate control from the radio with frame `364` does not work, so the firmware has no climate
  transmit path; the radio shows the climate state only.
- Deep sleep and wake-up from the bus were tried in one car only (2026-11-20).
- The transmit rate limit of 10 frames per minute can refuse quick repeated changes from the
  radio's settings screen.
- The `refused` transmit counter also counts internal retries.
