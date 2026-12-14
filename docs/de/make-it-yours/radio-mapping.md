# Das Radio zuordnen

> [!NOTE]
> **Maschinelle Übersetzung, Prüfung ausstehend**
>
> Diese Seite wurde maschinell übersetzt und noch von niemandem geprüft. Maßgeblich ist die
> englische Fassung. Übersetzungsfehler melden Sie bitte hier: [Übersetzungen](../../en/contributing/translations.md#send-your-work).

Ihr Fahrzeugprofil legt fest, **welche CAN-Bits zu welcher Taste gehören**. Das Radioprotokoll
legt fest, **welchen Code das Radio für diese Taste bekommt**. Dazwischen steht eine Liste
logischer Tastennamen, `KeyId`. Diese Seite erklärt die drei Teile und zeigt, wie Sie ändern, was
eine Taste im Radio auslöst, mit oder ohne neuen Build.

## Drei Tabellen {#three-tables}

```text
CAN frame ──► car profile ──► logical button ──► radio protocol ──► key code ──► remapping ──► radio
              keys / knobs      KeyId             keyCode()          e.g. 14       map FROM TO
```

| Teil | Datei | Ändert sich mit |
|---|---|---|
| CAN-Bits -> `KeyId` | Ihr Profil, Tabellen `keys` und `knobs` ([Ein Fahrzeugprofil schreiben](write-a-profile.md)) | dem Auto |
| `KeyId` -> Tastencode | das Radioprotokoll, `firmware/lib/radio_xp/protocol_xp.cpp` (`xp::keyCode`) | dem Radioprotokoll |
| Tastencode -> anderer Tastencode | Umbelegungstabelle, zur Laufzeit änderbar, in den Geräteeinstellungen gespeichert | Ihrem Geschmack |

Das Fahrzeugprofil kennt keine Radiocodes, und das Radioprotokoll kennt keine CAN-IDs.
`tools/check_layering.py` prüft das.

## Verfügbare Radioprotokolle {#radio-protocols-available}

| Build-Flag | Protokoll | Was es tut |
|---|---|---|
| `-DRADIO_PROTOCOL=XP` (Standard) | `xp` | das Protokoll, mit dem die CAN-Box von Simple Soft („XP“) mit einem Android-Radio auf FYT-Plattform spricht, UART 38400 8N1. Es werden nur Befehle verwendet, die auf der Leitung tatsächlich beobachtet wurden: [XP-Protokoll](../../en/reference/xp-protocol.md) |
| `-DRADIO_PROTOCOL=NONE` | `none` | kein Radio: Der UART wird nicht gestartet, keine Taste hat einen Code, es wird nie etwas gesendet |
| `-DRADIO_PROTOCOL=CUSTOM` | Ihr eigenes | Ihr eigenes Protokoll in `firmware/lib/radio_<name>`, angegeben mit `RADIO_PROTOCOL_CUSTOM_HEADER` und `RADIO_PROTOCOL_CUSTOM_OBJECT` (Vorlage: `firmware/lib/radio_example`). Am CAN-Bus nur Mithören: Ein Build mit Sendefunktion bricht mit einem Fehler ab |

`listen_generic_wifi` nutzt `none`. Ihr eigenes Profil mit der Umgebung `listen_mycar` nutzt `xp`,
aber im Parallelmodus (neben der Box) wird ohnehin nichts an das Radio gesendet.

> [!NOTE]
> **Ein eigenes Radioprotokoll**
>
> Alles, was für ein bestimmtes Radio spezifisch ist, steckt in einer einzigen `const`-Struktur,
> `RadioProtocol` (`firmware/lib/core/radio_protocol.h`): die UART-Geschwindigkeit, die Rahmung
> eines Frames in Bytes (`encodeFrame`), der Parser für die Bytes vom Radio (`rxParser`), das
> Bestätigungsbyte, der Abstand zwischen Frames, die Frames für Stromzustand, Tasten, Parksensoren,
> Hindernis und Version, die Encoder der Fahrzeugdaten für den Radiobildschirm, das Dekodieren der
> radioeigenen Frames sowie zwei Tabellen: Tasten mit Rastfunktion (`latchKeys`) und Zustands-Frames
> mit Ratenbegrenzung (`rateLimits`). Verwendet Ihr Radio eine einzige Frame-Nummer für
> „Fahrzeugdaten“ mit einer Seite oder einem Untertyp in `DATA[0]`, setzen Sie `stateKeyBytes = 1`,
> damit sich die Seiten in der Sitzung nicht gegenseitig überschreiben. Der gemeinsame Teil
> (`firmware/lib/core/radio_session.h`: Warteschlange, Senden bei Änderung, Wiederholungen, Abstand)
> und der Decoder kennen keine Frame-Nummer irgendeines Protokolls; Ihr Protokoll bekommt auf der
> Radioleitung also seine eigene Rahmung. Der Host-Test `radio_example` prüft das mit der Vorlage
> `firmware/lib/radio_example` (ein erfundenes Radio, das nur von den Host-Tests kompiliert wird).
> Kopieren Sie die Vorlage nach `lib/radio_<name>`, benennen Sie Dateien und Objekt um, ersetzen Sie
> Rahmung und Frames durch die Ihres Radios und bauen Sie mit `-DRADIO_PROTOCOL=CUSTOM`
> (Beispielabschnitt in `firmware/platformio_override.sample.ini`). Befehle vom Radio
> (`decodeCommand`) werden nur gemeldet: Solange das Protokoll nicht `commandsUseVsetNumbers` setzt
> (das tut nur XP), interpretiert der Decoder keine Nummern für Einstellungen, Klima oder Klang und
> gibt `[radio] command ... not supported` aus. Ein `CUSTOM`-Protokoll lässt sich nicht mit
> CAN-Sendefunktion bauen, weil das Ändern von Fahrzeugeinstellungen den XP-Einstellungsnummern
> folgt. Die Standard-Umbelegungen eines Fahrzeugprofils gelten nur mit dem Protokoll, das in dessen
> `keyRemapProtocol` steht (beim Referenzprofil: `xp`). Unabhängig vom Protokoll noch XP-spezifisch
> ist das Web-Panel (Frame-Namen und VIN-Frames des PSA-Profils, die Radioquelle, angezeigt mit den
> XP-Codes für die Quelle, die Einstellungszeile „frame 38“). Ein neues Protokoll muss auf Ihren
> eigenen Messungen an der Radioverbindung beruhen, nicht auf dekompilierten Apps oder
> Box-Firmware.

## Logische Tasten und XP-Codes {#logical-buttons-and-xp-codes}

Die Namen beschreiben die Taste des Referenzautos (Peugeot 508 SW 2015). Wählen Sie für Ihr Auto
den Namen mit der ähnlichsten Bedeutung. Der XP-Code ist der Wert, den das Radio im Tasten-Frame
`20` empfängt (DATA[0] = Code, DATA[1] = 1 gedrückt, 2 gehalten, 0 losgelassen). Das ist ein UART-Frame: Seine
Datenbytes werden ab DATA[0] gezählt, wie auf der Seite [XP-Radioprotokoll](../../en/reference/xp-protocol.md).
CAN-Bytes auf den anderen Seiten werden ab Byte 1 gezählt.

| `KeyId` | Taste im Referenzauto | XP-Code |
|---|---|---|
| `VOLUME_UP` | Lenkrad Lautstärke + | `14` |
| `VOLUME_DOWN` | Lenkrad Lautstärke - | `15` |
| `MUTE` | beide Lautstärketasten zusammen | `16` |
| `PHONE` | Telefontaste am Lenkrad | `30` |
| `LIST` | Lenkrad LIST | `50` |
| `WHEEL_KNOB_PRESS` | Lenkrad-Daumenrad gedrückt | `07` |
| `SOURCE` | SRC | `21` |
| `TRIP` | Bordcomputer-Taste am Wischerhebel | `23` |
| `NAV` | Bedienteil: NAV | `9E` |
| `MEDIA` | Bedienteil: MEDIA | `A0` |
| `SCROLL_LEFT` | Bedienteil: Suchlauf links | `97` |
| `ZOOM_IN` | Bedienteil: Zoom + | `9C` |
| `SCROLL_RIGHT` | Bedienteil: Suchlauf rechts | `98` |
| `TEL` | Bedienteil: TEL | `9F` |
| `SETUP` | Bedienteil: SETUP | `99` |
| `DRIVE` | Bedienteil: DRIVE | `9B` |
| `MOON` | Bedienteil: Bildschirm aus (Mond) | `A4` |
| `ZOOM_OUT` | Bedienteil: Zoom - | `9D` |
| `MIC_MUTE` | Bedienteil: Mikrofon stumm | `A1` |
| `WEB` | Bedienteil: WEB | `A3` |
| `PANEL_EXTRA` | eine Bedienteil-Taste, nicht identifiziert | `22` |
| `PANEL_KNOB_PRESS` | Ein/Aus-Drehknopf des Bedienteils gedrückt | `16` (derselbe Code wie `MUTE`) |
| `NEXT` / `PREV` | Lenkrad-Daumenrad, eine Raste | `17` / `18` |
| `PANEL_KNOB_UP` / `PANEL_KNOB_DOWN` | Drehknopf des Bedienteils, eine Raste rechts / links | `81` / `82` |

Status: **gemessen** (measured). Die Codes sind die, die die CAN-Box von Simple Soft für jede Taste
an das Radio gesendet hat, aufgezeichnet zusammen mit dem CAN-Bus auf gemeinsamer Zeitbasis (Aufzeichnungen
`can_20261111_190817.log` und `can_20261111_191045.log` in `firmware/test_data/captures/`; Herkunft
jeder Konstante in `radios/xp-simple-soft/provenance.md`). Die Taste, die Frame `0A2` sendet
(`SOURCE`), ist in den Notizen zum Referenzauto auf zwei Arten beschrieben („SRC“ und „die Taste
zwischen SRC und LIST“); sie muss im Auto noch einmal geprüft werden.

Hat Ihr Auto eine Taste ohne passenden Namen, lässt sich in `enum class KeyId` in
`firmware/lib/core/vehicle_signals.h` ein neuer Name ergänzen, **ausschließlich am Ende der Liste**,
damit die Nummern der vorhandenen Namen gleich bleiben. Der neue Name braucht außerdem einen Code im
Radioprotokoll, sonst wird er nie gesendet.

## Standard-Umbelegungen kommen aus dem Fahrzeugprofil {#default-remappings-come-from-the-car-profile}

Kurz bevor ein Tasten-Frame an das Radio geht, wendet die Firmware eine kleine Umbelegungstabelle
an (`firmware/lib/radio_xp/xp_keys_custom.h`). Ihre Starteinträge stammen aus dem Fahrzeugprofil
(Felder `keyRemapDefaults` und `keyRemapDefaultCount`, siehe [Ein Fahrzeugprofil schreiben](write-a-profile.md)).
Das Referenzprofil `psa_aee2010` bringt zwei mit, passend zum Referenzauto und seinem Radio:

| Von | Nach | Warum (gemessen: Test des Autors im Auto, ein Radio) |
|---|---|---|
| `9F` (`TEL`) | `9B` | öffnet den Telefonbildschirm; `9F` tat ohne verbundenes Telefon nichts |
| `21` (`SOURCE`) | `1F` | Sprachassistent (Siri in CarPlay) |

Das sind Vorlieben des Besitzers, keine Fakten über den Bus: Ein anderes Auto hat diese Tasten
vielleicht nicht. Die Profile `generic` und `example` haben keine Standardeinträge, ebenso ein aus
der Vorlage kopiertes Profil; jede Taste erreicht das Radio also mit ihrem eigenen Code. Der
Vorlagentest zeigt das: `[key] code=21 state=1` (SRC wird als `21` gesendet).

Für eine Standard-Umbelegung in Ihrem eigenen Profil fügen Sie eine Zeile zu dessen Tabelle
`keyRemapDefaults` hinzu. Um eine zur Laufzeit zu entfernen, verwenden Sie `map 21 21` in der USB-Konsole oder den
Abschnitt zur Tastenumbelegung im Web-Panel.

Die Mondtaste (`A4`) wird unabhängig von der Tabelle behandelt: Sie steht in der Rasttabelle des
XP-Protokolls (`RadioProtocol::latchKeys`). Der erste Druck sendet daher nur „gedrückt“ (das Radio
schaltet seinen Bildschirm dunkel), der zweite nur „losgelassen“, und beim Ausschalten der Zündung
bekommt eine eingerastete Taste ein „losgelassen“. Eine Umbelegung für `A4` hat keine Wirkung. Ein
anderes Protokoll führt eigene Rasttasten oder gar keine.

## Eine Zuordnung ohne neuen Build ändern {#change-a-mapping-without-rebuilding}

Befehle der USB-Konsole ([USB-Konsole](../../en/reference/console.md)):

| Befehl | Was er tut |
|---|---|
| `map` | zeigt die Tabelle an, zum Beispiel `[key] swap 9F -> 9B` |
| `map FROM TO` | Tastencode `FROM` sendet `TO` an das Radio, beide in Hex: `map 9B 1F`. `map 9B 9B` entfernt den Eintrag |
| `map reset` | zurück zu den Standardeinträgen des Fahrzeugprofils (in `generic` keine) |
| `keys` | schaltet die Ausgabe jedes Tastenereignisses ein oder aus (`[key] printing=1` / `0`) |

Die Tabelle fasst höchstens 16 Einträge und wird in den Geräteeinstellungen gespeichert; sie
bleibt also auch nach einem Neustart erhalten. Das Web-Panel bearbeitet dieselbe Tabelle.

`FROM` ist der Code, den das Radioprotokoll der Taste gibt (die dritte Spalte oben), kein CAN-Wert.

## Herausfinden, was ein Code in Ihrem Radio tut {#find-out-what-a-code-does-in-your-radio}

In einem Decoder-Build können Sie von der USB-Konsole aus jeden beliebigen Tastencode an das Radio
senden, ohne dass das Auto beteiligt ist:

| Befehl | Was er sendet |
|---|---|
| `key 1F` | Code `1F` gedrückt, dann losgelassen |
| `kd A4` | nur „gedrückt“ |
| `ku A4` | nur „losgelassen“ |

In einem reinen Mithör-Build antwortet die Konsole `: not sent (listen mode)`, und es wird
nichts gesendet.

Was einige Codes im Radio des Referenzautos bewirkt haben, ausprobiert mit `key` (gemessen: Test des Autors,
ein Radio, CAN-Profil „XP Simple Soft -> Peugeot 508 -> Type 2“):

| Code | Reaktion |
|---|---|
| `08` | Quellenwechsel |
| `1F` | Sprachassistent (Siri in CarPlay) |
| `9A` | Bildschirmhelligkeit |
| `9B` | Telefon |
| `A5` | Bildschirm der Klimaanlage |
| `A6` | zurück |
| `B5` | FM / AM |
| `B9`, `BF` | beide: Senderabstimmung um 0,05 MHz nach unten (zwei Codes mit derselben Notiz; muss noch einmal geprüft werden) |
| `B1`, `91` bis `96` | keine Reaktion |

Ein anderes Radio oder ein anderes CAN-Profil in den Einstellungen des Radios kann anders reagieren.
Probieren Sie jeden Code an Ihrem eigenen Radio aus und notieren Sie, was er bewirkt.

## Was mit Ihrem Profil sonst noch an das Radio geht {#what-else-goes-to-the-radio-with-your-profile}

Mit dem XP-Protokoll und einem anderen Profil als dem Referenzprofil bekommt das Radio nur diese
Frames (gemessen: Host-Test des Vorlagenprofils, `firmware/test_host/expected/example_car.txt`):

| XP-Befehl | Inhalt | Aus Ihrem Profil |
|---|---|---|
| `EA` | Stromzustand (ACC) | `decodeBody` (Zündung) |
| `20` | Taste | `keys`, `knobs` |
| `32` | Parksensorbild | `decodeParking` |
| `3E` | Hindernis-Flag | `decodeParking` |

Die Fahrzeugdaten für den Radiobildschirm stammen aus den optionalen Funktionen Ihres Profils:

- `38` Türen und Einstellungswerte: `decodeDoors`, `decodeSettings`;
- `3C` welche Einstellungszeilen angezeigt werden: `decodeSettings`;
- `33`, `34`, `35` Seiten des Bordcomputers: `decodeTrip`;
- `36` Außentemperatur: `decodeOutsideTemp`;
- `44` Energiesparmodus: `decodeEcoMode`;
- `21` Zustand der Klimaanlage: `decodeClimate`;
- `29` Lenkwinkel: `decodeSteering`.

Ein Frame, dessen Funktion in Ihrem Profil `nullptr` ist, wird nie gesendet. Die XP-Encoder stehen
in `firmware/lib/radio_xp/xp_signals.h`. Das Ändern von Fahrzeugeinstellungen vom Radio aus
(Befehl `80`) funktioniert nur mit dem Referenzprofil.

Weiter: [Portierungs-Checkliste](porting-checklist.md).
