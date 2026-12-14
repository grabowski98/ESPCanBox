# Erster Start

> [!NOTE]
> **Maschinell übersetzt, noch nicht geprüft**
>
> Diese Seite wurde automatisch übersetzt. Maßgeblich ist die englische Seite. Fehler in der
> Übersetzung können Sie hier melden: [Übersetzungen](../../en/contributing/translations.md#send-your-work).

Auf dieser Seite lesen Sie das Gerätepasswort aus und öffnen das Web-Panel auf dem Handy oder
Laptop.

Das betrifft die Builds mit Netzwerk (`listen_wifi`, `decoder_wifi`, `decoder_tx_wifi`,
`listen_generic_wifi`). Sie spannen ein eigenes WLAN mit Web-Panel auf. Die Builds ohne Netzwerk
(`listen`, `decoder`) enthalten überhaupt keinen WLAN-Code; bei ihnen gibt es nur die USB-Konsole.

Noch keine Platine? Dann weiter mit [Panel ohne Platine ausprobieren](#try-the-panel-without-a-board).

## 1. Build mit Netzwerk flashen {#1-flash-a-build-with-network}

Wenn Sie `listen_wifi` wie auf der Seite [Firmware flashen](flash.md) beschrieben geflasht haben
(als fertiges Image oder als eigenen Build), machen Sie mit Schritt 2 weiter.
Andernfalls führen Sie im Terminal, das im Ordner `firmware` geöffnet ist (wie auf jener Seite),
Folgendes aus:

```text
uvx platformio run -e listen_wifi -t upload
uvx platformio device monitor
```

Lassen Sie die Platine am Computer angeschlossen. Solange ein Computer per USB verbunden ist,
bleibt das WLAN des Geräts eingeschaltet, auch ohne CAN-Verkehr.

## 2. Passwort an der USB-Konsole ablesen {#2-read-the-password-from-the-usb-console}

Beim allerersten Start erzeugt das Gerät ein zufälliges Passwort aus 12 Zeichen und speichert es.
Die Konsole meldet:

```text
[wifi] device password generated; the command wifi showpass shows it
```

Gut möglich, dass Sie diese Zeile nicht sehen: Sie erscheint beim Start, oft bevor der Monitor
verbunden ist. Das macht nichts. Im Monitor (Ihre Eingabe wird nicht angezeigt; schließen Sie
jeden Befehl mit Enter ab):

1. Geben Sie `wifi` ein. Notieren Sie sich den Netzwerknamen aus der Ausgabe.
2. Geben Sie `wifi showpass` ein. Das Passwort steht in der Zeile `[wifi] password: <12 Zeichen>`.

Das Passwort ist zugleich der **WLAN-Schlüssel** des Gerätenetzes und das **Panel-Passwort**. Es
wird nur auf der USB-Konsole ausgegeben, nie im Panel. Haben Sie es vergessen, zeigt
`wifi showpass` es über USB jederzeit wieder an.

> [!WARNING]
> **Passwort nicht in geteilten Logs**
>
> Die Zeile, die `wifi showpass` ausgibt, enthält das Passwort. Kopieren Sie sie nicht in einen
> Fehlerbericht, einen Forenbeitrag oder eine Aufzeichnung, die Sie weitergeben.

Weitere Befehle bei Bedarf:

| Befehl | Was er anzeigt oder tut |
|---|---|
| `wifi` | Zustand des Netzwerks: Name, die Adresse `http://10.50.8.1`, den `.local`-Namen, verbundene Geräte, Heimnetz |
| `wifi showpass` | das Gerätepasswort |
| `wifi pass <new password>` | setzt ein eigenes Passwort: 10 bis 63 druckbare Zeichen, keine Leerzeichen |
| `wifi newpass` | erzeugt ein neues Zufallspasswort; das alte gilt danach auf keinem Gerät mehr |

Alle `wifi`-Befehle funktionieren nur auf der USB-Konsole; das Panel weist sie ab.

## 3. Mit dem Gerätenetz verbinden {#3-connect-to-the-device-network}

1. Öffnen Sie auf dem Handy oder Laptop die WLAN-Liste. Der Netzwerkname besteht aus dem
   Projektnamen, einem `-` und vier Hex-Ziffern aus der MAC-Adresse des Chips
   (`<project name>-XXXX`). Den genauen Namen gibt der Befehl `wifi` aus.
2. Verbinden Sie sich mit dem Passwort aus Schritt 2. Es ist ein WPA2-Netz.
3. Fragt das Handy, ob es mit einem Netz ohne Internetzugang verbunden bleiben soll, entscheiden Sie
   sich dafür, verbunden zu bleiben.

Es können höchstens vier Geräte gleichzeitig verbunden sein (zum Beispiel das Radio, Ihr Handy
und ein Laptop).

> [!NOTE]
> **VPN und mobile Daten**
>
> Ein VPN auf dem Laptop oder Handy kann Anfragen an `10.50.8.1` am WLAN vorbei umleiten.
> Schalten Sie das VPN aus, solange Sie das Panel benutzen. Öffnet sich das Panel auf dem Handy
> nicht, schalten Sie auch die mobilen Daten kurz ab.

## 4. Panel öffnen {#4-open-the-panel}

1. Rufen Sie `http://10.50.8.1` im Browser auf. Auf Systemen mit mDNS-Unterstützung funktioniert
   auch der `.local`-Name, den `wifi` ausgibt.
2. Melden Sie sich mit dem Gerätepasswort an. Setzen Sie das Häkchen bei **Auf diesem Gerät
   merken** nur auf Ihrem eigenen Handy oder Laptop: Dann öffnet sich das Panel in einem neuen Tab
   ohne erneute Passwortabfrage.

Das Panel läuft über einfaches `http://`, nicht über `https://`. Wechselt Ihr Browser von selbst
auf `https://`, geben Sie die Adresse ausdrücklich mit `http://` davor ein.

Erwartet: Das Panel zeigt fünf Reiter: **Übersicht** (englisch: Dashboard), **CAN**, **Radio**,
**Konsole** und **System**.

[![Übersicht im Web-Panel (Mock-Gerät, dunkles Design)](../../assets/screenshots/panel-dashboard.png)](../../assets/screenshots/panel-dashboard.png)

[![Anmeldeseite mit Sprachauswahl](../../assets/screenshots/panel-login.png)](../../assets/screenshots/panel-login.png)

## 5. Sprache wählen {#5-choose-the-language}

Die Sprachauswahl finden Sie auf der Anmeldeseite und im Reiter **System**. Das Panel startet auf
Englisch. Ihre Auswahl wird im Gerät gespeichert; ein anderes Handy öffnet das Panel also in
derselben Sprache, auch schon die Anmeldeseite. In der Panel-Seite selbst steckt nur Englisch;
eine andere Sprache wird erst bei der Auswahl vom Gerät nachgeladen, bis dahin zeigt das Panel
Englisch.

Verfügbar sind Englisch, Polnisch, Deutsch, Spanisch, Russisch und Ukrainisch. Deutsch,
Spanisch, Russisch und Ukrainisch sind maschinell übersetzt; der Reiter System weist darauf hin,
solange die Prüfung aussteht. Konsolenzeilen, Frame-IDs und das Format `can0 ID#DATA` werden nie
übersetzt.

## Wann das WLAN an ist {#when-wi-fi-is-on}

Auf dem Schreibtisch lassen Sie die Platine am besten am Computer angeschlossen: Dann bleibt das
WLAN durchgehend an. An einem USB-Ladegerät oder einer Powerbank schaltet sich das WLAN 60 s nach
dem Start ab, wenn kein CAN-Verkehr anliegt und Sie das Panel nicht benutzen.

Im Auto hängt das Gerät an Dauerplus (12 V) und lässt das WLAN deshalb nicht ständig laufen. Das
WLAN ist an:

- solange auf dem CAN-Bus Verkehr ist oder das Radio ACC hat;
- solange ein Computer per USB angeschlossen ist;
- noch kurz, nachdem der Bus verstummt ist, wenn das Panel gerade benutzt wird: bis zu 60 s nach
  der letzten Anfrage eines angemeldeten Clients und insgesamt höchstens 10 Minuten, und nur, wenn
  die Versorgungsspannung hoch genug ist (sofern die Platine sie misst);
- in den ersten 60 s nach einem Start bei ruhigem Bus, damit Sie Zeit zum Verbinden haben.

`wifi off` schaltet das Netzwerk ab, und es bleibt auch nach einem Neustart aus; `wifi on`
schaltet es wieder ein.

[![Keine Verbindung zum Gerät](../../assets/screenshots/panel-offline.png)](../../assets/screenshots/panel-offline.png)

## Optional: Ihr Heimnetz {#optional-your-home-network}

Das Gerät kann sich zusätzlich mit Ihrem WLAN zu Hause verbinden, sodass Sie das Panel auch aus
dem Heimnetz öffnen können:

```text
wifi sta <network name>|<password>
```

Das erste `|` trennt den Namen vom Passwort; das Passwort ist Pflicht (8 bis 63 Zeichen oder
64 Hex-Ziffern als fertiger WPA2-Schlüssel). `wifi sta off` löscht das gespeicherte Netz. Das
Gerät versucht alle 30 s, sich zu verbinden (alle 5 Minuten, solange jemand mit seinem eigenen
Netz verbunden ist), und nie, während der Motor läuft.

Aus dem Heimnetz ist das Panel standardmäßig **schreibgeschützt**. `wifi lan on` erlaubt
Änderungen auch aus dem Heimnetz; `wifi lan off` sperrt sie wieder. Den CAN-Sende-Build scharf
schalten können Sie aus dem Heimnetz nie, sondern nur über das eigene Netz des Geräts oder per USB.

## Panel ohne Platine ausprobieren {#try-the-panel-without-a-board}

`firmware/tools/mock_device.py` simuliert das Gerät (Mock): Das Skript spielt eine
CAN-Aufzeichnung ab und beantwortet dieselben HTTP-Anfragen wie die Firmware, mit derselben
Panel-Seite. Sie brauchen dafür nur Python 3.

Führen Sie im Terminal, das im Ordner `firmware` geöffnet ist, Folgendes aus (unter Linux und
macOS `python3` statt `python`):

```text
python -I tools/mock_device.py test_data/captures/can_20261111_191045.log
```

Das Skript gibt die Adresse und ein zufälliges Mock-Passwort aus:

```text
Device mock: http://127.0.0.1:8080/  (frames in the capture: ..., VIN masked)
mock password: ...
```

1. Öffnen Sie `http://127.0.0.1:8080/`. Erwartet: die Anmeldeseite.
2. Melden Sie sich mit dem Mock-Passwort an. Erwartet: die Übersicht mit Verkehr aus der
   Aufzeichnung.
3. Lassen Sie das Terminalfenster offen, solange Sie das Panel benutzen. Den Mock beenden Sie mit
   Strg+C.

Nehmen Sie eine Aufzeichnung, in der von Anfang an Verkehr ist, etwa `can_20261111_191045.log`;
beginnt eine Aufzeichnung mit ruhigem Bus, zeigt das Panel in dieser Zeit keinen Verkehr.

Nützliche Optionen:

| Option | Wirkung |
|---|---|
| `--password <text>` | eigenes Mock-Passwort (10 bis 63 Zeichen) |
| `--port 8081` | anderer Port |
| `--mode decoder` | verhält sich wie ein Decoder-Build |
| `--lan` | verhält sich, als wären Sie im Heimnetz (schreibgeschützt, Anmeldesperre) |
| `--lan --lan-admin` | wie nach `wifi lan on` |
| `--speed 2` | doppelt so schnell abspielen |
| `--no-loop` | Aufzeichnung nicht in Schleife wiederholen |

Der Mock vereinfacht einiges (zum Beispiel den Summer und das Dekodieren der Tasten); die Liste
steht am Anfang des Skripts.

## Weiter {#next}

[Prüftisch-Test](bench-test.md): die Platine prüfen, bevor sie ins Auto kommt.
