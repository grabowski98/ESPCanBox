# USB console

This page says how to connect to the text console of the device and what to type. The commands
you need most often are `stat` (the state of the device), `vol N` (beep volume) and `test` (a test
beep). The web panel has a copy of the same console (Console tab); some commands work only over
USB, see [Where a command may come from](#where-a-command-may-come-from).

## Connect to the console

You need uv and the code of the repository, see [Flash the firmware](../quick-start/flash.md).

1. Connect the device to the computer with a USB cable. Use the native USB port of the ESP32-S3
   module: on boards with two sockets it is often labelled `USB`, not `UART`.
2. Open a terminal in the top directory of the repository (on Windows: PowerShell or Git Bash).
3. Start the monitor. The speed, 115200 baud, comes from `platformio.ini`:

    ```bash
    uvx platformio device monitor -d firmware
    ```

4. Press Enter, type `ver` and press Enter. Expected: a line that starts with `[ver]`, for
   example `[ver] <product> 2.0.0 listen, built Nov 18 2026 01:33:28 tx=none net=yes env=listen`.
5. Leave the monitor with Ctrl+C.

If the monitor cannot open the port, another program uses it (a second monitor, an upload). Close
that program and try again. If no port is found at all, list the ports with
`uvx platformio device list` and check the cable.

The device accepts `\r`, `\n` or both at the end of a line. A command line on USB can be at most
191 characters long (room for `settings import` with the longest backup); in the images with the
network panel 719 characters (room for an [`ota data`](#firmware-update-over-usb-ota) line). A longer
line is ignored whole, never run cut off: `[con] line longer than 191 characters: ignored` (719 with
the panel). A line from the panel can be at most 127 characters.

> [!NOTE]
> **No computer, no waiting**
>
> The device does not wait for the computer. When nothing reads the USB port, its text is simply
> lost. The program never stops because of the console.

## What the device prints at start

Right after a start the device prints a few comment lines, for example (program without CAN
transmission):

```text
# <project name>. CAN 125 kbit/s LISTEN ONLY. Mode: alongside the box (sends nothing).
# profile: car=psa_aee2010 radio=xp board=proto_v1
# version: <product> 2.0.0, built Nov 18 2026 01:33:28, network=yes, volume=40%
# can=ok audio=ok radio=ok
# start: power on
```

- The first line gives the CAN speed from the car profile and the operating mode
  (`alongside the box (sends nothing)` or `DECODER (sends to the radio, drives ACC)`).
- One mode, three spellings: the console prints `alongside the box`, the panel says "beside the
  box", and `ver` prints `listen`. This page calls it "beside the box".
- In the program that can transmit (environment `decoder_tx_wifi`) the first line says
  `TRANSMIT 15B: built, armed=0` or `armed=1` (with `-DCAN_TX_EXPERIMENTAL=1`:
  `TRANSMIT 15B 1A9 (EXPERIMENTAL): built`), and a second line says whether the CAN controller
  runs in listen-only mode or in normal mode. See [Transmitting on the CAN bus](../safety/transmit.md).
- `can=FAIL`, `audio=FAIL` or `radio=FAIL` means a driver did not start. The device then stays in
  the safe state: 12 V outputs off, nothing sent, red LED. See
  [Troubleshooting](../troubleshooting/index.md#the-device-reports-fail-at-start).
- Other possible lines: `# settings unavailable (NVS): defaults, changes will not be stored`,
  `# stored key swap table is invalid: the fixed entries apply`,
  `# CAN transmit arming stored by another program: cleared`.

When the USB host comes back after being away for at least 1 s (a laptop waking up, a cable plugged in
while the board runs from the car), the device prints `# USB host back. version: ...` and
`# profile: ...; commands: help` on USB, because the start lines were lost while nobody read the port.

The `<project name>` and `<product>` parts come from `project.json` and change when the project
gets its final name.

## Commands

The command names are English. Some old command names still work as aliases, see
[Old command names](#old-command-names).

### State and information

| Command | What it does |
|---|---|
| `stat` | Mode, driver state, CAN counters, ignition, ACC, reverse, lights, the last parking sensor frame and the CAN transmit gate. Details below. |
| `radio` | What came from the radio over UART: frame counters, errors (at the end of the first line: `bad length` = a length byte above the frame buffer, `length mismatch` = the malformed `C5` frame some radios send, counted apart so that `bad checksum` and `garbage` show only real line problems), the last volume, time and source. |
| `sleeplog` | Deep sleep log since the last power loss: number of sleeps, wake-ups by the bus and restarts, then the last 8 sleeps (time awake before, sleep length, what woke the device, how long ago) and the time awake now, for example `[sleep] #1 awake 300s, then slept 28800s, woke by bus 60s ago`. Kept in RTC memory (lost on power loss); times come from the RTC clock and are a few % off. |
| `archive` | CAN archive (firmware 2.5.0 and newer, builds with network): blocks in PSRAM, the flash partition `spiffs` (size, address, up to how many blocks a copy holds), bus time in this run, the result of the last copy before sleep (`done`, `FAILED (flash error)`, `stopped (too long), no copy`, `interrupted (the car woke up), no copy`; blocks, time, longest step) and the copy on flash (blocks, firmware, when it was made, bus time it covers), for example `[archive] copy on flash: 383 blocks, made by <version> at 4213 s of its run (bus 0..4210 s)`. Download the copy: panel CAN tab or `GET /api/canarchive.log?saved=1`. |
| `archive save` | Bench and measurement: makes the copy before sleep now, one flash sector per main loop pass (tens of ms each); `archive` shows the result. Refused while the car needs the device (reverse, sensors), and when there is no archive, no partition, nothing to copy or a copy is running. It replaces the previous copy. |
| `ver` | Product, version, mode and build time, and at the end `env=` the firmware variant (the PlatformIO environment, as `sys.env` in `/api/status`; empty in programs up to 2.1.0), for example `[ver] <product> 2.0.0 listen, built Nov 18 2026 01:33:28 tx=none net=yes env=listen`. |
| `help` | The list of commands in four lines (`Commands, state: ...`, `sound and keys`, `other`, `debug`). Any unknown command prints `Unknown command: "..."` and the same list. For a command typed on USB the panel log gets only `Unknown command on USB`, without its text: a typo in a `wifi` command could hold a password. |

`stat` prints lines like these:

```text
[stat] mode=alongside the box can=ok audio=ok radio=ok
[stat] rx=160131 lost=0 errors=0 bus=active volume=40% supply=12.43V (after the diode) min=10.12V overrun=0 dropped=0
[stat] ignition=1 (0x8E) acc=1 reverse=0 lights=1
[park] rear=5 front=4 sound=1 front interval=0x18 zones rear 777 front 537
[stat] can-tx=none sent=0 acked=0 failed=0 refused=0
[stat] switches: dump=0 rxlog=1 keys=1 doorswap=1
```

- `rx` = frames received, `lost` = frames lost because the receive queue was full, `errors` =
  bus errors seen by the CAN controller, `bus` = `active` when a frame came within the last second.
- `supply` exists only on a board with a voltage divider. It is measured **behind** the input
  diode, so it reads about 0.8 V (0.7-0.9 V) less than the battery (the diode drop is not measured exactly).
  Below 6 V the line says `supply=no 12V (x.xxV)`: you are powering the board from USB only.
  `min` = the lowest supply since the start (mean of 200 ms, sampled every 50 ms), e.g. the dip while
  cranking the engine; missing until the board has seen 12 V.
- At the very end of the line: `overrun` = frames lost in the CAN controller itself (for example during a
  flash write), `dropped` = 29-bit and remote frames thrown away. The device uses only 11-bit data frames: a
  bus that carries only 29-bit frames shows `rx=0` and a growing `dropped`. Missing up to 2.5.2.
- `ignition` shows the raw byte in brackets. On the reference car `0x80` = off, `0x88` = on,
  `0x8E` = engine running (measured: CAN recordings in `firmware/test_data/captures/`).
- In a program without transmission the `can-tx` line is always `can-tx=none` with zeros.
- The last line, `[diag] wakes=3 park-flips-asleep=0 1A9 press=0 release=0 compared=1`, is a small record kept
  in RTC memory: it survives deep sleep, so it shows what happened
  overnight without anyone at the console, and it starts from zero after a power loss. `wakes` =
  wake-ups from deep sleep, `park-flips-asleep` = wake-ups after which the parking sensors state
  (frame `126`) differed from the state before sleep, `1A9 press` / `release` = button frames handed
  to the CAN controller (only in a build with `-DCAN_TX_EXPERIMENTAL=1`). When such a difference is
  found after a wake-up, the console prints once
  `[park] sensors state changed while asleep: was ON, now OFF` (or the reverse). `compared` says whether
  that check after the last wake-up already ran: `-` = this start was not a wake-up, `0` = not yet
  (it needs the ignition on for 3.5 s and two equal `126` frames, so `park-flips-asleep=0` means
  nothing yet), `1` = done.

`radio` prints, among others, `[radio] dropped without ACC=N no slot for a state frame=N too long to frame=N`.
The first counter grows in normal use (buttons and sensors while the radio is off). The second and
third should stay at 0 (the third counts frames the radio protocol could not frame into its buffer).

### Sound

| Command | What it does |
|---|---|
| `tone`, `tone HZ`, `tone default` | Beep tone of the parking sensors and of `test`: without an argument shows it (`[audio] tone=498Hz (car default)`), `tone 800` stores 800 Hz (300 to 2500, whole Hz), `tone default` goes back to the tone of the car's own buzzer (498 Hz, measured). Stored in the settings (flash), not in the settings backup; skipped while reverse is engaged or the sensors are active. Any other argument is refused: `[audio] usage: ...`, the tone stays. |
| `vol N` | Beep volume, `N` = 0 to 100 percent. The device limits it to its upper limit (80 %, `AUDIO_VOLUME_MAX` in `firmware/src/config.h`). It says so when it limits the value. Any other argument (`vol abc`) is refused: `[audio] usage: ...`, the volume stays. |
| `test` | 1.5 s of test beeping, without the car. |

A volume below 15 % works only until the next restart. After a restart the volume is at least
15 % (`AUDIO_VOLUME_MIN_SAVED`). Reason: in decoder mode the device speaker may be the only
parking sensor sound in the car, so one `vol 0` must not mute it for good.

### Buttons and the radio

These commands test what the radio does with a button code. They need decoder mode: in the
beside-the-box mode the device sends nothing to the radio, and the reply ends with
`: not sent (listen mode)`.

| Command | What it does |
|---|---|
| `key CODE` | Sends the button code `CODE` (hex, for example `key A5`) to the radio as "pressed" and then "released". |
| `kd CODE` | Sends only "pressed". |
| `ku CODE` | Sends only "released". Together with `kd` this tests buttons that the radio treats differently when held. |
| `keys` | Switches the printing of button events on or off. Every call flips it: `[key] printing=1`, then `[key] printing=0`. |
| `map` | Lists the button remapping table: `[key] swap 9F -> 9B` (a car button with code `9F` sends `9B` to the radio). |
| `map FROM TO` | Adds a remapping, both codes in hex: `map 9B 1F`. `map 9B 9B` removes it. Stored in flash. At most 16 entries (`[key] swap table full`). A malformed entry (`map 9B 1FF`) is refused and stores nothing. Empty table: `[key] swap table empty`. |
| `map reset` | Back to the default remappings of the car profile (none in `generic`). Stored in flash. |
| `rxlog` | Switches the printing of frames from the radio on or off (`[radio_rx] ...`). |
| `restart` | USB only. Restarts the device at once: transmitter closed, 12 V outputs off (the radio loses ACC), amplifier asleep. Refused while the car needs the device (reverse or active sensors), while the radio has ACC (`restart force` overrides only this one), while a settings write is waiting, and while new firmware awaits confirmation or an upload or rollback runs. Not from the panel console or the `api` line (`/api/cmd` answers `usb_only`): from the panel use the System tab, which waits for the ignition off. |
| `vcal` | Supply voltage calibration: shows the offset, the measured rail and the shown value. Only on a board with a supply divider. |
| `vcal VOLTS` | Calibrates: type the voltage measured with a meter at the battery terminals **now**, for example `vcal 14.70`. The device stores meter minus its own measurement (mean of 16 readings), -500..2000 mV; needs 12 V on the board. From then on `stat`, `#car` and the panel show the battery voltage (`supply=14.70V (calibrated, rail 13.90V)`). The diode drop changes a little with current, so a fixed offset is an approximation. Not part of the settings backup (it belongs to this board's diode); the Wi-Fi power policy keeps using the uncalibrated rail. Refused while the car needs the device (flash write). |
| `vcal reset` | Removes the calibration. |
| `earlyacc` | State of [ACC from the unlocking of the car](#earlyacc): on, possible with this profile, app knows it, armed, lock, active, time left, voltage limits. |
| `earlyacc on`, `earlyacc off` | Turns it on or off. Stored. `on` is refused until the tablet app has sent `earlyacc app`; without a tablet app use `earlyacc on force`. |
| `earlyacc app` | Sent by the tablet app: it knows `pre=1` in the `#car` line. Valid until the device restarts. |
| `doorswap` | Swaps left and right doors in the frame for the radio, until the next restart. |

The codes and what they do on the reference radio are listed in
[XP protocol](xp-protocol.md) and in [Panel API](panel-api.md#10-tables-for-the-panel).

### Panel language and settings backup

| Command | What it does |
|---|---|
| `lang` | Shows the stored panel language and the languages built into this image: `[lang] panel language=pl (stored in the device); available: de,en,es,pl,ru,uk`. |
| `lang CODE` | Stores the panel language, for example `lang pl`. Only a code from the `available` list. Stored in flash. |
| `lang default` | Forgets the stored language: the panel opens in English. |
| `profile` | Shows the car profile, radio protocol and bus speed of this start, the stored choice and the lists of this image: `[profile] now car=psa_aee2010 radio=xp bus=125kbit/s; stored=none`. |
| `profile set CAR RADIO [BITRATE]` | Stores a choice, for example `profile set vw_mqb raise` or `profile set hyundai_kia none 500000`. Names from the lists of `profile`; takes effect after a restart. Refused in the transmitting builds (fixed pair) and while the car needs the device. Stored in flash. See [Choose your car](../make-it-yours/choose-your-car.md). |
| `profile default` | Forgets the choice: after a restart the build's own car and radio. |
| `settings` | Prints the settings backup as one JSON line without passwords: `[settings] {"v":1,"lang":"pl","vol":40,...}`. |
| `settings import JSON` | Imports any subset of the backup fields, for example `settings import {"vol":40}`. Everything is checked first; a bad field changes nothing. `net` and `lan` are never imported. Stored in flash. |

Fields, limits and examples: [Settings](settings.md#backup-and-restore).

### CAN frames

| Command | What it does |
|---|---|
| `dump` | Switches the raw frame dump on or off (`# CAN frame dump=1`). The frames go **only to USB**, not to the panel: at about 218 frames per second on the reference car (measured) they would push everything else out of the panel. |
| `ID#DATA` | A frame typed by hand, for example `0E1#B0F000FCFC1EC200`. The whole sniffer line `(12.345) can0 0E1#B0F0...` works too. |

> [!NOTE]
> **A typed frame never reaches the car**
>
> A frame you type goes only into the internal logic of the device, as if it had come from the
> car. It is never transmitted on the CAN bus. Use it to test the decoding on the bench.
>
> A frame typed in the web panel does not count as bus traffic: it does not keep the device or
> its Wi-Fi awake.

### Vehicle settings (read only)

| Command | What it does |
|---|---|
| `vset` | Prints the vehicle settings table: the last frames `260` and `361`, the age of `260`, the mask, the frame `260` seen at start and the bits changed since then, then one row per item of the radio screen (number of the radio command `80`, name, state read from `260`, basis, mask, result of the `15B` frame logic). |

`vset` only reads. It transmits nothing. What the items mean is in
[Peugeot 508 SW](vehicles/peugeot-508.md).

### CAN transmission

These commands matter only in the program built with environment `decoder_tx_wifi`. In every
other program they answer `[cantx] built=0: no CAN transmit in this build (CAN listen only)` or
`[cantx] REFUSED: this program cannot transmit on CAN`.

> [!CAUTION]
> **Transmits on the car bus**
>
> `cantx on` arms a program that can send frames to the car. Read
> [Transmitting on the CAN bus](../safety/transmit.md) before you use any command in this table.
> The steps to switch it on are in [Switch transmitting on step by step](../safety/transmit.md#switch-transmitting-on-step-by-step).

| Command | What it does | Allowed from |
|---|---|---|
| `cantx` | State: built or not, armed now, armed after a restart, controller mode, mask, gate state, counters, TEC / REC (transmit and receive error counters), reason of a latch. | anywhere In the `controller:` line `no ack=` counts EVERY failed transmission (TWAI alert `TX_FAILED`), not only a missing acknowledgement: a bit error (for example the TX jumper JP2 open on board v2) is counted there too; the kind of error is not recorded. |
| `cantx on` | Stores the arming. It takes effect **after a restart** of the device and only for this exact program (the build string is stored). Flashing any other program disarms. | USB, panel on the device network |
| `cantx off` | Disarms immediately and stores it. The controller returns to listen-only at the next start. | USB, panel on the device network |
| `cantx reset` | Clears the latch of the transmit gate after an error. After `transmit error counter` only a restart helps. | USB only |
| `vset on NN`, `vset off NN` | Turns item `NN` (hex) of the settings mask on or off. Stored in flash. | USB, panel on the device network |
| `set NN VV` | The same as the radio command `80 NN VV`, for tests without the radio. Same checks, same gate. | USB only |

Notes:

- `vset on NN` accepts only items with a known frame: `01`, `02`, `06`, `07`, `09`, `0F`
  (frame `15B`) and `05`, `0C` (frame `1A9`). Other items answer
  `[vset] item NN cannot be enabled: fixed refusal in the program (no measurement or no frame)`.
- The default build sends only frame `15B`, checked by ID and length only. Frame `1A9` is on the
  allow list only in a build with `-DCAN_TX_EXPERIMENTAL=1`; in the default build the gate refuses
  it even when the item is in the mask. No build sends anything for the radio climate commands
  (`8A`): they only print a `[climate]` line.
- Item `05` (parking sensors) reads its state from frame `126` byte 1 (`18` = off, `00` = on), item
  `0C` from `227` byte 3. During the first 3.5 s after the ignition comes on both are refused with
  `no fresh state frame` and nothing is sent (the `227` lamp test lasts 3 s).
- A build with `-DCAN_TX_EXPERIMENTAL=1 -DCAN_TX_1A9_RELEASE=1` follows every acknowledged `1A9`
  press with one release frame `1A9 20 7F FF 00 FF 00 50 00`, when the gate pause after the press
  ends (about 500 ms later). It prints
  `[vset] 1A9 20 7F FF 00 FF 00 50 00 release sent (acked after N ms, M ms after the press)`, or
  `release not sent (<reason>)` when the gate refused it (it retries a busy gate for at most 1 s).
- A command that waits for the previous one is dropped when a command for another item takes its
  place: `[vset] radio: 80 NN VV <name> = VV: REFUSED (previous send in progress)`.
- Changes that write flash (`cantx on`, the mask) are skipped while the car needs the device
  (reverse gear or active parking sensors): `[cantx] skipped: the car needs the device ...`. Try again
  when parked. `cantx off` always takes effect at once.
- Numbers `NN` and `VV` are hex, one or two digits, without `0x`. A wrong form prints
  `[cantx] bad syntax. Commands: cantx | cantx on | cantx off | cantx reset | vset on NN | vset off NN | set NN VV`.

### Wi-Fi (USB only)

These commands exist only in the programs with network (`listen_wifi`, `decoder_wifi`,
`decoder_tx_wifi`, `listen_generic_wifi`). They work **only on the USB console**: some of them
show or set passwords, and USB means someone has the device in their hands. From the panel the
answer is `[wifi] USB console only` (the panel itself refuses them earlier).

| Command | What it does |
|---|---|
| `wifi` | State: name and address of the device network, connected clients, home network and its address, the `.local` name. No password. |
| `wifi showpass` | Prints the device password (the key of its Wi-Fi network and the panel login). Printed to USB only, never to the panel. |
| `wifi pass NEW` | Sets a new device password: 10 to 63 printable characters, no spaces. The network restarts. |
| `wifi newpass` | Picks a new random password. The old one stops working on all phones and computers. Show it with `wifi showpass`. |
| `wifi sta NAME|PASSWORD` | Saves the home network. The line is split at the **first** `|`. The password is required, 8 to 63 characters or 64 hex digits: open networks are not supported. |
| `wifi sta off` | Forgets the home network. |
| `wifi lan on`, `wifi lan off` | Allows or blocks changes from the home network (default: blocked, the panel there is read only). Stored. |
| `wifi on`, `wifi off` | Switches the network on or off. Stored across restarts. `wifi on` also clears the counters of failed starts and crash restarts. |
| `wifi auto` | The network is on, but goes off while the tablet app works over the USB cable. Stored; `wifi on` or `wifi off` ends this mode. See below. |
| `wifi auto open`, `wifi auto close` | With `wifi auto`: turns the network on for 10 minutes although the app is connected; ends that early. Not stored. |

Example: `wifi sta MyHome|secret-pass-123`. The vertical bar `|` is part of the command: it
separates the network name from its password.

> [!WARNING]
> **Keep the password out of shared logs**
>
> Do not keep the `[wifi] password:` line in a log you publish or send to someone.

During a firmware upload, `wifi off`, `wifi pass`, `wifi sta` and `wifi newpass` save the setting,
but Wi-Fi stays as it is until the upload ends.

### Wi-Fi off while the app uses the cable (`wifi auto`) {#wifi-auto}

For a car radio that shows CarPlay over Wi-Fi: joined to the device network at the same time, it can lose picture and
sound. The rules (`firmware/lib/core/wifi_auto.h`):

- Wi-Fi goes off when the app has sent `car watch` and read the answers for 10 s. A cable alone, a closed app or a
  terminal does not switch it off.
- It comes back about 30 s after the app stops, for example when you pull the cable.
- After a start the device waits up to 20 s for the app before it turns Wi-Fi on.
- It stays on during an upload over Wi-Fi, until a new program is confirmed, and while a phone uses the panel (10 minutes
  at most).

If the radio still joins the network when the cable is out, make it forget the network in its own Wi-Fi settings.

## Radio on from the unlocking of the car (`earlyacc`) {#earlyacc}

Off by default. When it is on, the device gives the radio ACC as soon as the car is unlocked, so that the radio and the phone
link in it are ready before the ignition comes on. Only the 12 V output to the radio changes: nothing is sent on CAN. **Not
tried in a car yet.** The rules (`firmware/lib/core/early_acc.h`):

- Starts only when the car was locked with the ignition off and is then unlocked: one start per unlocking. A bus that wakes up
  with the car still locked starts nothing. A car left unlocked, or locked from inside before the ignition went off, starts
  nothing.
- Ends when the ignition comes on (ACC goes on without a gap), when the car is locked again (at once), after 3 minutes, or when
  the battery is below 11.8 V for 5 s. It does not start below 12.0 V. On proto_v1 the limits are 0.8 V lower, because it
  measures behind the diode. A board without a supply divider, or without 12 V, never starts it.
- The 2.5 s of ACC after the ignition goes off stay as they were. After an early ACC without ignition the device goes to sleep
  30 s later, as usual.
- Needs decoder mode and a car profile that knows the central locking (`psa_aee2010`: frame `2AD`).

The tablet app must know the field `pre` of the `#car` line: an app that does not would take this ACC for the ignition. The app
says so with `earlyacc app` right before `earlyacc on`, which is refused without it. It is needed only for turning the option on.

## Firmware update over USB (`ota`)

USB only, and only in the images with the network panel (`*_wifi` environments); without it every
`ota` line is answered `#ota err unsupported`. This is the same update as `POST /api/ota` in the
[Panel API](panel-api.md#6-firmware-update), carried in console lines: for a tool or app that reaches
the device only through the USB cable (for example the tablet app that forwards the remote panel).
The panel console (`/api/cmd`, also the `api` line) refuses `ota` lines (`usb_only`).

The file is the same as over Wi-Fi: `.pio/build/<environment>/firmware.bin`, not the merged image.

### Lines and replies

| Line from the host | Reply | Meaning |
|---|---|---|
| `ota begin SIZE SHA256` | `#ota ok begin 512` | session open; the number is the largest chunk in bytes per `ota data` line. `SIZE` in bytes (decimal), `SHA256` = 64 hex digits of the whole file |
| `ota data OFFSET BASE64` | `#ota ok NEXT` | chunk accepted, `NEXT` = offset of the next chunk. 1..512 bytes, standard base64 with `=` padding |
| `ota end` | `#ota ok end SIZE VERSION` | file complete and checked, the device starts from the new program at the next restart |
| `ota abort` | `#ota ok abort` | session closed, nothing switched (also when no session runs) |
| `ota status` | `#ota status STATE NEXT SIZE LAST` | `STATE` = `idle`, `receiving` or `restart` (accepted, restart pending); `LAST` = `none`, `ok` or the reason of the last failure |

Besides these, two kinds of reply:

- `#ota retry offset NEXT` and `#ota retry data NEXT`: the line was not accepted, **the session
  goes on**. Send again from `NEXT`. `offset`: the line did not start at `NEXT` (a lost line), or
  `ota end` came before all bytes. `data`: the line could not be read (bad base64, more than 512
  bytes, no data, line longer than the USB buffer).
- `#ota err REASON`: after `ota data` or `ota end` **the session has ended** and the partly written
  slot is dropped; start again with `ota begin`. After `ota begin` it means no session was started
  (a session that already runs stays as it was).

| Reason | When |
|---|---|
| `usage` | malformed line |
| `unsupported` | image without the network panel: no update over USB |
| `busy` | another upload (USB or Wi-Fi), a rollback or a restart holds the update; or a USB session already runs (send `ota abort` first) |
| `restart_pending` | a restart is already scheduled (also after a successful `ota end`) |
| `ota_pending` | the running program was just updated and awaits confirmation (about 20 s after its start) |
| `not_ready` | the network module did not start at this boot (the restart and confirmation need it) |
| `car_busy` | reverse gear or active parking sensors, at the start or at any moment of the session |
| `not_parked` | the car moves, at the start or during the session (since 2.10.0). An unknown speed is not refused |
| `saves_pending` | a settings write to flash is still waiting (try again in a moment) |
| `bad_image` | smaller than 64 KB, not an ESP32-S3 application image, or refused by the final image check |
| `too_large` | larger than the free firmware slot |
| `size` | more bytes than announced in `ota begin` |
| `sha256` | the SHA-256 of the received bytes differs from `ota begin` |
| `wrong_product` | no device marker in the file, or the marker of another product |
| `no_net` | the image has no network panel (after it no update without a cable would be possible) |
| `mode_change` | other operating mode (`listen` / `decoder`) or other CAN transmit capability than the running program, or (since 2.10.0) another set of transmitted frames |
| `wrong_board` | the image is built for another board (since 2.10.0) |
| `flash` | flash error |
| `timeout` | 30 s without any `ota` line |
| `idle` | `ota data` or `ota end` without a session |

Over Wi-Fi a mode change, other transmitted frames, another board and an image without the panel can be
allowed with a separate consent (`mode=1`, `board=1`, `force=1`). Over USB they cannot: use the panel on the device network, or flash with a
cable and esptool.

### Rules for the sending program

1. Wait for the device to answer `ver` (a line starting with `[ver]`). Ignore every line that does
   not start with `#ota`: the device keeps printing its normal lines (`[ota] firmware upload:
   start; ...`, `#car`, frames after `dump`).
2. Send `ota begin SIZE SHA256` and wait for `#ota ok begin N`. Use chunks of at most `N` bytes.
3. Send `ota data OFFSET BASE64` lines from offset 0, each one after the reply to the previous one.
   On `#ota ok NEXT` go on from `NEXT`. On `#ota retry ... NEXT` go on from `NEXT`. No reply within
   2 s: send the same line again (the device answers a repeated line with `#ota ok NEXT` without
   writing it twice). After 5 repeats without a reply: send `ota status`; when it does not answer
   either, stop.
4. After the last chunk send `ota end`. The device checks the size, the SHA-256 and the marker,
   then the whole image (duration not measured: wait up to 10 s for the reply). A lost
   reply: send `ota end` again, the device repeats `#ota ok end ...`.
5. On `#ota err REASON` stop and show the reason. Repeat the whole upload only for `timeout`,
   `car_busy` (when the car is parked again) and `busy` / `saves_pending` (after a few seconds).
6. Leave the line idle for no more than 30 s during a session (`ota status` keeps it alive).
7. After `#ota ok end` the device restarts by itself when the ignition is off and the car does not
   need it (the same rule as after an update over Wi-Fi; with the ignition on it waits). The USB
   port disappears for a few seconds. After the restart the new program awaits confirmation:
   `ver` shows the new version, and after about 20 s of normal running the program confirms
   itself. If it does not (crash, no network for 60 s although Wi-Fi is on), the device goes back to the previous program
   by itself. The panel shows this as `otaState` in `/api/status` and `GET /api/ota/status`; over
   the cable read `api <id> GET /api/ota/status` until `state` is `valid`. A reset during the wait
   also sends it back: open the port again without DTR/RTS (pyserial: set `dtr` and `rts` to
   `False` before `open()`), otherwise opening it can reset the board.

Time: each flash block of 4096 bytes is written after every eighth 512-byte line; a 1.5 MB file
needs about 3000 lines. The device handles one `ota` line per loop pass (about 1 ms); the speed
depends on the round trip of the sending program (not measured).

### What the device does meanwhile

The same as during an update over Wi-Fi: from `ota begin` until the session ends the CAN transmit
gate is closed, lost `0F6` frames do not switch off ignition, ACC or reverse, and the device does not
fall asleep. A flash write stops CAN reception for a few milliseconds; the device prints the CAN
counters at the start and the end (`[ota] firmware upload: start; ...` / `end; ...`). An update over
Wi-Fi and one over USB never run at the same time. Before the switch the stored CAN transmit arming
is cleared, as over Wi-Fi.

## Where a command may come from

| Source | Allowed |
|---|---|
| USB console | everything (`ota ...` only here) |
| web panel, phone on the **device network** | everything except `wifi ...`, `ota ...`, `cantx reset` and `set NN VV` |
| web panel through the **home network** | nothing: every command from the panel console (also `stat`) is refused with `ap_only` until you type `wifi lan on` on USB; then everything as on the device network except `cantx on/off` and `vset on/off NN` |

While reverse gear is engaged or the parking sensors are active:

- the panel refuses `test`, `vol N`, `map FROM TO`, `map reset`, `lang CODE` and `settings import`
  (`[www] skipped: the car needs the device (reverse or sensors active), try again when parked`);
- USB runs `test`, `vol N`, `map FROM TO` and `map reset` at once and writes them to flash later.
  It says so with `[audio] volume write deferred until reverse is off and the sensors are idle (works now, stored then)`, later
  `[audio] deferred volume write 40%: done`. The same for the key table (`[key] ...`);
- USB refuses `lang CODE` and `settings import` (`... try again shortly`).

Reason: a flash write stops CAN reception for a few milliseconds, and a test beep would drown the
sensors.

## Old command names

The commands used to have Polish names. These still work and do exactly the same:

| Old name | Current name |
|---|---|
| `ust` | `vset` (also `ust on NN`, `ust off NN`) |
| `wifi haslo` | `wifi showpass` |
| `wifi nowehaslo` | `wifi newpass` |

The test `firmware/test_host/console_alias.cpp` checks the `ust` alias.

## Lines for the tablet app

The tablet app talks to the device over the same USB cable with the commands below. Their replies
start with `#` and a word (see [The line format](#the-line-format)), go to USB only and never appear
in the panel log. None of them transmits on the CAN bus. The app parses these lines, so their format
changes only in a backward compatible way (see [Versioning](versioning.md)). The code is the
reference: `firmware/lib/core/tablet_lines.h` and `firmware/lib/core/api_line.h` (host tests
`tablet_lines` and `api_line`).

| Command | What it does |
|---|---|
| `car` | Prints one `#car` line with the current state. |
| `car watch` | Prints one `#car` line at once, then by itself: `#car` after every change (checked every 50 ms, a reverse gear change at once) and at least every 2 s, `#car2` every 1 s, `#steer` while reverse is engaged, `#key` for every car key event. Stays on until the device restarts. The same lines, byte for byte, go to the Wi-Fi stream [`GET /api/watch`](panel-api.md#get-apiwatch). While nobody reads the port (app closed, tablet still connected) no lines are queued: when reading resumes the current `#car` comes, `#key` events of that time do not. |
| `api ID METHOD PATH [BODY]` | A panel request over the cable, answered with `#api` lines (below). |

```text
#car ign=1 acc=1 rev=0 ill=0 doors=0 vbat=12.41 temp=6.0 park=- s260=A43497BA554000 pre=0
#car2 t0=00FFFF01040000 t1=11004C005B t2=240FFB003B air=0100000A0A4088 p126=00B000 l227=0000110000 e3E1=0000004000 h2AD=0E00003232 v1E8=- v2A7=- v267=- v0B6=00000000000000D0
#steer -5
#key 9F 1
#key 9F 0
api 8 POST /api/restart x
#api 8 403 1/1 eyJlcnJvciI6InVzYl9mb3JiaWRkZW4ifQ==
```

`#car` fields:

- `ign`, `acc`, `rev`, `ill`: ignition, ACC, reverse gear and lights, `0` or `1`.
- `doors`: open doors as a decimal number of bits, the same as `doors` in
  [`GET /api/status`](panel-api.md#get-apistatus): 64 driver, 128 passenger, 16 rear left, 32 rear
  right, 8 boot. `-1` until a door frame has come since the start.
- `vbat`: supply voltage in volts with 2 decimals, the battery voltage after `vcal`; `-` on a board
  without a voltage divider or without 12 V (powered from USB).
- `temp`: outside temperature in °C with 1 decimal (frame `0F6` byte 7: value / 2 - 40); `-` when
  that frame is older than 1 s.
- `park`: the six parking sensor zones `rl,rc,rr,fl,fc,fr` (rear left, centre, right, front left,
  centre, right), each 0 (very close) to 7 (far or no obstacle); `-` without a fresh parking
  sensors frame.
- `s260`: the last vehicle settings frame `260` in hex without spaces (its age is not checked);
  `-` when it never came.
- `pre`: `1` = the radio has ACC because the car was unlocked and the ignition has not been on yet ([`earlyacc`](#earlyacc)),
  else `0`. Then `ign=0 acc=1 pre=1`; with the ignition on it is `ign=1 acc=1 pre=0`. `ign=0 acc=1 pre=0` = the 2.5 s after
  the ignition goes off. Last field, new in 2.9.0: an older device does not send it.

`#car2` carries raw frames in hex without spaces (at most 8 bytes); a field is `-` when its frame
never came or is older than 3 s. `t0`, `t1`, `t2` = `221`, `2A1`, `261` (trip computer), `air` =
`350` (climate control), `p126` = `126` (sensors state from the BSI: byte 1 with bits `18` set = parking
sensors switched off, `park` in `#car` is then `7,7,7,7,7,7`; measured on the reference car), `l227` = `227` (button LEDs),
`e3E1` = `3E1` (Stop and Start), `h2AD` = `2AD` (rear window heating; bit `80` of byte 1 = car locked), `v1E8`, `v2A7`, `v267` =
`1E8`, `2A7`, `267` (stored speeds), `v0B6` = `0B6` (speeds, about every 50 ms on the bus; the tablet app
uses it only to tell "stopped" from "moving"). `v0B6` is the last field, new in 2.5.0: a client reads
the fields by name and ignores ones it does not know, and older firmware simply has no `v0B6`. The line is up to
263 bytes long.

`#steer V` (since 2.8.0) is the steering angle for guide lines over the rear camera picture. It comes only while
`rev=1`: the first line right after the `#car` line with `rev=1`, then after a change at most every 100 ms, and
every 1 s without a change. After reverse is released no more lines come, so a client forgets the angle at
`rev=0`. `V` is a signed decimal number, on the reference car frame `10B` bytes 1-2 as they are: its scale and which
sign means left are not verified. `#steer -` = the frame never came, is older than 500 ms, or the car profile has no
steering angle.

`#key KK S` is one car key event: `KK` = the key code in hex as it came from the car, before the
remapping for the radio (`map`); `S` = `1` pressed, `2` held, `0` released.

`api` requests and replies:

- Request: `api <id> <GET|POST> <path> [body]`. `id` = 1..65535, sent back in the reply. A body only
  with `POST`, form-encoded as over Wi-Fi. The whole line has at most 127 characters.
- Reply: one or more lines `#api <id> <code> <n>/<total> <data>`. `code` = the HTTP status code,
  `data` = 120 bytes of the HTTP answer in base64 (160 characters); join the parts 1..total.
  An empty answer is `1/1 -`. The content is the same as over Wi-Fi.
- Allowed: `GET /api/hello`, `/api/status`, `/api/log`, `/api/frames`, `/api/table`,
  `/api/keymap`, `/api/settings`, `/api/trace.log`, `/api/ota/status`; `POST /api/cmd`,
  `/api/keymap`, `/api/lang`, `/api/settings`, `/api/profile`, `/api/ota/rollback`, and `/api/restart` only with
  the body `from=app` and while the car stands (since 2.10.0, see [Panel API](panel-api.md#post-apirestart)). Not over
  USB: the firmware upload (use the [`ota` lines](#firmware-update-over-usb-ota)), the password and Wi-Fi (the `wifi` commands).
- No login. USB counts as a client on the device's own network: `POST /api/cmd` goes through the
  same consent checks as from the panel on that network.
- Errors, in the order they are checked, with the body `{"error":"<name>"}`: `400 bad_id` (reply with
  id 0), `413 too_large` (line too long), `503 busy` (the previous reply is still being sent),
  `400 bad_method`, `400 bad_path`, `400 bad_request` (a `GET` with a body), `411 length_required`
  (a `POST` without a body, except `ota/rollback`), `403 usb_forbidden` (a path not on the list, or
  `/api/restart` without the body `from=app`).

## The line format

This part is for people who write tools that read the console. The format is fixed
(see [Versioning](versioning.md)). The console prints three kinds of lines:

| Line | Example | Meaning |
|---|---|---|
| CAN frame | `(734.501) can0 0E1#B0F000FCFC1EC200` | a raw frame, only after the `dump` command. Time in seconds since the device started, ID in three hex digits, data in hex |
| comment | `# version: ...` | starts with `#`. Start messages, notes, errors of the ESP-IDF libraries (`# idf: ...`) |
| reply for a program | `#ota ok 4096` | starts with `#` and a word without a space: `#ota` (see [Firmware update over USB](#firmware-update-over-usb-ota)), `#api`, `#car`, `#car2`, `#steer`, `#key` (tablet app). A tool that only wants comments can treat them as comments |
| tagged line | `[stat] rx=160131 lost=0 ...` | starts with a tag in square brackets that says which part of the program speaks |

The tags you can meet: `[stat]`, `[radio]`, `[ver]`, `[park]`, `[car]`, `[key]`, `[audio]`,
`[vset]`, `[cantx]`, `[climate]`, `[sound]`, `[radio_rx]`, `[can]`, `[wifi]`, `[www]`, `[ota]`,
`[sleep]`, `[diag]`, `[lang]`, `[settings]`, `[con]`.

After `car watch` the device sends `#car` by itself when a field changes (checked every 50 ms) and every 2 s;
a change of `rev` (reverse gear) is sent at once, without waiting for the 50 ms step.
On USB each `#car`, `#car2`, `#steer` and `#key` line is sent whole or not at all: when the program on the other side reads too
slowly and the line does not fit, it is left out (`#car` is repeated at the next 50 ms check, the current `#steer` follows it). When an
earlier text was cut, a line end comes before the line.

The recording format of the `dump` command (`(s.mmm) can0 ID#DATA`) is the same as in the
recordings in `firmware/test_data/captures/` and in the file the panel downloads.

Every command and every line on this page is checked against `firmware/src/console_cmds.cpp`,
`firmware/src/net/net.cpp`, `firmware/lib/core/can_tx_arm.cpp` and (for `ota`) `firmware/lib/core/usb_ota.cpp`
(test `firmware/test_host/usb_ota.cpp`). If this page and the code
disagree, the code is right: please open an issue.

## See also

- [Panel guide](panel-guide.md): the Console tab.
- [Panel API](panel-api.md): `POST /api/cmd` sends a console line from the panel.
- [Config and pins](config-and-pins.md): build environments.
- Something does not work: [Troubleshooting](../troubleshooting/index.md).
