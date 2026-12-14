# Überblick

![Projektlogo: eine Punktmatrix-Anzeige](../assets/brand/logo-animated.svg)

> [!NOTE]
> **Maschinell übersetzt, noch nicht geprüft**
>
> Diese Seite wurde automatisch übersetzt. Maßgeblich ist die englische Seite. Fehler in der
> Übersetzung können Sie hier melden: [Übersetzungen](../en/contributing/translations.md#send-your-work).

Dieses Projekt ist ein offenes Gerät auf Basis des ESP32-S3, das zwischen dem CAN-Bus des Autos
und einem Android-Radio sitzt. Es kann die CAN-Box („die Box“) ersetzen, die dem Radio als
Nachrüst-Interface beiliegt.

> [!CAUTION]
> **Hobbyprojekt, ohne Gewähr**
>
> Die Nutzung erfolgt auf eigene Gefahr und am eigenen Auto. Standardmäßig liest das Gerät auf dem
> Fahrzeugbus **nur mit**. Zum Senden brauchen Sie einen separaten Build, den Sie außerdem von
> Hand scharf schalten müssen. Verwenden Sie es für nichts, was die Sicherheit betrifft. Lesen
> Sie [Sicherheit](getting-started/safety.md), bevor Sie irgendetwas anschließen.

> [!NOTE]
> **Keine Verbindung zu den Herstellern**
>
> Dieses Projekt steht in keiner Verbindung zu Peugeot, Stellantis, Simple Soft, Raise, Junsun
> oder FYT und wird von diesen weder unterstützt noch empfohlen. Die Namen werden nur genannt, um
> zu sagen, womit getestet wurde.

## Was das Gerät macht {#what-the-device-does}

- **Liest den CAN-Bus des Autos mit**, im Modus „nur Mithören“, wobei der Transceiver stumm
  geschaltet bleibt. Außer `decoder_tx_wifi` enthält keine Build-Umgebung überhaupt Sendecode.
- **Gibt die Pieptöne der Parksensoren** über einen eigenen Lautsprecher aus, anhand von Frame
  `0E1`.
- **Kommuniziert mit dem Radio** im Decoder-Modus, über UART, im „XP“-Protokoll der Simple-Soft-Box:
  Tasten, Anzeige der Parksensoren, Bordcomputer, Außentemperatur, Zustand der Klimaanlage,
  Türen und Fahrzeugeinstellungen.
- **Steuert drei 12-V-Ausgänge** im Decoder-Modus: ACC (Stromversorgung des Radios),
  Beleuchtung und Rückwärtsgang.
- **Web-Panel** über ein eigenes WLAN: Status, CAN-Frames live, Konsole, Aufzeichnung und
  Firmware-Aktualisierung.
- **USB-Konsole** mit festem Zeilenformat (`can0 ID#DATA`, Kommentare beginnen mit `#`).

Wie die Teile zusammenspielen: [So funktioniert es](../en/getting-started/how-it-works.md).

[![Übersicht im Web-Panel (Mock-Gerät, dunkles Design)](../assets/screenshots/panel-dashboard.png)](../assets/screenshots/panel-dashboard.png)

## Was getestet ist {#what-is-tested}

Firmware und Platine wurden an **einem** Auto mit **einem** Radio entwickelt und gemessen:

| Auto | Profil | Status |
|---|---|---|
| Peugeot 508 SW, 2015 (PSA AEE2010) | `psa_aee2010` | an einem Auto gemessen (measured) |
| jedes Auto | `generic` | nur Mithören: zeichnet Frames auf, sendet nichts an das Radio, 12-V-Ausgänge aus |

Am Referenzauto läuft der Bus am Radio mit 125 kbit/s (gemessen: fehlerfrei empfangen). Die
Spannungen sprechen für fehlertoleranten Low-Speed-CAN; bestätigen lässt sich das nur mit einem
Oszilloskop. Details: [Peugeot 508 SW](../en/reference/vehicles/peugeot-508.md).

Der Firmware-Baum in diesem Repository ist eine umstrukturierte Fassung der Version, die vorher im
Referenzauto lief. Version 2.0.0 kompiliert, besteht die Host-Tests, wurde auf dem Prüftisch mit
einer Platine ESP32-S3-WROOM-1-N16R8 getestet und am 20.11.2026 in einem Auto ausprobiert.

## Wo anfangen? {#where-to-start}

Gehen Sie die Seiten in dieser Reihenfolge durch:

1. [Sicherheit](getting-started/safety.md): was schiefgehen kann und welche Regeln im Projekt gelten.
2. [Was Sie brauchen](../en/getting-started/requirements.md): Platine, Bauteile und Werkzeug.
3. [Schnellstart](quick-start/flash.md): bauen, flashen und das Panel auf dem Schreibtisch öffnen,
   ganz ohne Auto.
4. Danach geht es auf einem von zwei Wegen weiter:
    - **Ihr Auto ist nicht das Referenzauto:** [Für Ihr Auto anpassen](make-it-yours/porting-checklist.md)
      zeigt, wie Sie den Bus finden, aufzeichnen, Frames dekodieren und ein Profil schreiben.
    - **Sie haben das Referenzauto und das passende Radio:** [Einbau im Auto](../en/install-in-car/checklist.md).
5. [Beitragen](make-it-yours/contribute.md): Ihre Aufzeichnungen oder die Beschreibung Ihres Autos.

Noch keine Platine? Das Mock-Gerät lässt das Web-Panel mit einer Aufzeichnung aus dem Auto auf
Ihrem Computer laufen, siehe [Erster Start](quick-start/first-boot.md).

## Lizenzen {#licences}

Code Apache-2.0, Dokumentation CC BY 4.0, Hardware CERN-OHL-S-2.0. Welche Lizenz für welche
Dateien gilt und welche Teile anderer Projekte in den Firmware-Images stecken, steht in
`README.md` und `NOTICE` im Repository. Autor: grabowski98.
