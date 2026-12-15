<!-- Project name: "project_name" in project.json. tools/set_project_name.py --apply rewrites the title line ("# ...") under the logo. The logo is a drawing: no tool rewrites it; the animated header logo is generated from it by tools/make_logo_animation.py (docs/en/contributing/brand.md). -->
<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/assets/brand/logo-animated.svg">
    <source media="(prefers-color-scheme: light)" srcset="docs/assets/brand/logo-animated.svg">
    <img src="docs/assets/brand/logo-transparent.svg" alt="Projektlogo: eine Punktmatrix-Anzeige mit dem Projektnamen" width="527">
  </picture>
</p>

# ESPCanBox

Ein offenes Gerät auf Basis des ESP32-S3, das zwischen dem CAN-Bus des Autos und einem
Android-Radio sitzt und die CAN-Box ersetzen kann, die dem Radio als Nachrüst-Interface beiliegt.

[English](README.md) | [Polski](README.pl.md) | Deutsch | [Español](README.es.md) | [Русский](README.ru.md) | [Українська](README.uk.md)

<p align="center">
  <a href="hardware/board-v2/photos/board-v2_angle.jpg"><img src="hardware/board-v2/photos/board-v2_angle.jpg" alt="Assembled ESPCanBox board v2, angled view" width="600"></a>
  <br>
  <a href="hardware/board-v2/photos/board-v2_top.jpg"><img src="hardware/board-v2/photos/board-v2_top.jpg" alt="Board v2, top" width="290"></a>
  <a href="hardware/board-v2/photos/board-v2_bottom.jpg"><img src="hardware/board-v2/photos/board-v2_bottom.jpg" alt="Board v2, bottom" width="290"></a>
  <br>
  <sub>Platine v2, bestückt und im Auto getestet. Mehr: <a href="hardware/board-v2/">hardware/board-v2</a></sub>
</p>

