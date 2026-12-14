# Ihr Auto teilen

> [!NOTE]
> **Maschinell übersetzt, noch nicht geprüft**
>
> Diese Seite wurde automatisch übersetzt. Maßgeblich ist die englische Seite. Fehler in der
> Übersetzung können Sie hier melden: [Übersetzungen](../../en/contributing/translations.md#send-your-work).

Sie haben ein Auto vermessen, das noch nicht in `vehicles/SUPPORTED.md` steht. Ihre Notizen helfen
dem Nächsten mit demselben Auto, auch ohne Firmware-Profil. Diese Seite erklärt, was Sie teilen
können, wie Sie es vorher bereinigen und wo welche Datei hingehört. Die allgemeinen Regeln für
Beiträge stehen in `CONTRIBUTING.md` im Hauptverzeichnis des Repositorys.

Das ist ein Hobbyprojekt mit einem einzigen Maintainer. Es gibt keine Zusage, dass eine Antwort
oder ein Review innerhalb einer bestimmten Zeit kommt.

## Was Sie teilen können {#what-you-can-share}

| Beitrag | Wohin damit |
|---|---|
| Eine Beschreibung des Autos und seines Busses | `vehicles/<make>-<model>-<year>/README.md`, auf Basis von `vehicles/_template/README.md` |
| Frames und Signale | `vehicles/<make>-<model>-<year>/<car>.dbc`, jeder Kommentar beginnt mit seinem Status |
| Steckeransichten und Pin-Tabellen | `vehicles/<make>-<model>-<year>/wiring.md`, mit Angabe, von welcher Seite aus Sie auf den Stecker schauen |
| Aufzeichnungen, die ein Test verwendet | `firmware/test_data/captures/`, mit einer Zeile in der dortigen `README.md` |
| Ein Firmware-Profil | `firmware/lib/car_<name>/` ([Ein Fahrzeugprofil schreiben](write-a-profile.md)) |
| Der zugehörige Host-Test | `firmware/test_host/<name>_car.cpp`, die Referenz in `firmware/test_host/expected/`, ein Block in `firmware/tools/run_host_tests.sh` ([Ihr Profil testen](test-your-profile.md)) |
| Was Ihr Radio mit den einzelnen Tastencodes macht | Ihre Fahrzeugseite, Abschnitt „Radio side“ ([Das Radio zuordnen](radio-mapping.md)) |
| Eine Zeile für die Liste der unterstützten Fahrzeuge | `vehicles/SUPPORTED.md`: Fahrzeug, Profil, Status, was funktioniert, Link zu Ihrer Seite |

Ein Pull Request, der nur die Fahrzeugseite enthält, ist willkommen. Wenn Sie kein Git verwenden,
geht auch ein Issue mit der Vorlage „New vehicle“.

## Die Regeln für Fakten {#the-rules-for-facts}

- Jeder Fakt hat einen Status: **gemessen** (measured; womit: Multimeter, Aufzeichnung, Konsole
  des Geräts; bei einer Aufzeichnung mit Datei und Schritt) oder **unbestätigt** (unverified; mit
  Quelle: eine öffentliche Datenbank, ein Forum, eine Zeichnung eines Händlers).
- Eine Schlussfolgerung ist keine Messung. „Die Spannungen sprechen für fehlertoleranten
  Low-Speed-CAN“ ist eine Schlussfolgerung; schreiben Sie dazu, was sie bestätigen würde.
- Schreiben Sie nur auf, was Sie selbst gesehen haben. „Nicht gemessen“ ist ein guter Eintrag.
- Nur Ihre eigene Arbeit: Ihre Aufzeichnungen, Fotos und Texte. Schicken Sie keinen
  dekompilierten Code, keine Firmware oder Apps von Box- oder Radioherstellern, keine daraus
  entnommenen Tabellen, keine Datenblätter und keinen Code, der aus Projekten mit
  inkompatibler Lizenz kopiert wurde.
  Verlinken Sie öffentliche Quellen, statt sie zu kopieren.

## Bereinigen Sie zuerst Ihre Aufzeichnungen {#clean-your-recordings-first}

Eine Busaufzeichnung kann die Fahrgestellnummer (VIN) Ihres Autos enthalten, und sie verrät, wann
und wie Sie gefahren sind. Bereinigen Sie jede Datei, bevor sie Ihren Computer verlässt.

### 1. Die Frames finden, die die VIN tragen {#1-find-the-frames-that-carry-the-vin}

Beim Referenzauto steht die VIN in den Frames `336`, `3B6` und `2B6` (gemessen: Aufzeichnungen des
Referenzautos). Diese drei IDs sind voreingestellt, sowohl im Bereinigungswerkzeug als auch in
`record.py`. **Bei einer anderen Marke kann die VIN in anderen Frames stecken oder überhaupt nicht
auf diesem Bus übertragen werden.** Klären Sie das, bevor Sie etwas teilen:

1. Lesen Sie Ihre VIN aus dem Fahrzeugschein ab. Tippen Sie sie in keine Datei, die Sie
   weitergeben.
2. Die VIN besteht aus 17 Buchstaben und Ziffern. Wandeln Sie die ersten drei Zeichen in
   hexadezimale ASCII-Codes um, zum Beispiel `V` = `56`, `F` = `46`, `3` = `33`.
3. Suchen Sie in Ihrer Aufzeichnung mit einem Texteditor nach diesen Bytes und danach nach den
   Hex-Codes der übrigen Zeichen. Jeder Frame, in dessen Daten ein Teil der VIN steckt, ist ein
   VIN-Frame. Als Text passen 17 Zeichen nicht in einen einzigen 8-Byte-Frame, rechnen Sie also
   mit mehreren. Finden Sie nichts, überträgt das Auto die VIN auf diesem Bus möglicherweise nicht
   als Text; vermerken Sie das auf Ihrer Fahrzeugseite.
4. Notieren Sie die IDs. Finden Sie keine, schreiben Sie „VIN frames: none found“ auf Ihre
   Fahrzeugseite.

### 2. Die Frames überschreiben {#2-overwrite-them}

Im Hauptverzeichnis des Repositorys:

```bash
python -I tools/sanitize_capture.py my_drive.log my_drive_clean.log --ids 336,3B6,2B6,ABC
python -I tools/sanitize_capture.py --check my_drive_clean.log --ids 336,3B6,2B6,ABC
```

Ersetzen Sie `ABC` durch die IDs Ihrer VIN-Frames (die drei voreingestellten IDs können Sie
drinlassen, sie schaden nicht). Das Werkzeug überschreibt die Daten dieser Frames mit Nullen
gleicher Länge: Zeilenzahl, Zeitstempel, IDs und Längen bleiben unverändert, sodass die Tests
weiter funktionieren. Außerdem ersetzt es eine Kopfzeile, in der Ihr serieller Port steht, durch
`# capture`. `--check` muss `0 problem(s)` melden.

### 3. Die Kommentare selbst lesen {#3-read-the-comments-yourself}

Kommentarzeilen (`# ...`) übernimmt das Werkzeug unverändert, und darin stehen Ihre
Markierungstexte. Öffnen Sie die Datei und suchen Sie nach Namen, Orten, Adressen, Netzwerknamen
oder sonstigen privaten Angaben.

### 4. Alles prüfen, was Sie hinzufügen {#4-scan-everything-you-add}

```bash
python -I tools/scan_private.py .
```

Das Skript sucht nach VINs, VIN-Frames mit Daten, E-Mail-Adressen, Windows-Benutzerpfaden,
MAC-Adressen und Gerätenetz-Namen mit echtem Suffix. Es muss ohne Fehler durchlaufen.

> [!WARNING]
> **Der Scanner kennt nur das VIN-Format des Referenzautos**
>
> `scan_private.py` erkennt eine VIN des PSA-Konzerns (`VF3` + 14 Zeichen) und die VIN-Frames von
> PSA. Die VIN einer anderen Marke oder Ihre eigenen VIN-Frames kennt er nicht. Die Schritte 1
> bis 3 bleiben also Ihre Aufgabe.

## Bevor Sie einen Pull Request öffnen {#before-you-open-a-pull-request}

Die Pull-Request-Vorlage enthält eine Checkliste. Für ein neues Auto kommt es auf diese Punkte an:

| Prüfung | Befehl | Erwartet |
|---|---|---|
| Aufzeichnungen bereinigt | `python -I tools/sanitize_capture.py --check <files> --ids ...` | `0 problem(s)` |
| Keine privaten Daten | `python -I tools/scan_private.py .` | keine Fehler |
| Host-Tests (in `firmware/`) | `bash tools/run_host_tests.sh` | `All tests match the references.` |
| Schichtentrennung (in `firmware/`) | `python -I tools/check_layering.py` | `Layering OK.` |
| Ihr Build (in `firmware/`) | `uvx platformio run -e listen_mycar` | `SUCCESS` |
| Links in der Dokumentation, falls Sie `docs/` geändert haben | `python -I tools/check_doc_links.py` | keine toten Links |

Ihre `platformio_override.ini` bleibt auf Ihrem Computer, sie steht nicht unter
Versionsverwaltung. Schreiben Sie in den Pull Request, welche Build-Umgebung Sie für Ihr Auto
verwendet haben und ob Sie die Firmware auf einer Platine und im Auto ausprobiert haben.

Ändern Sie in einem Pull Request, der ein Auto hinzufügt, keine vorhandenen Testreferenzen
(`firmware/test_host/expected/`, `golden/`, `golden_060/`). Eine eigene Referenzdatei
hinzuzufügen, ist dagegen in Ordnung.

## Senden gehört nicht zu einem Fahrzeugbeitrag {#transmission-is-not-part-of-a-car-contribution}

Ein mit `-DCAR_PROFILE=CUSTOM` gebautes Profil kann nicht senden, und die Firmware bietet keine
Möglichkeit, zur Laufzeit einen Sende-Frame hinzuzufügen. Ein Frame, den das Gerät senden darf,
braucht eine eigene Messung, eine in C++ geschriebene Inhaltsprüfung, einen Host-Test und ein
benanntes Profil in `firmware/src/config.h`. Das ist ein eigenes Thema und gehört nicht dazu, wenn
Sie ein Auto hinzufügen: Lesen Sie [Senden auf dem CAN-Bus](../../en/safety/transmit.md) und
eröffnen Sie zuerst ein Issue.

## Lizenzen {#licences}

Mit dem Einreichen eines Beitrags erklären Sie sich einverstanden, dass er unter den Lizenzen
dieses Repositorys veröffentlicht wird: Code Apache-2.0, Dokumentation CC BY 4.0, Hardware
CERN-OHL-S-2.0. Welche Lizenz für welche Dateien gilt, steht in `README.md`, Abschnitt „Licences“.

Dieses Projekt steht mit keinem Auto-, Radio- oder CAN-Box-Hersteller in Verbindung. Nennen Sie
Hersteller nur, um zu sagen, womit Sie getestet haben.
