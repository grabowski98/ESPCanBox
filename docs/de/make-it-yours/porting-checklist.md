# Portierungs-Checkliste

> [!NOTE]
> **Maschinelle Übersetzung, Prüfung ausstehend**
>
> Diese Seite wurde maschinell übersetzt und noch von niemandem geprüft. Maßgeblich ist die
> englische Fassung. Übersetzungsfehler melden Sie bitte hier: [Übersetzungen](../../en/contributing/translations.md#send-your-work).

Der komplette Weg von „ein Auto, das noch niemand gemessen hat“ bis „das Gerät ersetzt die
CAN-Box“ auf einer Seite. Arbeiten Sie die Liste von oben nach unten ab. Jede Zeile sagt, wann der
Schritt erledigt ist. Überspringen Sie keine Zeile, nur weil ein anderes Auto „wahrscheinlich“
genauso funktioniert: Jede Angabe zu Ihrem Auto braucht einen Status, **gemessen** (measured) oder
**unbestätigt** (unverified).

Tragen Sie Ihre Ergebnisse laufend in eine Kopie von `vehicles/_template/README.md` ein.
Befehle mit `tools/` führen Sie in dem Ordner aus, den die jeweilige Zeile nennt: im
Repository-Ordner oder in `firmware`.

> [!CAUTION]
> **Kein Schritt dieser Liste sendet auf den Fahrzeugbus**
>
> Alle hier verwendeten Builds hören am Fahrzeug-CAN-Bus nur mit. Ihr eigenes Profil lässt sich
> überhaupt nicht mit Sendefunktion bauen. Senden bei einem neuen Auto ist ein eigenes Projekt mit
> eigenen Regeln:
> [Senden auf dem CAN-Bus](../../en/safety/transmit.md).

## 1. Der Bus {#1-the-bus}

| Schritt | Erledigt, wenn | Seite |
|---|---|---|
| Die Leitungen CANH und CANL am Radio finden | Durchgang vom Stecker zu einem bekannten Punkt gemessen und Frames darauf empfangen | [Ihren CAN-Bus finden](find-your-bus.md) |
| Die Leitungsspannungen gegen Masse messen, Zündung an | Spannungen von CANH und CANL notiert | [Ihren CAN-Bus finden](find-your-bus.md) |
| Bustyp bestimmen: High-Speed oder fehlertoleranter Low-Speed-CAN | Ergebnis ausdrücklich als Schlussfolgerung notiert; Oszilloskop-Prüfung als erledigt oder noch offen vermerkt | [CAN-Anschluss](../../en/install-in-car/can-connection.md) |
| Den Abschlusswiderstand der alten CAN-Box messen | Widerstand CANH-CANL im stromlosen Zustand notiert | [Ihren CAN-Bus finden](find-your-bus.md#check-the-terminator-of-the-old-box) |
| `listen_generic_wifi` mit einem ersten Schätzwert für die Bitrate bauen und flashen | Konsole zeigt `# profile: car=generic radio=none board=proto_v1` | [Die Firmware flashen](../quick-start/flash.md) |
| Die Bitrate finden | Frames fehlerfrei empfangen mit einer der Bitraten 50, 100, 125, 250, 500 oder 1000 kbit/s | [Ihren CAN-Bus finden](find-your-bus.md) |
| Prüfen, ob der Bus bei abgezogenem Schlüssel verstummt | Zeit vom Abziehen des Schlüssels bis zur Busruhe, aus einer Aufzeichnung ermittelt | [Ihren CAN-Bus finden, Schritt 4](find-your-bus.md#step-4-when-is-the-bus-awake) |

## 2. Aufzeichnungen {#2-recordings}

| Schritt | Erledigt, wenn | Seite |
|---|---|---|
| Die Schritte planen | schriftlicher Plan: eine Aktion pro Schritt, jede dreimal wiederholt | [Den Bus aufzeichnen](record.md) |
| Mit Markierungen aufzeichnen | Datei mit einer Markierung pro Schritt; Zahl der verlorenen Frames geprüft | [Den Bus aufzeichnen](record.md) |
| Die Frames finden, die die VIN enthalten | IDs notiert oder „nicht gefunden“ vermerkt | [Ihr Auto teilen](contribute.md) |
| Die Aufzeichnung bereinigen (im Repository-Ordner) | `python -I tools/sanitize_capture.py --check` meldet 0 Probleme, mit den IDs Ihrer VIN-Frames in `--ids` | [Ihr Auto teilen](contribute.md) |

## 3. Signale {#3-signals}

Dekodieren Sie nur, was Sie brauchen. Nach Nutzen sortiert:

| Signal | Erledigt, wenn | Wofür |
|---|---|---|
| Zündung und Motorzustand | Byte und Werte für aus / an / Motor läuft, in drei Wiederholungen gesehen; [Sendeperiode des Frames](decode.md#how-often-a-frame-comes) bekannt (muss unter 1 s liegen) | ACC zum Radio |
| Rückwärtsgang | byte.bit, dreimal gesehen | Rückwärtsgang-Ausgang (Kamera) |
| Licht | byte.bit; [Sendeperiode des Frames](decode.md#how-often-a-frame-comes) bekannt (muss unter 1 s liegen) | Beleuchtungsausgang |
| Lenkradtasten | ein byte.bit-Muster pro Taste, keines davon in Ruhe vorhanden | Tasten zum Radio |
| Drehknöpfe | Zählerbyte, Richtung pro Raste | Weiter / Zurück |
| Parksensoren | Status, Zonen 0 bis 7 pro Sensor, Tonanforderung, Pieptonintervall, falls das Auto eines sendet; [Sendeperiode des Frames](decode.md#how-often-a-frame-comes) (muss unter 400 ms liegen) | Piepser, Sensorbild im Radio |
| Türen, Kofferraum, Motorhaube (optional) | ein Bit pro Tür, jede Tür offen und geschlossen gesehen | Türbild im Radio |
| Außentemperatur, Klimaanlage, Energiesparmodus, Einstellungen, Bordcomputer (optional) | Byte und Skalierung jedes Werts, mit der Anzeige im Auto abgeglichen | die zugehörigen Radioanzeigen |

Jedes Signal tragen Sie mit Frame, `byte.bit`, Werten, Status und dem Aufzeichnungsschritt, in dem
es sichtbar wurde, auf der Fahrzeugseite ein. Wie das geht, zeigt [Frames dekodieren](decode.md).

## 4. Profil {#4-profile}

| Schritt | Erledigt, wenn | Seite |
|---|---|---|
| `firmware/lib/car_example` nach `firmware/lib/car_<name>` kopieren und umbenennen | Dateien, Objekt, Namespace und Name in `library.json` umbenannt | [Ein Fahrzeugprofil schreiben](write-a-profile.md) |
| Nur gemessene Signale eintragen | jeder unbekannte Zeiger ist `nullptr`, jede unbekannte Tabelle leer | [Ein Fahrzeugprofil schreiben](write-a-profile.md) |
| Bytenummern umrechnen | Ihre Notizen (Byte 1 = erstes Byte) in Code-Indizes (`data[0]`, `byteIndex 0`) umgerechnet | [Ein Fahrzeugprofil schreiben](write-a-profile.md) |
| Über `powerOutputs` entscheiden | `true` nur mit einem zuverlässigen `decodeBody` | [Ein Fahrzeugprofil schreiben](write-a-profile.md) |
| `listen_mycar` bauen | `SUCCESS`, `car_<name>` in der Abhängigkeitsliste | [Ein Fahrzeugprofil schreiben](write-a-profile.md) |

## 5. Tests auf dem PC {#5-tests-on-the-pc}

| Schritt | Erledigt, wenn | Seite |
|---|---|---|
| Host-Test mit Ihrer bereinigten Aufzeichnung | Ausgabe Zeile für Zeile mit Ihren Markierungen abgeglichen, dann in `firmware/test_host/expected/` gespeichert | [Ihr Profil testen](test-your-profile.md) |
| Alle Host-Tests (in `firmware`) | `All tests match the references.` | [Host-Tests](../../en/testing/host-tests.md) |
| Schichtungsprüfung (in `firmware`) | `python -I tools/check_layering.py` endet mit `Layering OK.` | [Ihr Profil testen](test-your-profile.md) |
| Radiocodes geprüft | jede Ihrer Tasten liefert den gewünschten Code; Standard-Umbelegungen (`keyRemapDefaults`) nur die, die Sie wollen, und `keyRemapProtocol` nennt das Protokoll, zu dem diese Codes gehören. Mit einem eigenen Radioprotokoll (`-DRADIO_PROTOCOL=CUSTOM`): `firmware/test_host/radio_example.cpp` in einen eigenen Test kopieren, darin Ihre `protocol_<name>.cpp` statt `protocol_example.cpp` linken (wie der Build aussieht, zeigen die `radio_example`-Zeilen in `firmware/tools/run_host_tests.sh`) und prüfen, dass auf der Radioleitung nur Ihre eigene Rahmung erscheint, kein XP-Frame | [Das Radio zuordnen](radio-mapping.md) |

## 6. Prüftisch und Auto {#6-bench-and-car}

| Schritt | Erledigt, wenn | Seite |
|---|---|---|
| Prüftisch-Test mit Ihrem Build | Startzeilen zeigen Ihr Profil und `# can=ok`; 12-V-Ausgänge im Mithör-Build aus | [Prüftisch-Test](../quick-start/bench-test.md) |
| Im Auto parallel zur CAN-Box (`listen_mycar`) | Ihre Tasten erscheinen mit `keys`, Zündung und Rückwärtsgang in der Konsole, Pieptöne der Parksensoren aus dem Lautsprecher des Geräts; nichts an das Radio gesendet | [Erste Fahrt](../../en/install-in-car/first-drive.md) |
| Decoder-Modus (`decoder_mycar`, CAN-Box abgezogen) | Radio schaltet sich mit der Zündung ein und aus; Tasten, Rückfahrkamera und Sensorbild funktionieren | [Radioanschluss](../../en/install-in-car/radio-connection.md) |
| Notieren, was nicht funktioniert | aufgeführt unter „Not known yet“ auf Ihrer Fahrzeugseite | [Ihr Auto teilen](contribute.md) |

## 7. Teilen {#7-share}

| Schritt | Erledigt, wenn | Seite |
|---|---|---|
| Fahrzeugseite | `vehicles/<make>-<model>-<year>/README.md` mit einem Status in jeder Zeile | [Ihr Auto teilen](contribute.md) |
| Prüfung auf private Daten (im Repository-Ordner) | `python -I tools/scan_private.py .` mit 0 Fehlern | [Ihr Auto teilen](contribute.md) |
| Pull Request oder Issue | mit der Vorlage „New vehicle“ eröffnet | [Ihr Auto teilen](contribute.md) |

Auch eine Fahrzeugseite allein, ohne Firmware-Profil, ist ein nützlicher Beitrag.

Weiter: [Ihr Auto teilen](contribute.md).
