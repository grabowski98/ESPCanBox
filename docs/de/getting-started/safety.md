# Sicherheit zuerst

> [!NOTE]
> **Maschinell übersetzt, noch nicht geprüft**
>
> Diese Seite wurde automatisch übersetzt. Maßgeblich ist die englische Seite. Fehler in der
> Übersetzung können Sie hier melden: [Übersetzungen](../../en/contributing/translations.md#send-your-work).

Lesen Sie diese Seite, bevor Sie irgendetwas bauen, flashen oder anschließen. Sie ist bewusst kurz
gehalten.

## Begriffe auf diesen Seiten {#words-used-on-these-pages}

- **das Gerät**: die ESP32-S3-Platine dieses Projekts;
- **die Box** oder **CAN-Box**: das Nachrüst-Interface, das dem Radio beiliegt;
- **das Radio**: das Android-Autoradio (Headunit);
- **nur Mithören** (listen-only): Das Gerät empfängt CAN-Frames und sendet nichts auf den
  Fahrzeugbus;
- **TWAI**: der im ESP32-S3 eingebaute CAN-Controller;
- **SLNT**: der Silent-Pin des CAN-Transceiver-Moduls; High = Sender des Moduls abgeschaltet;
- **BSI**: das Bordnetzsteuergerät des Autos;
- **`JP1`**: ein Jumper auf der Prototyp-Platine in der TX-Leitung zum CAN-Modul;
- **Umgebung** (Build-Umgebung, in PlatformIO „environment“): ein benannter Satz von
  Build-Optionen; er legt fest, was das Programm kann.

Weitere Begriffe stehen im [Glossar](../../en/contributing/glossary.md).

## Was dieses Projekt ist {#what-this-project-is}

- Ein Hobbyprojekt, ohne Mängelgewähr („as is“) und ohne jede Garantie. Die Nutzung erfolgt auf
  eigene Gefahr.
- Es wurde an **einem Auto** (einem Peugeot 508 SW, Baujahr 2015) mit einem Android-Radio
  entwickelt und gemessen. An jedem anderen Auto gilt jeder Frame als **unbestätigt**
  (unverified), bis Sie ihn selbst aufgezeichnet haben.
- Es ist **nicht** für sicherheitsrelevante Aufgaben gedacht. Schließen Sie es nicht an Bremsen,
  Lenkung, Airbags, Motorsteuerung oder an einen Bus an, über den diese kommunizieren.
- Das Projekt steht in keiner Verbindung zu Peugeot, Stellantis, Simple Soft, Raise, Junsun oder
  FYT. Die Namen werden nur genannt, um zu sagen, womit getestet wurde.

## Das Gerät hört standardmäßig nur mit {#the-device-listens-by-default}

Zum Auto hin ist das Gerät ein reiner CAN-Empfänger. In jedem normalen Build **hört es nur mit**:

- der TWAI-Controller läuft im Listen-only-Modus (er sendet nicht einmal das ACK-Bit);
- das Programm hält den Pin `SLNT` des CAN-Transceivers auf High, sodass der Sender des Chips
  abgeschaltet ist;
- die Builds `listen`, `decoder`, `listen_wifi`, `decoder_wifi` und `listen_generic_wifi`
  enthalten überhaupt keinen Sendecode (das Verzeichnis `firmware/src/can_tx/` wird nicht
  mitkompiliert; `firmware/tools/check_no_can_tx.sh` prüft die fertig kompilierten Programme).

> [!CAUTION]
> **Senden kann den Zustand des Autos verändern**
>
> Flashen Sie `decoder_tx_wifi` nur, wenn Sie
> [Senden auf dem CAN-Bus](../../en/safety/transmit.md) gelesen haben und das Risiko in Kauf
> nehmen. Senden Sie niemals Frames, die Sie nicht selbst an diesem Auto aufgezeichnet haben.

Nur `decoder_tx_wifi` (und dasselbe Programm für Platine v2, `decoder_tx_wifi_v2`) kann auf den
Fahrzeugbus senden, und das auch erst, nachdem Sie es bewusst scharf geschaltet und das Gerät neu
gestartet haben:

| Build | Frames, die er auf den Fahrzeugbus senden darf |
|---|---|
| alle Umgebungen außer `decoder_tx_wifi` und `decoder_tx_wifi_v2` | keine |
| `decoder_tx_wifi` (Standard) | nur Frame `15B`, geprüft werden nur ID und Länge, nach `cantx on` und einem Neustart |
| `decoder_tx_wifi` mit `-DCAN_TX_EXPERIMENTAL=1` in Ihrer eigenen `platformio_override.ini` | `15B` und zusätzlich der Versuchs-Frame `1A9` (nur die Tasten für Einparkhilfe und Toter-Winkel-Warner) |

Die Klimaanlage vom Radio aus zu steuern, funktioniert mit diesem Projekt **nicht**. Bei `15B`
hat das BSI die Einstellungen übernommen (zu sehen in Frame `260`), ob sich im Auto aber sichtbar
etwas geändert hat, wurde **nicht geprüft**. Was jeder einzelne Frame am Referenzauto bewirkt hat:
[Senden auf dem CAN-Bus](../../en/safety/transmit.md).

## Hardware-Sperre auf der Prototyp-Platine {#hardware-lock-on-the-prototype-board}

Die [Prototyp-Platine](../../en/hardware/prototype-pcb.md) hat laut Schaltplan eine
Hardware-Sperre: Der Pin `SLNT` des CAN-Moduls liegt über einen Pull-up-Widerstand auf 3,3 V, und
der Jumper `JP1` bleibt **offen**. Solange `JP1` offen ist, kann kein Programm auf den Bus senden.

Die Platine des Autors wurde später für Sendetests umgebaut (`JP1` geschlossen, `SLNT` an
GPIO6). Bei so einer Platine entscheidet **allein die Firmware**, ob das Gerät sendet. Lassen Sie
`JP1` offen, es sei denn, Sie bauen ganz bewusst die Sende-Firmware.

## Bevor Sie anfangen {#before-you-start}

Diese Regeln stammen aus der Entwicklung dieses Projekts selbst. Halten Sie sie in dieser
Reihenfolge ein.

1. **Erst messen, dann anschließen.** Finden Sie heraus, auf welchen Pins CAN liegt, um welchen
   Bustyp es sich handelt (High-Speed oder fehlertoleranter Low-Speed-CAN) und mit welcher
   Bitrate er läuft: mit einem Multimeter, besser noch mit einem Oszilloskop oder Logikanalysator.
   Schließen Sie nichts an den Bus an, solange Sie das nicht wissen. Wie das geht, zeigt die Seite
   [Ihren CAN-Bus finden](../make-it-yours/find-your-bus.md).
2. **Kein Abschlusswiderstand.** Der Fahrzeugbus ist bereits terminiert. Schalten Sie den
   120-Ω-Abschlusswiderstand Ihres CAN-Moduls ab und setzen Sie keinen zusätzlichen ein.
3. **Zuerst nur mithören.** Auf dem Schreibtisch können Sie jeden Mithör-Build verwenden. Im Auto
   nehmen Sie `listen` oder `listen_wifi` nur am Referenzauto (Peugeot 508, Profil PSA AEE2010);
   in jedem anderen Auto ausschließlich `listen_generic_wifi` (generisches Profil: zeichnet Frames
   auf, sendet nichts an das Radio). Aufzeichnen, dekodieren, vergleichen. Senden kommt ganz zum
   Schluss, wenn überhaupt.
4. **Keine Schreibzugriffe auf Steuergeräte des Autos.** Dieses Projekt macht keine Diagnose und
   schreibt nie in Steuergeräte des Autos (weder ins BSI noch in andere). Bauen Sie keinen solchen
   Code ein.
5. **Pro Leitung nur eine Quelle.** Verwenden Sie den Decoder-Modus (`decoder`, `decoder_wifi`)
   nur, wenn die nachgerüstete CAN-Box abgesteckt ist. Zwei Sender auf der Datenleitung zum Radio
   oder zwei Quellen auf der ACC-Leitung bedeuten kurzgeschlossene Ausgänge.
6. **Erst auf den Prüftisch, dann ins Auto.** Versorgen Sie die Trägerplatine aus einem
   Labornetzteil mit Strombegrenzung (etwa 100 mA beim ersten Einschalten), bevor Sie damit ins
   Auto gehen. Das ESP32-S3-Board allein am USB-Kabel braucht kein Labornetzteil. Siehe
   [Prüftisch-Test](../quick-start/bench-test.md).

## 12 V und die Batterie {#12-v-and-the-battery}

> [!WARNING]
> **Eingangsschutz bestücken, bevor es ins Auto geht**
>
> Bestücken Sie auf der Prototyp-Platine die Schutzdiode `D2` (SMBJ18A) gegen Überspannungsspitzen
> und verwenden Sie einen Eingangskondensator mit mindestens 35 V Spannungsfestigkeit, bevor Sie
> die Platine im Auto anschließen. Lassen Sie die Sicherungen drin; eine Drahtbrücke anstelle
> einer Sicherung ist nur auf dem Prüftisch zulässig.

- Das Gerät hängt an Dauerplus (12 V), genau wie die CAN-Box, die es ersetzt. Nach 30 s Ruhe auf
  dem Bus geht es in den Tiefschlaf. Der Schlafmodus und die Stromaufnahme im Schlaf wurden an der
  Hardware **noch nicht gemessen**. Messen Sie den Ruhestrom des Autos
  mit und ohne Gerät, bevor Sie es tagelang angeschlossen lassen.
- Mit eingeschaltetem WLAN zieht das Gerät mehr Strom. Die Firmware schaltet das WLAN ab, wenn das
  Auto schläft und niemand das Panel benutzt.

## Das Web-Panel und Aktualisierungen über WLAN {#the-web-panel-and-updates-over-wi-fi}

Die `*_wifi`-Builds spannen ein eigenes WLAN mit einem Web-Panel auf. Beachten Sie die Grenzen:

- das Panel arbeitet mit unverschlüsseltem HTTP; verschlüsselt ist nur das WLAN selbst (WPA2);
- das Gerätepasswort ist zugleich der WLAN-Schlüssel;
- Firmware-Images, die über WLAN hochgeladen werden, sind **nicht signiert**. Wer das Passwort
  kennt, kann ein anderes Programm flashen. Auf einer Platine ohne Hardware-Sperre könnte dieses
  Programm senden.

Mehr dazu auf der Seite [Sicherheitsmodell](../../en/safety/security.md).

## Weiter {#next}

[Was Sie brauchen](../../en/getting-started/requirements.md): Platine, Bauteile und Werkzeug.