> [!NOTE]
> **Maschinell übersetzt, noch nicht geprüft.** Diese Datei ist eine Übersetzung von
> [README.md](README.md). Maßgeblich ist der englische Text. Fehler in der Übersetzung können Sie
> hier melden: [Übersetzungen](docs/en/contributing/translations.md#send-your-work).

> [!WARNING]
> **Hobbyprojekt, ohne Mängelgewähr („as is“) und ohne jede Garantie.** Die Nutzung erfolgt auf
> eigene Gefahr und am eigenen Auto.
>
> - Standardmäßig liest das Gerät auf dem Fahrzeugbus **nur mit**. Zum Senden brauchen Sie einen
>   separaten Build (`decoder_tx_wifi`), den Sie außerdem von Hand scharf schalten müssen. Lesen
>   Sie [Senden auf dem CAN-Bus](docs/en/safety/transmit.md), bevor Sie ihn bauen.
> - Verwenden Sie es für nichts, was die Sicherheit betrifft (Bremsen, Lenkung, Airbags,
>   gesetzlich vorgeschriebene Beleuchtung). Dafür ist es weder ausgelegt noch getestet.
> - Firmware und Platine wurden an **einem** Auto mit **einem** Radio entwickelt und gemessen.
>   Alle anderen Autos sind ungetestet.
> - Dieses Projekt steht in keiner Verbindung zu Peugeot, Stellantis, Simple Soft, Raise, Junsun
>   oder FYT und wird von diesen weder unterstützt noch empfohlen. Die Namen werden nur genannt,
>   um zu sagen, womit getestet wurde.

## Bildschirmfotos

<table>
  <tr>
    <td align="center" valign="top" width="50%"><a href="docs/assets/screenshots/panel-dashboard.png"><img src="docs/assets/screenshots/panel-dashboard.png" alt="Übersicht bei laufendem Motor, die vorderen Sensoren piepen" width="250"></a><br><sub>Übersicht: Fahrzeugzustand und Parksensoren</sub></td>
    <td align="center" valign="top" width="50%"><a href="docs/assets/screenshots/panel-can.png"><img src="docs/assets/screenshots/panel-can.png" alt="Reiter CAN: Frame-Tabelle und Live-Vorschau einer Aufzeichnung" width="250"></a><br><sub>Reiter CAN: Frames live</sub></td>
  </tr>
  <tr>
    <td align="center" valign="top" width="50%"><a href="docs/assets/screenshots/panel-radio-keymap.png"><img src="docs/assets/screenshots/panel-radio-keymap.png" alt="Editor für die Tastenbelegung mit den voreingestellten Vertauschungen und der zuletzt gedrückten Taste" width="250"></a><br><sub>Reiter Radio: Tastenbelegung</sub></td>
    <td align="center" valign="top" width="50%"><a href="docs/assets/screenshots/panel-system-firmware-wizard.png"><img src="docs/assets/screenshots/panel-system-firmware-wizard.png" alt="Update-Assistent: Eine Decoder-Datei für ein reines Mithör-Gerät muss ausdrücklich abgehakt werden" width="250"></a><br><sub>Firmware-Update im Browser</sub></td>
  </tr>
</table>

Alle Ansichten mit Erklärung: [Rundgang durch das Panel](docs/en/reference/panel-tour.md) (Englisch). Die Bilder stammen vom Mock-Gerät, nicht aus einem Auto.

## Für wen es ist

Für Bastler, die eine kleine Platine löten, mit einem Multimeter umgehen und Firmware mit
PlatformIO bauen können (die Anleitungen zeigen jeden Befehl). Was Sie davon haben, hängt von
Ihrem Auto und Ihrem Radio ab:

- **Peugeot 508 SW (PSA AEE2010) mit einem Android-Radio, das das „XP“-Protokoll spricht:** Das
  Gerät kann die CAN-Box ersetzen: Tasten, Parksensoren, Bordcomputer und Stromversorgung des
  Radios.
- **Jedes andere Auto:** CAN-Bus mithören und aufzeichnen (Build `listen_generic_wifi`), dann
  dekodieren und mit den Anleitungen unter
  [Für Ihr Auto anpassen](docs/de/make-it-yours/porting-checklist.md) ein eigenes Fahrzeugprofil
  schreiben. Solange es Ihr Profil nicht gibt, geht nichts an das Radio.
- **Jedes andere Radio:** „XP“ ist bisher das einzige Radioprotokoll. Für ein anderes Radio
  braucht die Firmware ein neues Protokoll ([Radio-Zuordnung](docs/de/make-it-yours/radio-mapping.md)).

## Was es macht

- **Liest den CAN-Bus des Autos mit** und sendet in den Standard-Builds nie. Sendecode enthält
  nur der separate Build `decoder_tx_wifi`; ein Skript prüft das nach jedem Build.
- **Gibt die Pieptöne der Parksensoren** über einen eigenen kleinen Lautsprecher aus.
- **Kommuniziert mit dem Radio** im Decoder-Modus, so wie vorher die CAN-Box: Lenkrad- und
  Mittelkonsolentasten, Anzeige der Parksensoren, Bordcomputer, Außentemperatur, Zustand der
  Klimaanlage, Türen und Fahrzeugeinstellungen.
- **Schaltet drei 12-V-Leitungen** für das Radio im Decoder-Modus: ACC (Stromversorgung des
  Radios), Beleuchtung, Rückwärtsgang.
- **Web-Panel** über ein eigenes WLAN: Status, CAN-Frames live, Konsole, Aufzeichnung,
  Firmware-Aktualisierung. Sprachen des Panels: Englisch, Polnisch, Deutsch, Spanisch, Russisch,
  Ukrainisch (die letzten vier sind maschinelle Übersetzungen, die noch geprüft werden müssen).
- **USB-Konsole** mit festem Zeilenformat, das sich von Programmen auswerten lässt
  (siehe [Konsole](docs/en/reference/console.md)).
- **Fahrzeugprofil und Radioprotokoll werden beim Bauen festgelegt:** `psa_aee2010`
  (Referenzauto) oder `generic` (jedes Auto, nur Mithören); Radioprotokoll `XP` oder `NONE`. Eine
  Vorlage für Ihr eigenes Auto liegt in `firmware/lib/car_example`
  (siehe [Profil schreiben](docs/de/make-it-yours/write-a-profile.md)).
- **Tests auf Ihrem Computer** für die gesamte Logik, mit Aufzeichnungen aus dem Auto und ohne
  Hardware (siehe [Host-Tests](docs/en/testing/host-tests.md)).
- **Optionaler Sende-Build** (`decoder_tx_wifi`): In der Grundeinstellung kann er nur einen
  einzigen Frame senden, die Anfrage für die Fahrzeugeinstellungen `15B` (geprüft werden nur ID
  und Länge), und das auch erst, nachdem Sie ihn scharf geschaltet haben. Den Versuchs-Frame
  `1A9` gibt es nur in einem Build mit `-DCAN_TX_EXPERIMENTAL=1`. Die Klimaanlage auf diesem Weg vom Radio aus zu steuern,
  hat **nicht** funktioniert. Details: [Senden auf dem CAN-Bus](docs/en/safety/transmit.md).

Stand von Version 2.0.0: Die Firmware in diesem Repository ist eine umstrukturierte Fassung der
Version, die vorher im Referenzauto lief. Sie kompiliert, besteht die Host-Tests und wurde auf
dem Prüftisch mit einer Platine ESP32-S3-WROOM-1-N16R8 getestet. Am 20.11.2026 wurde sie in einem
Auto ausprobiert, einschließlich Tiefschlaf und Aufwachen über den Bus; die Sendesperren (nach dem
Einschalten der Zündung, beim Anlassen, im Rückwärtsgang) sind nur durch Host-Tests abgedeckt.
Details: [CHANGELOG.md](CHANGELOG.md).

## Unterstützte Autos

| Auto | Firmware-Profil | Status |
|---|---|---|
| Peugeot 508 SW, 2015 (PSA AEE2010) | `psa_aee2010` | an einem Auto gemessen (measured) |
| jedes Auto | `generic` (Build `listen_generic_wifi`) | nur Mithören: zeichnet Frames auf, sendet nichts an das Radio, 12-V-Ausgänge aus |

Am Referenzauto läuft der Bus am Radio mit 125 kbit/s (gemessen). Die Spannungen sprechen für
fehlertoleranten Low-Speed-CAN (CANH etwa 0,65 V, CANL etwa 4,5 V im Mittel bei eingeschalteter
Zündung); mit dem Oszilloskop ist das noch nicht bestätigt. Details:
`vehicles/peugeot-508-sw-2015/README.md` und `vehicles/SUPPORTED.md`.

## Unterstützte Radios

| Radioprotokoll | Firmware | Status |
|---|---|---|
| „XP“ (Protokoll der CAN-Box von Simple Soft, Android-Radio auf der FYT-Plattform, CAN-Profil „XP Simple Soft -> Peugeot 508 -> Type 2“) | `-DRADIO_PROTOCOL=XP` | an einem Radio gemessen (UART-Aufzeichnungen von Box und Radio) |
| kein Radio | `-DRADIO_PROTOCOL=NONE` | auf dem UART wird nichts gesendet |

Beschreibung des Protokolls, allein aus Aufzeichnungen erstellt: `radios/xp-simple-soft/protocol.md`.

## Schnellstart

So bringen Sie das Gerät auf dem Schreibtisch zum Laufen, ganz ohne Auto. Sie brauchen ein
ESP32-S3-Board mit 16 MB Flash und 8 MB PSRAM (N16R8) und ein USB-Kabel. Ausführliche Anleitung:
[Schnellstart](docs/de/quick-start/flash.md).

1. **Lesen Sie [Sicherheit](docs/de/getting-started/safety.md).** Vorher kommt nichts ins Auto.
2. **Werkzeuge installieren.** Installieren Sie [uv](https://docs.astral.sh/uv/); damit läuft
   PlatformIO, ohne dass Sie es extra installieren müssen. Git for Windows (Git Bash) brauchen Sie
   zum Flashen nicht, sondern erst für die Tests auf dem Computer und für die Seiten unter „Für Ihr
   Auto anpassen“ (eigenes Auto oder Radio).
3. **Den Build „nur Mithören“ mit Web-Panel bauen und flashen.** Geben Sie im obersten Ordner des
   Repositorys ein (unter Windows in der PowerShell):

   ```
   uvx platformio run -d firmware -e listen_wifi -t upload
   ```

4. **USB-Konsole öffnen** (115200 Baud), zum Beispiel mit
   `uvx platformio device monitor -d firmware`. Was Sie tippen, wird nicht angezeigt; schließen Sie
   jeden Befehl mit Enter ab. Geben Sie `ver` ein, dann `stat`, dann `wifi` (Netzwerkname) und
   `wifi showpass` (Passwort). Das Passwort darf in keinem Log stehen, das Sie weitergeben.
5. **Panel öffnen.** Verbinden Sie ein Handy oder einen Laptop mit dem WLAN des Geräts (den
   Namen zeigt `wifi` an), rufen Sie `http://10.50.8.1` auf und melden Sie sich mit diesem
   Passwort an. Die Sprache wählen Sie auf der Anmeldeseite.

Für ein anderes Auto als das Referenzauto nehmen Sie später `listen_generic_wifi`.

Weiter geht es mit dem [Prüftisch-Test](docs/de/quick-start/bench-test.md), danach mit
[Für Ihr Auto anpassen](docs/de/make-it-yours/porting-checklist.md) für ein anderes Auto oder mit
[Einbau im Auto](docs/en/install-in-car/checklist.md) für das Referenzauto.

Noch keine Platine? Das Mock-Gerät lässt das Panel mit einer Aufzeichnung auf Ihrem Computer laufen:
`python -I firmware/tools/mock_device.py firmware/test_data/captures/can_20261111_191045.log`
(unter Linux und macOS: `python3`; siehe [Erster Start](docs/de/quick-start/first-boot.md)).

## Dokumentation

- [Überblick](docs/de/index.md) und [So funktioniert es](docs/en/getting-started/how-it-works.md)
- [Sicherheit](docs/de/getting-started/safety.md), [Senden auf dem CAN-Bus](docs/en/safety/transmit.md),
  [Sicherheitsmodell](docs/en/safety/security.md)
- [Hardware](docs/en/hardware/overview.md): Prototyp-Platine, Stückliste, Gehäuse, Verkabelung
- [Für Ihr Auto anpassen](docs/de/make-it-yours/porting-checklist.md): eigenes Auto aufzeichnen,
  dekodieren und hinzufügen
- [Referenz](docs/en/reference/architecture.md): Protokoll, Konsole, Panel-API, Pins
- [Fehlersuche](docs/en/troubleshooting/index.md) und [FAQ](docs/en/troubleshooting/faq.md)

Am besten liest sich die Dokumentation als fertig gebaute Website: mit Menü, Suche und
Sprachumschalter. Um sie lokal anzusehen, führen Sie im obersten Ordner des Repositorys diesen
Befehl aus und öffnen dann http://127.0.0.1:8000:

```
uvx --from mkdocs-material==9.8.1 --with mkdocs-static-i18n==1.3.1 mkdocs serve
```

Die Online-Adresse der Website wird hier nach der Veröffentlichung ergänzt. Die Dateien in `docs/`
lassen sich auch direkt auf GitHub lesen; auch dort funktionieren alle Links zwischen ihnen.

## Sprachen

- Dokumentation: Englisch (`docs/en/`, maßgeblich). Maschinelle Übersetzungen, noch nicht
  geprüft: [Polski](docs/pl/index.md) (alle Seiten), [Deutsch](docs/de/index.md),
  [Español](docs/es/index.md), [Русский](docs/ru/index.md), [Українська](docs/uk/index.md) (je 13
  Seiten); fehlt eine Seite, wird die englische angezeigt. So können Sie helfen:
  [Übersetzungen](docs/en/contributing/translations.md).
- Web-Panel: en, pl, de, es, ru, uk in `firmware/web/i18n/`.
- USB-Konsole, Konsolenbefehle und API-Codes: absichtlich nur Englisch (Programme werten sie aus).

## Mitmachen

Siehe [CONTRIBUTING.md](CONTRIBUTING.md), [CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md) und
[ROADMAP.md](ROADMAP.md). Sicherheitslücken: [SECURITY.md](SECURITY.md). Änderungen:
[CHANGELOG.md](CHANGELOG.md).

Das ist ein Hobbyprojekt. Fragen und Pull Requests sind willkommen, aber es gibt keine Zusage,
dass eine Antwort oder ein Fix innerhalb einer bestimmten Zeit kommt.

## Lizenzen

- Code: Apache-2.0 ([LICENSE](LICENSE), [NOTICE](NOTICE));
- Dokumentation und Bilder: CC BY 4.0 ([LICENSE-docs](LICENSE-docs));
- Hardware (KiCad-Dateien, Gehäuse): CERN-OHL-S-2.0 ([LICENSE-hardware](LICENSE-hardware)).

Welche Lizenz für welche Dateien gilt:

| Lizenz | Dateien |
|---|---|
| Apache-2.0 | `firmware/` (samt Web-Panel, Testdaten und Aufzeichnungen), `tools/`, der Code in `extras/`, `vehicles/*/*.dbc`, `hardware/prototype-v1/enclosure/gen_enclosure.py`, Build- und CI-Dateien sowie alle Dateien, die in den beiden Zeilen darunter nicht genannt sind |
| CC BY 4.0 | `docs/`, alle Markdown-Dateien (`*.md`), die Logos (`docs/assets/brand/`, `hardware/brand/`), Fotos, Screenshots, Renderings und Zeichnungen |
| CERN-OHL-S-2.0 | in `hardware/prototype-v1/`: die KiCad-Dateien, die PDF- und Druckdateien, `bom.csv`, die Gehäusemodelle (STL) |

**Lizenzierung der Dateien.** Die Dateien haben keinen eigenen Lizenzkopf. Für eine Datei ohne
eigenen Kopf gilt die Tabelle oben; nennt eine Datei ihre eigene Lizenz, gilt diese. Die Teile
anderer Projekte, die in einem Firmware-Image stecken (Arduino-Core für ESP32 unter
LGPL-2.1-or-later, ESP-IDF und seine Komponenten, die Laufzeitbibliothek des Compilers), sind mit
ihren Lizenzen und Links in [NOTICE](NOTICE) aufgeführt. Jedes Release-Archiv enthält die
Lizenztexte, NOTICE und einen Hinweis, wo es den Quellcode genau dieser Version gibt
([LICENSES/](LICENSES/THIRD-PARTY.md)).

Peugeot, Stellantis, Simple Soft, Raise, Junsun, FYT und die übrigen Produkt- und Firmennamen
gehören ihren Inhabern. Sie werden nur genannt, um die Kompatibilität zu beschreiben. Dieses
Projekt steht mit keinem von ihnen in Verbindung und wird von keinem unterstützt oder empfohlen.
ESP32 ist eine Marke von Espressif Systems; andere Namen sind Marken ihrer jeweiligen Inhaber und
werden nur genannt, um die Kompatibilität zu beschreiben.

Autor: grabowski98.
