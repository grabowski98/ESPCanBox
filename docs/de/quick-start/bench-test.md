# Prüftisch-Test

> [!NOTE]
> **Maschinell übersetzt, noch nicht geprüft**
>
> Diese Seite wurde automatisch übersetzt. Maßgeblich ist die englische Seite. Fehler in der
> Übersetzung können Sie hier melden: [Übersetzungen](../../en/contributing/translations.md#send-your-work).

Auf dieser Seite prüfen Sie das Gerät auf dem Schreibtisch, bevor es auch nur in die Nähe des
Autos kommt. Jeder Abschnitt braucht etwas mehr Hardware als der vorherige. Hören Sie beim ersten
Punkt auf, der nicht passt, und suchen Sie die Ursache.

Das hier ist die Kurzfassung für den ersten Aufbau. Das vollständige Prüfprotokoll Schritt für
Schritt für einen neuen Firmware-Build, einschließlich der Prüfungen für Entwickler, steht auf der
Seite [Prüftisch-Protokoll](../../en/testing/bench-test-protocol.md).

## 1. Das ESP32-S3-Board an USB {#1-the-esp32-s3-board-on-usb}

Flashen Sie `listen_wifi` (oder `listen`) wie auf der Seite [Firmware flashen](flash.md)
beschrieben und öffnen Sie den Monitor. Geben Sie dann Folgendes ein (Ihre Eingabe wird nicht
angezeigt; schließen Sie jeden Befehl mit Enter ab):

| Befehl | Was Sie sehen sollten |
|---|---|
| `ver` | Version und Build-Zeitpunkt |
| `stat` | `[stat] mode=alongside the box can=ok audio=ok radio=ok` und die Zähler; ohne 12 V steht bei der Versorgung `no 12V` |
| `help` | die Befehlsliste |
| `cantx` | `[cantx] built=0: no CAN transmit in this build (CAN listen only)` |

Die LED auf dem ESP32-S3-Board zeigt den Zustand an: blau beim Start, aus bei ruhigem Bus, blau,
solange Frames ankommen, grün, solange Frames ankommen und die App ESPCanBox (oder das Panel) mit
dem Gerät kommuniziert, gedimmt grün, wenn nur die App kommuniziert, gelb, solange das Gerät
piept, rot, wenn beim Start ein Treiber ausgefallen ist (die Ausgänge bleiben aus) oder der
CAN-Controller nicht läuft.

Sie können einen CAN-Frame in die Konsole einfügen, zum Beispiel `0E1#B0F000FCFC1EC200`. Das Gerät
behandelt ihn so, als käme er vom Auto; so können Sie das Dekodieren ohne Auto ausprobieren.
Erwartet: Die Zeile `[park]` im nächsten `stat` ändert sich.

## 2. Die Trägerplatine an 12 V, ohne Module {#2-the-carrier-board-on-12-v-without-modules}

Die Trägerplatine ist die Platine, die das ESP32-S3-Board mit dem Auto verbindet. Prüfen Sie sie
zuerst unbestückt: ohne ESP32-S3-Board und ohne Module in den Steckplätzen.

> [!WARNING]
> **Mit Strombegrenzung arbeiten**
>
> Versorgen Sie die Trägerplatine aus einem Labornetzteil, dessen Strombegrenzung auf etwa
> 100 mA eingestellt ist. Geht das Netzteil in die Strombegrenzung, schalten Sie sofort ab und
> suchen den Kurzschluss.

1. Spannungslos, mit dem Multimeter: kein Kurzschluss zwischen +12 V und Masse, +5 V und Masse,
   +3,3 V und Masse. Zwischen CANH und CANL sollten Sie einige zehn kΩ messen, nicht etwa 120 Ω.
2. 12 V an den Versorgungseingang anlegen (beim Prototyp v1: Klemme J5, `+12V` und `GND`). Auf der
   5-V-Schiene sollten Sie etwa 4,6-4,8 V messen (Ausgang des 5-V-Wandlers hinter einer Diode).
3. Abschalten, das ESP32-S3-Board einstecken, einschalten. Jetzt liegen an den 3,3-V-Pins 3,3 V,
   und die Stromaufnahme beträgt einige zehn mA.

Die vollständige Prüfliste mit den Pins der Steckplätze steht auf der Prototyp-Seite:
[Prototyp-Platine](../../en/hardware/prototype-pcb.md).

## 3. Mit den Modulen {#3-with-the-modules}

1. Abschalten. Stecken Sie das CAN-Modul (Schalter für den Abschlusswiderstand auf OFF) und das
   Verstärkermodul mit seinem Lautsprecher ein.
2. Einschalten und USB anschließen. Geben Sie `stat` ein. Erwartet: `can=ok audio=ok radio=ok` und
   eine Versorgungsspannung statt `no 12V`. (Nur an USB, ohne 12 V, zeigte der Prototyp ebenfalls
   `can=ok audio=ok radio=ok`; gemessen: ESP32-S3 + CAN-Modul + Verstärker.)
3. Geben Sie `test` ein. Erwartet: 1,5 s Testpiepen aus dem Lautsprecher.
4. Mit `vol 30` ändern Sie die Lautstärke. Die Firmware begrenzt sie auf 80 %, um einen kleinen
   Lautsprecher zu schonen. Ein Wert unter 15 % gilt nur bis zum nächsten Neustart.

## 4. Die 12-V-Ausgänge (nur Decoder-Builds) {#4-the-12-v-outputs-decoder-builds-only}

> [!WARNING]
> **Nicht bei angeschlossener CAN-Box**
>
> Flashen Sie `decoder` oder `decoder_wifi` auf dem Prüftisch oder, im Auto, nur bei
> abgesteckter CAN-Box. Die Ausgänge des Geräts und der Box dürfen nie dieselbe Leitung treiben.

Die Ausgänge ACC, ILL und REV schalten nur im Decoder-Modus und folgen dem Zustand des Autos: ACC
den Zündungs-Frames, ILL dem Licht-Bit, REV dem Rückwärtsgang-Bit. Ohne CAN-Verkehr bleiben sie
aus. Einen Prüftisch-Bericht von einem Nachbauer gibt es für diese Ausgänge noch nicht
(**unbestätigt**, unverified); prüfen Sie sie mit einem Multimeter und einer kleinen Last, bevor
das Radio angeschlossen wird.

## 5. Das Web-Panel (Builds mit WLAN) {#5-the-web-panel-builds-with-wi-fi}

Mit `listen_wifi` auf der Platine melden Sie sich wie unter [Erster Start](first-boot.md)
beschrieben an. Dann:

1. Das Panel öffnet sich und zeigt die **Übersicht**.
2. Geben Sie im Reiter **Konsole** `stat` ein. Erwartet: dieselbe Antwort wie über USB.

Update und Rückkehr zur vorherigen Version (Rollback) über WLAN sind die Schritte 7.1-7.7 im
[Prüftisch-Protokoll](../../en/testing/bench-test-protocol.md).

<details class="note" markdown="1">
<summary>Prüfungen des Panels für Entwickler</summary>

Prüfen Sie Folgendes anhand der Werte im Panel oder der Ausgabe von `stat` in der Konsole:

1. Während das WLAN startet und stoppt, wird die Hauptschleife nicht langsamer
   („Durchläufe / s“ und „Längster WLAN-Schritt“ im Reiter System).
2. Ein Firmware-Update über das Panel funktioniert, ebenso das Zurücksetzen auf das vorherige
   Programm. Eine falsche Datei wird abgelehnt.
3. Mit einer CAN-Quelle auf dem Prüftisch: Während eines Updates bleiben die Zähler für verlorene
   CAN-Frames auf null, und die Zähler der Radioverbindung zeigen keine verlorenen Frames,
   während ein Browser das Panel geöffnet hält.
4. Ein WLAN-Scanner auf Ihrem Handy zeigt über mehrere Starts hinweg nie ein offenes Netz
   namens `ESP_...`.
5. Tiefschlaf und Stromaufnahme im Schlaf, nachdem das WLAN an war: Messen Sie beides. An der
   Hardware wurde das noch nicht gemessen.

Die Schritte 1 und 2 oben sowie die Punkte 1, 2 und 4 wurden am Prototyp an USB geprüft, ohne CAN
und Radio (gemessen: Prüftisch-Test eines früheren Builds dieser Firmware). Die Punkte 3 und 5
brauchen CAN-Verkehr oder 12 V und sind noch offen, ebenso die Frage, wie lange das Radio ohne
ACC bleibt, während das Gerät nach einem Update neu startet.

</details>

[![Kein CAN-Verkehr (auf dem Prüftisch, Versorgung über USB): Bei jedem Fahrzeugwert steht „kein Frame“, der Bus-Punkt ist bernsteinfarben](../../assets/screenshots/panel-dashboard-bus-silent.png)](../../assets/screenshots/panel-dashboard-bus-silent.png)

## 6. Vor dem Auto {#6-before-the-car}

- Die Schutzdiode gegen Überspannungsspitzen (`D2` beim Prototyp v1) ist bestückt, und der
  Eingangskondensator hat eine Spannungsfestigkeit von mindestens 35 V.
- Nirgends ein 120-Ω-Abschlusswiderstand: Der Terminator-Schalter des CAN-Moduls steht auf OFF.
- `JP1` beim Prototyp v1 ist offen (Hardware nur zum Mithören), es sei denn, Sie bauen bewusst
  die Sende-Firmware.
- Sie kennen die Pinbelegung Ihres Autos.

## Weiter {#next}

[Einbau-Checkliste](../../en/install-in-car/checklist.md) für das Referenzauto oder
[Ihren CAN-Bus finden](../make-it-yours/find-your-bus.md) für ein anderes Auto.
