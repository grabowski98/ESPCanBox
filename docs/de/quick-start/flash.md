# Firmware flashen

> [!NOTE]
> **Maschinell übersetzt, noch nicht geprüft**
>
> Diese Seite wurde automatisch übersetzt. Maßgeblich ist die englische Seite. Fehler in der
> Übersetzung können Sie hier melden: [Übersetzungen](../../en/contributing/translations.md#send-your-work).

Diese Seite führt Sie vom frisch eingerichteten Computer bis zur Platine, auf der die Firmware
läuft und ihr Web-Panel bereitstellt. Die Schritte 1-3 gehen auch ohne Platine.

> [!NOTE]
> **Stand dieses Firmware-Baums**
>
> Diese Firmware kompiliert und besteht die Tests auf dem PC (alle Umgebungen lassen sich bauen,
> die Host-Tests stimmen mit ihren Referenzen überein). Version 2.0.0 wurde auf dem Prüftisch mit einer Platine ESP32-S3-WROOM-1-N16R8
> getestet ([Prüftisch-Protokoll](../../en/testing/bench-test-protocol.md)) und am 20.11.2026 in
> einem Auto ausprobiert.

**Wo Sie die Befehle eingeben.** Unter Windows geben Sie alle Befehle dieser Seite in der
**PowerShell** (oder im Windows Terminal) ein. Git Bash brauchen Sie zum Flashen nicht, sondern erst
für die Tests auf dem Computer und für die Seiten unter [Für Ihr Auto anpassen](../make-it-yours/porting-checklist.md). Unter Linux und macOS nehmen Sie das normale Terminal.

## Am schnellsten: ein fertiges Image im Browser {#ready-image-in-the-browser}

Das ist der empfohlene Weg für die Erstinstallation. Sie brauchen dafür kein PlatformIO, kein
Python-Paket zum Flashen und in der Regel keinen zusätzlichen Treiber, nur Chrome oder Edge und
die Image-Datei. Das klappt auch dort, wo `pip install esptool` scheitert (bei einer sehr neuen
Python-Version kann die Installation mit einem Build-Fehler in einer Abhängigkeit abbrechen).

1. Image herunterladen. Fertige Images finden Sie auf der Projektseite unter **Releases**, je ein
   Paar pro Umgebung ohne CAN-Senden (`listen`, `decoder`, `listen_wifi`, `decoder_wifi`,
   `listen_generic_wifi`; siehe [Welche Umgebung](#which-environment)). Ein Image mit Sendefunktion
   wird nie fertig angeboten. Welche Datei Sie brauchen, hängt davon ab, was Sie vorhaben:

    | Datei | Adresse | Wofür |
    |---|---|---|
    | `<environment>-<version>-merged.bin` | `0x0` | Erstinstallation; löscht den kompletten Flash einschließlich der gespeicherten Einstellungen (das Gerät erzeugt danach ein neues WLAN-Passwort) |
    | `<environment>-<version>.bin` | `0x10000` | Update eines Geräts, auf dem diese Firmware schon läuft; die gespeicherten Einstellungen bleiben erhalten |

    Wenn Sie selbst bauen (Schritte 1-3 unten), erhalten Sie das Anwendungs-Image
    `.pio/build/<environment>/firmware.bin`: Wie die Datei ohne `-merged` gehört es an `0x10000`
    und eignet sich nur zum Aktualisieren eines Geräts, auf dem diese Firmware bereits läuft.

2. Schließen Sie die Platine mit einem USB-Datenkabel an den Computer an, und zwar an die native
   USB-Buchse des ESP32-S3 (siehe [Platine anschließen](#4-connect-the-board)).
3. Öffnen Sie <https://espressif.github.io/esptool-js/> in Chrome oder Edge.
4. Klicken Sie auf **Connect** und wählen Sie in der Liste, die der Browser anzeigt, den Port der
   Platine.
5. Tragen Sie die Adresse aus der Tabelle ins Adressfeld ein, wählen Sie daneben die Image-Datei
   aus und klicken Sie auf **Program**. Sie müssen keine Taste am Modul drücken: Die Platine führt
   den Reset selbst aus.
6. Erwartet: Das Log auf der Seite endet mit `Hash of data verified.` Startet das neue Programm
   nicht, drücken Sie RESET oder stecken Sie das Kabel neu ein.

Die Konsole auf dieser Seite zeigt nur an, was das Gerät ausgibt; Befehle können Sie dort nicht
eingeben. Dafür installieren Sie einmalig das kleine serielle Terminal für Python und starten es
(unter Linux und macOS `python3` statt `python`):

```text
python -m pip install pyserial
python -m serial.tools.miniterm - 115200
```

Mit `-` listet es die verfügbaren Ports auf; wählen Sie die Platine aus. Was Sie tippen, wird
nicht angezeigt: Geben Sie den Befehl blind ein und schließen Sie ihn mit Enter ab. Beenden mit
Strg+].

Nach der Erstinstallation zeigt `ver` die Version an. Ein Build mit Netzwerk spannt anschließend
sein eigenes WLAN `<project name>-XXXX` auf, mit dem Panel unter `http://10.50.8.1`, für höchstens
vier Geräte gleichzeitig. Wie Sie das Passwort auslesen, steht unter
[Erster Start](first-boot.md#2-read-the-password-from-the-usb-console).

<details class="note" markdown="1">
<summary>Alternative: esptool auf der Kommandozeile</summary>

Wenn sich `esptool` auf Ihrem Computer installieren lässt, schreibt es dieselben Dateien an
dieselben Adressen. Verwenden Sie einen der beiden Schreibbefehle:

```text
python -m pip install esptool
python -m esptool --chip esp32s3 write-flash 0x0 <environment>-<version>-merged.bin
python -m esptool --chip esp32s3 write-flash 0x10000 <environment>-<version>.bin
```

</details>

**Selbst bauen.** Mit den nummerierten Schritten unten bauen Sie die Firmware mit PlatformIO aus
dem Quellcode und laden sie über USB hoch. Das brauchen Sie, wenn es für Ihren Zweck kein fertiges
Image gibt oder wenn Sie den Code ändern.

## 1. uv installieren {#1-install-uv}

Die Firmware wird mit [PlatformIO](https://platformio.org/) gebaut. Installieren müssen Sie es
nicht selbst: `uvx platformio ...` lädt es über [uv](https://docs.astral.sh/uv/), einen kleinen
Werkzeug-Starter, herunter und führt es aus.

### Windows {#windows}

1. Öffnen Sie die PowerShell und führen Sie aus:

    ```powershell
    winget install --id=astral-sh.uv -e
    ```

2. Schließen Sie die PowerShell und öffnen Sie sie erneut, damit `uv` gefunden wird.

Zum Flashen nicht nötig, wohl aber für die Tests auf dem Computer und für „Für Ihr Auto
anpassen“: [Git for Windows](https://git-scm.com/download/win). Es bringt **Git Bash** mit, in
dem die Testskripte und die Befehle dieser Seiten laufen.

### Linux {#linux}

```bash
curl -LsSf https://astral.sh/uv/install.sh | sh
```

Damit Sie den USB-Port ohne Root-Rechte nutzen können, tragen Sie sich in die Gruppe für serielle
Schnittstellen ein (`dialout` unter Debian und Ubuntu, `uucp` unter Arch) und installieren die
udev-Regeln von PlatformIO, wie in der
[PlatformIO-Dokumentation](https://docs.platformio.org/en/latest/core/installation/udev-rules.html)
beschrieben. Melden Sie sich danach ab und wieder an.

### macOS {#macos}

```bash
curl -LsSf https://astral.sh/uv/install.sh | sh
```

oder mit Homebrew: `brew install uv`.

### Prüfen {#check-it}

Öffnen Sie ein neues Terminal und führen Sie aus:

```text
uvx platformio --version
```

Erwartet: eine Zeile mit der PlatformIO-Version, zum Beispiel `PlatformIO Core, version 6.2.0`.
Beim ersten Aufruf wird PlatformIO heruntergeladen, das dauert einen Moment; danach startet es
sofort. Erscheint „command not found“ oder „not recognized“, schließen Sie das Terminal, öffnen
ein neues und versuchen es noch einmal.

Wenn Sie lieber mit einem Editor arbeiten, geht auch die PlatformIO-Erweiterung für VS Code:
Öffnen Sie den Ordner `firmware` und wählen Sie die Umgebung in der Statusleiste. Die Befehle
unten sind genau das, was die Erweiterung für Sie ausführt.

## 2. Code holen {#2-get-the-code}

1. Öffnen Sie die Projektseite (das Repository, in dem Sie diese Anleitung gefunden haben) und
   wählen Sie **Code → Download ZIP**. Mit Git geht auch `git clone`.
2. Entpacken Sie die ZIP-Datei. Unter Windows: Rechtsklick darauf → **Alle extrahieren**.
3. Öffnen Sie den entpackten Ordner, in dem `firmware`, `docs` und `README.md` nebeneinander
   liegen. Nach dem Entpacken steckt er oft eine Ebene tiefer, in einem gleichnamigen Ordner.
4. Öffnen Sie darin ein Terminal im Ordner `firmware`:
    - **Windows:** Öffnen Sie `firmware` im Datei-Explorer, klicken Sie in die Adressleiste,
      geben Sie `powershell` ein und drücken Sie Enter. (Unter Windows 11 geht auch Rechtsklick
      auf eine freie Stelle → **In Terminal öffnen**.)
    - **Linux und macOS:** Öffnen Sie ein Terminal, tippen Sie `cd ` (mit Leerzeichen), ziehen
      Sie den Ordner `firmware` ins Fenster und drücken Sie Enter.

Alle folgenden Befehle führen Sie in diesem Terminal im Ordner `firmware` aus.

## 3. Bauen {#3-build}

```text
uvx platformio run -e listen_wifi
```

Dieses Programm liest am Auto nur mit und hat das Web-Panel. Ohne Panel nehmen Sie hier und in
Schritt 5 `-e listen`.

Beim ersten Build werden die ESP32-Plattform (`espressif32@8.0.0`, in `platformio.ini` fest
vorgegeben) und der Compiler heruntergeladen. Das ist ein großer Download und kann etliche
Minuten dauern; brechen Sie ihn nicht ab. Spätere Builds greifen darauf zurück.

Erwartet: Am Ende meldet PlatformIO `SUCCESS`. Das Programm liegt dann unter
`.pio/build/listen_wifi/firmware.bin`. Steht dort stattdessen `Error`, lesen Sie die erste
Fehlerzeile: Ein Netzwerkfehler heißt, dass der Download abgebrochen ist; führen Sie den Befehl
dann einfach noch einmal aus.

### Welche Umgebung {#which-environment}

Eine **Umgebung** (in PlatformIO „environment“) ist ein benannter Satz von Build-Optionen in
`firmware/platformio.ini`. Sie legt fest, was das Gerät darf. Auf dem Schreibtisch reicht
`listen_wifi`. Für ein anderes Auto als das Referenzauto nehmen Sie später `listen_generic_wifi`.

<details class="note" markdown="1">
<summary>Alle Umgebungen, und alle auf einmal bauen</summary>

Ändern Sie den Modus nie, indem Sie `src/config.h` bearbeiten; wählen Sie stattdessen die
passende Umgebung.

| Umgebung | Modus | Web-Panel und Aktualisierung über WLAN | Sendet auf den Fahrzeugbus | Wofür |
|---|---|---|---|---|
| `listen` (Standard) | Parallelmodus (neben der Box) | nein | nein (kein Sendecode im Programm) | erstes Flashen, Prüftisch, Mithören neben der CAN-Box |
| `decoder` | Decoder | nein | nein | CAN-Box ersetzen, ohne Netzwerk |
| `listen_wifi` | Parallelmodus | ja | nein | Mithören mit dem Web-Panel |
| `decoder_wifi` | Decoder | ja | nein | CAN-Box ersetzen, mit dem Web-Panel |
| `decoder_tx_wifi` | Decoder | ja | **nur Frame `15B`, nach `cantx on` und einem Neustart** | Personalisierung über den Radiobildschirm ändern; vorher [Senden auf dem CAN-Bus](../../en/safety/transmit.md) lesen |
| `listen_generic_wifi` | Parallelmodus | ja | nein | anderes Auto: Profil `generic`, Radio `none`, zeichnet den Bus auf und sendet nichts an das Radio |

Der „Parallelmodus“ ist der Modus „nur Mithören“: Das Gerät arbeitet neben der CAN-Box und
sendet nichts. In der Konsole heißt derselbe Modus `alongside the box`.

Ein schlichtes `uvx platformio run` (ohne `-e`) baut `listen`, den sicheren Modus ohne
Netzwerk.

Um alle neun Umgebungen (sechs für Prototyp v1, drei für Platine v2) auf einmal zu bauen, führen
Sie im obersten Verzeichnis `make build` aus (dafür brauchen Sie `make`, das in Git Bash nicht
enthalten ist; die einzelnen Befehle `uvx platformio run -e ...` funktionieren immer).

Optionale Einstellungen, die nur auf Ihrem Computer bleiben, gehören in
`firmware/platformio_override.ini` (als Kopie von `platformio_override.sample.ini`). Die Vorlage
zeigt eine eigene Platine (`listen_mine`) und ein eigenes Fahrzeugprofil (`listen_mycar`). Den
Versuchs-Frame `1A9` gibt es nur, wenn Sie dort einem Sende-Build bewusst
`-DCAN_TX_EXPERIMENTAL=1` hinzufügen.

</details>

> [!WARNING]
> **Decoder-Modus nur ohne CAN-Box**
>
> Flashen Sie eine `decoder*`-Umgebung nur, wenn die nachgerüstete CAN-Box abgesteckt ist, oder
> auf dem Prüftisch. Zwei Geräte auf der Datenleitung zum Radio und zwei Quellen auf der
> ACC-Leitung schließen sich gegenseitig die Ausgänge kurz.

## 4. Platine anschließen {#4-connect-the-board}

1. Schließen Sie die Platine mit einem USB-Kabel an den Computer an, das Daten überträgt (kein
   reines Ladekabel). Hat die Platine zwei USB-Buchsen, nehmen Sie die, die direkt am ESP32-S3
   hängt (oft mit `USB` beschriftet, nicht `UART`): Diese Firmware kommuniziert über den nativen
   USB-Anschluss des Chips.
2. Ports auflisten:

    ```text
    uvx platformio device list
    ```

Erwartet: Nach dem Anstecken der Platine erscheint ein neuer Eintrag. Windows 10 und 11 brauchen
für diesen Port normalerweise keinen zusätzlichen Treiber.

| System | So sieht der Port aus |
|---|---|
| Windows | `COM5` (Nummer beliebig) |
| Linux | `/dev/ttyACM0` |
| macOS | `/dev/cu.usbmodem1101` (Nummer beliebig) |

Kein neuer Eintrag? Probieren Sie ein anderes Kabel. Fehlt er dann immer noch, starten Sie den
Bootloader von Hand, siehe
[Wenn der Upload nicht startet](#if-the-upload-does-not-start-bootloader-mode).

## 5. Hochladen {#5-upload}

```text
uvx platformio run -e listen_wifi -t upload
```

PlatformIO findet den Port selbst. Sind mehrere Platinen angeschlossen, geben Sie ihn an:
`uvx platformio run -e listen_wifi -t upload --upload-port COM5`.

Erwartet: Der Upload endet mit `[SUCCESS]`.

- „could not open port“ oder „Access is denied“: Der Port ist belegt. Beenden Sie den Monitor im
  anderen Fenster (Strg+C) und starten Sie den Upload erneut.
- Kein Port gefunden: Probieren Sie ein anderes Kabel, danach den Bootloader-Modus unten.

Ein Upload über USB lässt die gespeicherten Einstellungen unverändert (Lautstärke, Tastentabelle,
WLAN-Passwort).

### Wenn der Upload nicht startet: Bootloader-Modus {#if-the-upload-does-not-start-bootloader-mode}

Normalerweise versetzt das Upload-Werkzeug den ESP32-S3 per USB-Reset in seinen eingebauten
Bootloader. Erscheint der Port nicht oder bricht der Upload mit einem Verbindungsfehler ab (zum
Beispiel nach einem Programm, das gleich beim Start abstürzt), starten Sie den Bootloader von Hand:

1. Halten Sie die Taste **BOOT** gedrückt (auf manchen Boards mit `0` oder `IO0` beschriftet).
2. Drücken Sie kurz **RESET** (`RST` oder `EN`) oder stecken Sie das USB-Kabel ein, während Sie
   BOOT gedrückt halten.
3. Lassen Sie BOOT los. Der Port erscheint wieder; führen Sie den Upload-Befehl aus.
4. Drücken Sie nach dem Upload einmal RESET, damit das neue Programm startet.

Gemeint sind die Tasten auf dem ESP32-S3-Entwicklungsboard, nicht auf der Trägerplatine.

## 6. Konsole beobachten {#6-watch-the-console}

```text
uvx platformio device monitor
```

Die Baudrate (115200) kommt aus `platformio.ini`. Drücken Sie RESET an der Platine, um die
Startmeldungen zu sehen. Sie sehen etwa so aus (die erste Zeile beginnt mit dem Projektnamen;
`listen` meldet `network=no`, `listen_wifi` `network=yes`):

```text
# <project name>. CAN 125 kbit/s LISTEN ONLY. Mode: alongside the box (sends nothing).
# profile: car=psa_aee2010 radio=xp board=proto_v1
# version: <product> 2.0.0, built <date and time>, network=yes, volume=40%
# can=ok audio=ok radio=ok
# start: <reset reason>
```

Beim RESET wird auch der USB-Port kurz getrennt. Bricht der Monitor danach ab oder haben Sie die
Startmeldungen verpasst, starten Sie den Monitor neu und geben Sie `ver` ein.

> [!NOTE]
> **Ihre Eingabe wird nicht angezeigt**
>
> Was Sie tippen, erscheint nicht auf dem Bildschirm. Das ist normal: Die Firmware sendet kein
> Echo zurück. Geben Sie den Befehl blind ein und drücken Sie Enter; die Antwort erscheint in
> einer neuen Zeile.

Mit `help` und Enter erhalten Sie die Befehlsliste, mit `ver` die Version, mit `stat` den
Zustand. Den Monitor beenden Sie mit Strg+C.

Ein `FAIL` in der Zeile `can=... audio=... radio=...` bedeutet, dass ein Treiber nicht gestartet
ist. Das Gerät bleibt dann im sicheren Zustand (12-V-Ausgänge aus, es wird nichts gesendet), und
die LED auf der Platine leuchtet rot. Es hängt dabei nicht in einer Neustartschleife.

## Alles löschen {#erasing-everything}

`uvx platformio run -e listen -t erase` löscht den kompletten Flash einschließlich der
gespeicherten Einstellungen. Beim nächsten Netzwerkstart wird ein neues WLAN-Passwort erzeugt.
Laden Sie danach wieder ein Programm hoch.

## Weiter {#next}

- [Erster Start](first-boot.md): Passwort auslesen und das Web-Panel öffnen.
- [Prüftisch-Test](bench-test.md): die Platine prüfen, bevor sie ins Auto kommt.
