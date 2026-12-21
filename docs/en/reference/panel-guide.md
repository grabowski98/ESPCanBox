# Web panel guide

This page says how to open the web panel and what each card and button does. The web panel is a
small web page served by the device itself. You open it on a phone, a laptop or the browser of
the radio. It shows what the device sees on the CAN bus and on the radio line, and it lets you
change a few settings and update the firmware over Wi-Fi.

The panel exists only in the programs built with network (`listen_wifi`, `decoder_wifi`,
`decoder_tx_wifi`, `listen_generic_wifi`). This page follows `firmware/web/index.html` and the
English dictionary `firmware/web/i18n/en.json`. The requests behind each card are on
[Panel API](panel-api.md).

> [!TIP]
> **Try it without a board**
>
> `firmware/tools/mock_device.py` replays a CAN recording and serves the same panel on your
> computer. In `firmware/` run
> `python -I tools/mock_device.py test_data/synthetic/psa_demo.log` and open
> `http://127.0.0.1:8080/`. The password is printed at start. More options:
> [Panel API, chapter 9](panel-api.md#9-requirements-for-the-mock-firmwaretoolsmock_devicepy).

The screenshots on this page come from the mock device with a recording, never from a car. They
show the dark scheme and the English texts. All screens in one place: [Panel tour](panel-tour.md).

## Open the panel

1. Find the device password. Connect USB and type `wifi showpass` on the
   [console](console.md). It is also the key of the device Wi-Fi network.
2. Connect the phone or laptop to the device network. Its name ends with four hex digits. Type
   `wifi` on the console to see the exact name: `[wifi] device network: <name>, address http://10.50.8.1`.
3. Open `http://10.50.8.1/`. The `.local` name that `wifi` prints works too, but not on every
   system. Use `http`, not `https`.
4. Type the password and press **Log in**. You can pick the language on the same screen.
   Expected: the cards of the Dashboard fill in.

[![Login screen of the web panel](../../assets/screenshots/panel-login.png)](../../assets/screenshots/panel-login.png)

The password is kept only for the current tab: a new tab or a browser restart asks for it again.
Tick **Remember on this device** before **Log in** to keep it in the browser instead, so every
tab opens the panel without asking, also after a browser restart. Tick it only on your own phone or
laptop: the password stays saved in that browser until you press **Log out** (System tab), and the
panel works over unencrypted HTTP. A password change made in the panel updates the saved copy. When
the device rejects the saved password (changed elsewhere), the panel forgets it and asks again.

The device switches Wi-Fi off when the car is asleep. Wi-Fi runs while:

- the car is awake (frames on the bus, or ACC to the radio), or
- a computer is connected to USB.

After the bus goes quiet, Wi-Fi stays on only for a logged-in client that asked something in the
last 60 s. That lasts at most 10 minutes, and only while the supply behind the input diode is at
least 11.0 V behind the input diode on proto_v1 (about 11.8 V at the battery; board v2 measures at the input and uses 11.8 V), when the board measures it. After a start with a
silent bus, the first 60 s count as such a request. More rules:
[Panel API](panel-api.md#post-apirestart). If the panel does not open, see
[Troubleshooting](../troubleshooting/index.md#the-web-panel-does-not-open).

The name of the network and the `.local` name come from `ap_ssid_prefix` and `mdns_host` in
`project.json`; change them there only if you rename the project.

> [!WARNING]
> **The home network is less safe**
>
> The panel uses plain HTTP. On a home network any device that listens to the traffic can learn
> the password, and that password also protects firmware updates. From the home network the panel
> is read only until you type `wifi lan on` on USB. See [Security model](../safety/security.md).

[![Login with 'Remember on this device' ticked](../../assets/screenshots/panel-login-remember.png)](../../assets/screenshots/panel-login-remember.png)

[![Login refused: wrong password](../../assets/screenshots/panel-login-wrong-password.png)](../../assets/screenshots/panel-login-wrong-password.png)

[![Login lockout after five wrong passwords from the home network](../../assets/screenshots/panel-login-locked-out.png)](../../assets/screenshots/panel-login-locked-out.png)

## The top bar and the tabs

- **Dot** next to the name: the connection to the device. When it is lost, a banner says
  "No connection to the device" and the panel keeps trying.
- **Badges:** the firmware version and the operating mode (`mode: beside the box` or
  `mode: decoder`, the decoder badge is highlighted). "Beside the box" is the same mode that the
  console prints as `alongside the box` and `ver` as `listen`.
- **Status bar:** four tiles visible on every tab, filled from the same state snapshot as the
  Dashboard (no extra requests to the device):

  | Tile | What it says | Where it leads |
  |---|---|---|
  | **CAN** | "alive, N/s", "silent" or "error" | the CAN bus card |
  | **Radio** | "answers" (a frame from the radio in the last 90 s), "silent", "has not responded" or "port error" | the Radio tab |
  | **Sensors** | the parking-sensor state from the car frame, or "sound: error" | the Parking sensors card |
  | **Transmit** | "listen only", "armed after restart", "armed" (tile filled with the accent colour), "BLOCKED" (red) or "listen-only build" | the CAN transmission card |

  When the panel has had no state snapshot for 3 s, every tile goes grey and says "no data".
- The panel remembers the last tab in this browser and returns to it after login (except the CAN
  tab, which adds polling of the device).

- **Tabs**: Dashboard, CAN, Radio, Console, System, at the bottom on a phone and under the top bar
  on a wide screen. A tab in the background of the browser does not poll the device. In a window
  lower than about 420 px (for example a live app window in a car launcher) the panel switches to a
  compact layout: one short row of tabs, smaller status tiles, a login form that fits the window.

[![Dashboard on a phone](../../assets/screenshots/panel-phone-dashboard.png)](../../assets/screenshots/panel-phone-dashboard.png) [![Console on a phone](../../assets/screenshots/panel-phone-console.png)](../../assets/screenshots/panel-phone-console.png)

## Dashboard

[![Dashboard tab](../../assets/screenshots/panel-dashboard.png)](../../assets/screenshots/panel-dashboard.png)

### Car

- Chips: **ignition** (shown as "engine running" when the ignition byte says so), **ACC**,
  **reverse**, **lights**. A lit chip means "on".
- A top view of the car: three sensor zones in front and three at the back, coloured from "very
  close" to "far", and the five doors, which light up when open.
- Rows: **12 V supply (after the diode)** (board v2: **12 V supply (at the input)**; or "no 12 V (powered from USB)"), **Outside
  temperature**, **Open** (which doors are open, or "all closed", or "no frame"), **Ignition
  (0F6)**, **Vehicle settings (260 → radio 38)**.

The vehicle settings row only reads. It shows the last frame `260` with its age, the state the
device sends to the radio in frame `38`, and the last radio command `80` with its result, for
example `260: A4 1C 8F BB C5 50 00 (212 ms ago) → 38: 02 90 A9 B8 40; radio commands: none`.

### Parking sensors

- Rows: **Front**, **Rear** (state and zones), **Car requests sound**, **Beep interval**,
  **Device sound** (silent, beeping, continuous tone). A tag "no fresh frame" appears when frame
  `0E1` stops coming.
- **Device beep volume** slider: 0 to 80 %. The panel sends the new value only when you release
  the slider, because every change is a flash write. Below 15 % the value works only until a
  restart.
- **Beep tone** slider: 300 to 2500 Hz, saved when you release it (`tone N`); **Car tone** goes back to
  the tone of the car's own buzzer (498 Hz). The test beep uses the chosen tone.
- **Test beep (1.5 s)**.

While reverse gear is engaged or the sensors are active, the device skips volume and tone changes and
the test from the panel.

[![Obstacle very close: continuous tone](../../assets/screenshots/panel-dashboard-park-continuous.png)](../../assets/screenshots/panel-dashboard-park-continuous.png)

[![Beep volume below 15 %: kept only until restart](../../assets/screenshots/panel-dashboard-volume-low.png)](../../assets/screenshots/panel-dashboard-volume-low.png)

### Radio {#dashboard-radio}

Radio on or off, volume, source and the time the radio reports. The Radio tab has more.

[![Decoder build with a radio that answers: radio card filled](../../assets/screenshots/panel-dashboard-radio-linked.png)](../../assets/screenshots/panel-dashboard-radio-linked.png)

### CAN bus

Rows: **Frames / s**, **Received**, **Lost (queue)**, **Lost (controller)**, **Bus errors**,
**Bus alive**. A program without transmission also has the row **CAN transmission** with the
text "none (firmware without transmission)".

### CAN transmission

The card is shown only in the program built with `decoder_tx_wifi`. It holds everything about
transmission: the state now, the state after a restart or wake-up, the gate state (with the reason
of a lock), the last radio command with its result, the counters and the enabled setting items.

> [!CAUTION]
> **Transmits on the car bus**
>
> **Arm 15B transmission** lets the device send frame `15B` to the body control unit after the
> next restart. Read [Transmitting on the CAN bus](../safety/transmit.md) first. The button asks once
> more before it does anything.

- **Arm 15B transmission** sends `cantx on`. Arming is saved at once and takes effect at the next
  start of the program: after a restart or after a wake-up from sleep, and only for this firmware.
  Until then the card shows a standing row with the buttons **Schedule restart** and **Undo arming**
  (both only from the device network). A restart from the panel is carried out only with the ignition
  off (the radio has no ACC) and when the car does not need the device.
- **Disarm** sends `cantx off`, works at once and does not ask (it is the safe direction). It sits
  at the opposite end of the row from "Arm".
- The result is shown in the card, not in a toast that disappears: when the state did not change
  (for example the car is using the device: reverse or sensors), the card says "Not saved".
- Both buttons work only when your phone is connected to the **device network**. Through the home
  network they stay disabled and the card says so.
- `cantx on` and `vset on NN` typed in the Console tab ask the same question as the button.
- While arming is saved and not yet active, every restart question adds a sentence that the device
  will transmit after that restart.

[![Dashboard of a build with CAN transmission (decoder_tx_wifi), disarmed: screenshot taken before the status bar and the CAN transmission card](../../assets/screenshots/panel-dashboard-decoder-tx.png)](../../assets/screenshots/panel-dashboard-decoder-tx.png)

## CAN

[![CAN tab: frame table and live preview of a recording](../../assets/screenshots/panel-can.png)](../../assets/screenshots/panel-can.png)

- **ID filter** (for example `0E1`): shows only one identifier in the live preview. You can also
  tap a row of the table.
- **Pause / Resume**: stops the live preview on the screen.
- **Record / Stop recording** and **Download recording .log**: the browser collects frames for as
  long as you want and saves a file in the recording format `(s.mmm) can0 ID#DATA`. Recording
  works while the panel tab stays visible: a hidden browser tab stops polling and frames get lost.
- **Download from the device (approx. 9 s)**: downloads the frames that are still in the device
  memory (`/api/trace.log`).
- **Download archive (up to approx. 3.5 h)**: the CAN archive (`/api/canarchive.log`): every change
  of a value since the device woke up, for the last few hours, plus a snapshot of all IDs every 10 s.
  Deep sleep (ignition off for a while) and a restart clear it, so download it before that.
- **mask VIN** (on by default): hides the data of the frames that carry the VIN (`336`, `3B6`,
  `2B6`) on the screen and in the downloads. Keep it on when you share a screenshot or a file.
- **Frame table**: one row per identifier with ID, name (from the car profile), period, count, age
  and the last data. A note shows how many IDs did not fit in the table.
- **Live preview**: the newest frames.

[![CAN preview paused; frames that carry the VIN show dots](../../assets/screenshots/panel-can-paused.png)](../../assets/screenshots/panel-can-paused.png)

[![CAN tab filtered to one identifier](../../assets/screenshots/panel-can-filter.png)](../../assets/screenshots/panel-can-filter.png)

## Radio {#radio-tab}

[![Radio tab in beside mode](../../assets/screenshots/panel-radio.png)](../../assets/screenshots/panel-radio.png)

- **From the radio**: UART port, sending to the radio (off in beside mode), whether the radio has
  responded, last frame, radio on, volume, muted, source, the raw source frame (`C0`), time.
- **UART link**: counters of frames received and sent, errors (bad checksum, bad length, truncated
  frames, bytes outside frames), queue, lost frames and keys, frames rejected without ACC, state
  frames without a slot, and the last vehicle setting and climate commands from the radio.
- **Key test**: type a two-digit hex code and press **Press and release**, **Press** or
  **Release**. The result is in the console. It reaches the radio only in decoder mode.
- **Key remapping**: a table "car key → radio function". **Last pressed** shows the last button
  from the car; **Add to the table** puts it in a new row. **Add remapping**, **Save**, **Undo
  changes**, **Built-in remappings** (restores the firmware defaults). At most 16 rows. The row
  below shows what is stored on the device and what is built in.

Code `16` is two car buttons at once (both volume buttons, and the panel knob press). A remapping of
`A4` (moon) has no effect. The codes are listed in
[Panel API, chapter 10](panel-api.md#10-tables-for-the-panel).

[![Key remap editor with a new, unsaved row](../../assets/screenshots/panel-radio-keymap-edit.png)](../../assets/screenshots/panel-radio-keymap-edit.png)

[![Key test in the decoder build: sent to the radio](../../assets/screenshots/panel-radio-key-test-decoder.png)](../../assets/screenshots/panel-radio-key-test-decoder.png)

## Console

[![Console tab after the commands ver and stat](../../assets/screenshots/panel-console.png)](../../assets/screenshots/panel-console.png)

The same lines as the USB console, with a text filter and **Clear view** (clears only the
screen). Type a command and press **Send**, or use the quick buttons `stat`, `radio`, `test`,
`keys (log on/off)`, `ver`, `map`.

- A frame typed as `ID#DATA` goes only to the device logic, never to the car bus.
- `wifi` commands work only on USB: they contain passwords.
- `cantx reset` and `set NN VV` work only on USB.

All commands: [USB console](console.md).

[![A command that only the USB console accepts](../../assets/screenshots/panel-console-usb-only.png)](../../assets/screenshots/panel-console-usb-only.png)

[![From the home network the panel is read-only](../../assets/screenshots/panel-console-home-network-read-only.png)](../../assets/screenshots/panel-console-home-network-read-only.png)

## System

[![System tab](../../assets/screenshots/panel-system.png)](../../assets/screenshots/panel-system.png)

- **Device**: version, build time, image hash (`elf`), operating mode, uptime, reset reason,
  firmware state, chip temperature, beep volume.
- **Load and memory**: main loop load, longest pass, passes per second, core 0 load, free memory,
  lowest since start, largest block, stack headroom (loop / web / Wi-Fi), lost preview records.
- **Wi-Fi**: state, device network name and address, channel, connected devices, home network,
  connection, address on the home network, signal, last disconnection, name, longest Wi-Fi step,
  failed starts, whether changes from the home network are allowed.
- **Home network**: name and password (8 to 63 characters, or 64 hex digits). **Save network** or **Forget home
  network**. The device Wi-Fi restarts for about 1 to 3 s after a change; with the engine running
  the device does not join the home network.
- **Device password**: current password, new password twice (10 to 63 ASCII characters, no
  spaces). After the change every phone has to reconnect to the device network with the new
  password.
- **Supply voltage calibration**: with 12 V on the board, type the voltage measured with a meter at
  the supply terminals (in the car: at the battery) and press **Calibrate**; **Remove calibration**
  goes back to the device's own reading. Same as the console command `vcal` (offset −0.50 to
  +2.00 V, refused while the car needs the device), see [Console](console.md). The calibration
  belongs to the board and is not in the settings backup.
- **Settings backup**: **Save to file** downloads a `.json` file with the panel language, the
  beep volume and the key table; **Load from file** sends such a file back. Passwords, the home
  network, CAN transmission and the vehicle settings are never in it. Details:
  [Settings](settings.md).
- **Firmware**: see below.
- **Language** and **Log out** at the bottom.

[![Settings backup card](../../assets/screenshots/panel-system-settings-backup.png)](../../assets/screenshots/panel-system-settings-backup.png)

[![Home network and device password forms](../../assets/screenshots/panel-system-network-password.png)](../../assets/screenshots/panel-system-network-password.png)

[![Opened from the home network after 'wifi lan on': changes allowed](../../assets/screenshots/panel-system-home-network-admin.png)](../../assets/screenshots/panel-system-home-network-admin.png)

### Firmware update

> [!WARNING]
> **Update only while parked**
>
> While the device writes the new firmware it briefly stops receiving CAN frames and serving the
> radio, and the sensor sound may break up. It refuses or aborts the update when reverse gear or
> the sensors come on.

1. On the computer, build an image of the environment you want, for example `listen_wifi`. In a
   terminal in the `firmware` directory type:

    ```bash
    uvx platformio run -e listen_wifi
    ```

    Expected: `SUCCESS`. The file is `firmware/.pio/build/listen_wifi/firmware.bin` (for another
    environment, its name instead of `listen_wifi`).
2. The **Firmware** card is a wizard in three steps. **Step 1, Choose the firmware file:** pick
   `firmware.bin` from your build, or from a release the `.bin` file without `-merged` in its name
   (the `-merged` file is only for flashing by USB cable and is refused).
3. **Step 2, Check the file:** the panel reads the marker in the file and shows the product,
   version, build time, operating mode, whether the firmware can transmit on the car CAN and
   whether it has the network panel. A file without the marker of this device is refused before
   anything is sent. When the file has another operating mode, another CAN transmission setting
   or no network panel, each difference gets its own warning with a tick box; step 3 opens only
   when every box is ticked.
4. **Step 3, Flash and wait for the result:** press **Flash firmware** and confirm. The panel shows
   the progress, then waits for the restart and checks which firmware runs. "Done" means the new
   firmware runs and is confirmed. If the new firmware does not confirm itself, the device goes
   back to the previous one and the panel says "ROLLBACK happened". After a failure the panel says
   what to do next.

[![Firmware card: a decoder mode file was chosen for a device in beside mode, so step 2 shows a warning with a tick box](../../assets/screenshots/panel-system-firmware-wizard.png)](../../assets/screenshots/panel-system-firmware-wizard.png)

**After every update:** a build with CAN transmission (`decoder_tx_wifi`) starts disarmed, also when you go back
to the previous firmware: type `cantx on` and restart the device again
([Arming](../safety/transmit.md#arming)). In decoder mode every restart with the ignition on makes the radio
report switching off and on (`81 00`, then `81 01` four times; measured, author's capture, 2026-11-20).

**Return to the previous firmware:** the device has two firmware slots, and after an update the
firmware that ran before stays in the other slot (row "Other slot" of the state above).
**Roll back to the previous one** starts it again; the device restarts. When the button is greyed out, a line
under the buttons says why (empty slot, not checked yet, foreign or damaged firmware). Other buttons:
**Refresh state**, **Restart the device**.

> [!CAUTION]
> **A decoder mode image switches the 12 V outputs**
>
> An image in decoder mode sends frames to the radio and switches ACC, illumination and reverse.
> Flash it only with the CAN box unplugged: two transmitters on one line and two ACC sources
> short the outputs.

[![New firmware running, waiting to be confirmed](../../assets/screenshots/panel-ota-pending.png)](../../assets/screenshots/panel-ota-pending.png)

[![Update finished and confirmed; rollback offered](../../assets/screenshots/panel-ota-done.png)](../../assets/screenshots/panel-ota-done.png)

## Languages

The panel speaks English by default. The language you pick is stored in the device (NVS key
`ui_lang`), so every browser opens in it; the browser keeps only a cache (`localStorage`, key
`ui_lang`). Only English is inside the panel page: another dictionary is loaded from the device
(`GET /i18n/<lang>.json`) when you pick that language, and until then the panel shows English. The
dictionaries are in `firmware/web/i18n/`. The Polish dictionary was written by the author; German, Spanish, Russian
and Ukrainian are machine translations marked "needs native review", and the panel shows a note
when one of them is chosen.
How to improve one: [Translations](../contributing/translations.md) and the
[Glossary](../contributing/glossary.md).

Next: all commands are on [USB console](console.md). When something does not work, see
[Troubleshooting](../troubleshooting/index.md).
