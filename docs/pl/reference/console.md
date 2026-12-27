# Konsola USB

> [!NOTE]
> **Tłumaczenie maszynowe, wymaga sprawdzenia**
>
> Tę stronę przetłumaczono automatycznie. Wiążący jest tekst angielski. Jak zgłosić poprawkę:
> [Tłumaczenia](../contributing/translations.md#send-your-work).

Ta strona mówi, jak podłączyć się do konsoli tekstowej urządzenia i co w niej wpisywać.
Najczęściej potrzebne polecenia to `stat` (stan urządzenia), `vol N` (głośność pikania) i `test`
(próbne piknięcie). Panel WWW ma kopię tej samej konsoli (zakładka Konsola); część poleceń działa
tylko przez USB, zobacz [Skąd może przyjść polecenie](#where-a-command-may-come-from).

## Połączenie z konsolą {#connect-to-the-console}

Potrzebujesz uv i kodu repozytorium, zobacz [Wgraj program](../quick-start/flash.md).

1. Podłącz urządzenie do komputera kablem USB. Użyj natywnego portu USB modułu ESP32-S3: na
   płytkach z dwoma gniazdami często ma opis `USB`, a nie `UART`.
2. Otwórz terminal w głównym katalogu repozytorium (w Windows: PowerShell albo Git Bash).
3. Uruchom monitor. Prędkość, 115200 bodów, pochodzi z `platformio.ini`:

    ```bash
    uvx platformio device monitor -d firmware
    ```

4. Naciśnij Enter, wpisz `ver` i naciśnij Enter. Oczekiwane: linia zaczynająca się od `[ver]`, na
   przykład `[ver] <product> 2.0.0 listen, built Nov 18 2026 01:33:28 tx=none net=yes env=listen`.
5. Zamknij monitor klawiszami Ctrl+C.

Jeśli monitor nie może otworzyć portu, używa go inny program (drugi monitor, wgrywanie). Zamknij
ten program i spróbuj ponownie. Jeśli nie widać żadnego portu, wypisz porty poleceniem
`uvx platformio device list` i sprawdź kabel.

Urządzenie przyjmuje na końcu linii `\r`, `\n` albo oba. Linia polecenia przez USB może mieć
najwyżej 191 znaków (miejsce na `settings import` z najdłuższą kopią); w programach z panelem
sieciowym 719 znaków (miejsce na linię [`ota data`](#firmware-update-over-usb-ota)). Dłuższą linię
urządzenie pomija w całości i nigdy nie wykonuje jej obciętej: `[con] line longer than 191 characters:
ignored` (719 z panelem). Linia z panelu może mieć najwyżej 127 znaków.

> [!NOTE]
> **Bez komputera, bez czekania**
>
> Urządzenie nie czeka na komputer. Gdy nic nie czyta portu USB, jego tekst po prostu przepada.
> Program nigdy nie zatrzymuje się z powodu konsoli.

## Co urządzenie wypisuje przy starcie {#what-the-device-prints-at-start}

Zaraz po starcie urządzenie wypisuje kilka linii komentarza, na przykład (program bez nadawania na
CAN):

```text
# <project name>. CAN 125 kbit/s LISTEN ONLY. Mode: alongside the box (sends nothing).
# profile: car=psa_aee2010 radio=xp board=proto_v1
# version: <product> 2.0.0, built Nov 18 2026 01:33:28, network=yes, volume=40%
# can=ok audio=ok radio=ok
# start: power on
```

- Pierwsza linia podaje prędkość CAN z profilu auta i tryb pracy
  (`alongside the box (sends nothing)` albo `DECODER (sends to the radio, drives ACC)`).
- Jeden tryb, trzy zapisy: konsola wypisuje `alongside the box`, panel mówi „obok skrzynki”,
  a `ver` wypisuje `listen`. Ta strona nazywa go „obok skrzynki”.
- W programie, który umie nadawać (środowisko `decoder_tx_wifi`), pierwsza linia mówi
  `TRANSMIT 15B: built, armed=0` albo `armed=1` (z `-DCAN_TX_EXPERIMENTAL=1`:
  `TRANSMIT 15B 1A9 (EXPERIMENTAL): built`), a druga linia mówi, czy kontroler CAN pracuje
  w trybie tylko nasłuchu, czy w trybie normalnym. Zobacz [Nadawanie na magistralę CAN](../safety/transmit.md).
- `can=FAIL`, `audio=FAIL` albo `radio=FAIL` oznacza, że sterownik nie wystartował. Urządzenie
  zostaje wtedy w stanie bezpiecznym: wyjścia 12 V wyłączone, nic nie jest wysyłane, czerwona dioda.
  Zobacz [Rozwiązywanie problemów](../troubleshooting/index.md#the-device-reports-fail-at-start).
- Inne możliwe linie: `# settings unavailable (NVS): defaults, changes will not be stored`,
  `# stored key swap table is invalid: the fixed entries apply`,
  `# CAN transmit arming stored by another program: cleared`.

Gdy host USB wraca po co najmniej 1 s nieobecności (laptop budzi się ze snu, kabel podłączony, gdy płytka
pracuje z zasilania auta), urządzenie wypisuje na USB `# USB host back. version: ...` i
`# profile: ...; commands: help`, bo linie startowe przepadły, gdy nikt nie czytał portu.

Części `<project name>` i `<product>` pochodzą z `project.json` i zmienią się, gdy projekt dostanie
ostateczną nazwę.

## Polecenia {#commands}

Nazwy poleceń są angielskie. Część starych nazw nadal działa jako aliasy, zobacz
[Stare nazwy poleceń](#old-command-names).

### Stan i informacje {#state-and-information}

| Polecenie | Co robi |
|---|---|
| `stat` | Tryb, stan sterowników, liczniki CAN, zapłon, ACC, wsteczny, światła, ostatnia ramka czujników parkowania i brama nadawania CAN. Szczegóły niżej. |
| `radio` | Co przyszło z radia przez UART: liczniki ramek, błędy (na końcu pierwszej linii: `bad length` = bajt długości większy niż bufor ramki, `length mismatch` = wadliwa ramka `C5` wysyłana przez niektóre radia, liczona osobno, żeby `bad checksum` i `garbage` pokazywały tylko prawdziwe błędy linii), ostatnia głośność, czas i źródło. |
| `sleeplog` | Dziennik głębokiego snu od ostatniej utraty zasilania: liczba uśpień, wybudzeń przez magistralę i restartów, potem 8 ostatnich uśpień (czas pracy przed snem, długość snu, co obudziło, ile temu) i obecny czas pracy, na przykład `[sleep] #1 awake 300s, then slept 28800s, woke by bus 60s ago`. Przechowywany w pamięci RTC (znika przy utracie zasilania); czasy pochodzą z zegara RTC i mają błąd kilku %. |
| `archive` | Archiwum CAN (firmware 2.5.0 i nowsze, wersje z siecią): bloki w PSRAM, partycja `spiffs` we flash (rozmiar, adres, do ilu bloków mieści kopia), czas ruchu na magistrali w tym przebiegu, wynik ostatniej kopii przed snem (`done`, `FAILED (flash error)`, `stopped (too long), no copy`, `interrupted (the car woke up), no copy`; bloki, czas, najdłuższy krok) i kopia we flash (bloki, firmware, kiedy powstała, jaki czas magistrali obejmuje), na przykład `[archive] copy on flash: 383 blocks, made by <version> at 4213 s of its run (bus 0..4210 s)`. Pobranie kopii: zakładka CAN panelu albo `GET /api/canarchive.log?saved=1`. |
| `archive save` | Biurko i pomiary: robi teraz kopię jak przed snem, jeden sektor flash na przebieg pętli głównej (po kilkadziesiąt ms); wynik pokazuje `archive`. Odmawia, gdy auto potrzebuje urządzenia (wsteczny, czujniki), oraz gdy nie ma archiwum, partycji, nic do skopiowania albo kopia już trwa. Zastępuje poprzednią kopię. |
| `ver` | Produkt, wersja, tryb i czas kompilacji, a na końcu `env=` wariant programu (środowisko PlatformIO, jak `sys.env` w `/api/status`; puste w programach do 2.1.0), na przykład `[ver] <product> 2.0.0 listen, built Nov 18 2026 01:33:28 tx=none net=yes env=listen`. |
| `help` | Lista poleceń w czterech liniach (`Commands, state: ...`, `sound and keys`, `other`, `debug`). Każde nieznane polecenie wypisuje `Unknown command: "..."` i tę samą listę. Przy poleceniu wpisanym przez USB do dziennika panelu trafia tylko `Unknown command on USB`, bez treści: literówka w poleceniu `wifi` mogłaby zawierać hasło. |

`stat` wypisuje linie takie jak te:

```text
[stat] mode=alongside the box can=ok audio=ok radio=ok
[stat] rx=160131 lost=0 errors=0 bus=active volume=40% supply=12.43V (after the diode) min=10.12V overrun=0 dropped=0
[stat] ignition=1 (0x8E) acc=1 reverse=0 lights=1
[park] rear=5 front=4 sound=1 front interval=0x18 zones rear 777 front 537
[stat] can-tx=none sent=0 acked=0 failed=0 refused=0
[stat] switches: dump=0 rxlog=1 keys=1 doorswap=1
```

- `rx` = odebrane ramki, `lost` = ramki zgubione, bo kolejka odbiorcza była pełna, `errors` =
  błędy magistrali widziane przez kontroler CAN, `bus` = `active`, gdy w ostatniej sekundzie
  przyszła ramka.
- `supply` jest tylko na płytce z dzielnikiem napięcia. Urządzenie mierzy je **za** diodą wejściową, więc
  pokazuje ok. 0,8 V (0,7-0,9 V) mniej niż akumulator (spadku na diodzie nie zmierzono dokładnie). Poniżej 6 V
  linia mówi `supply=no 12V (x.xxV)`: zasilasz płytkę tylko z USB. `min` = najniższe zasilanie od
  startu (średnia z 200 ms, próbka co 50 ms), np. spadek przy rozruchu silnika; nie ma go, dopóki płytka
  nie zobaczy 12 V.
- Na samym końcu linii: `overrun` = ramki zgubione w samym kontrolerze CAN (na przykład w czasie zapisu do
  flash), `dropped` = odrzucone ramki 29-bitowe i zdalne. Urządzenie używa tylko 11-bitowych ramek danych:
  magistrala, która niesie same ramki 29-bitowe, daje `rx=0` i rosnące `dropped`. Do 2.5.2 tych pól nie ma.
- `ignition` pokazuje w nawiasie surowy bajt. W aucie wzorcowym `0x80` = wyłączony, `0x88` =
  włączony, `0x8E` = silnik pracuje (zmierzone: nagrania CAN
  w `firmware/test_data/captures/`).
- W programie bez nadawania linia `can-tx` to zawsze `can-tx=none` z zerami.
- Ostatnia linia, `[diag] wakes=3 park-flips-asleep=0 1A9 press=0 release=0 compared=1`, to mały zapis
  przechowywany w pamięci RTC: przetrwa głęboki sen, więc pokazuje, co działo się
  w nocy, bez nikogo przy konsoli, a po zaniku zasilania zaczyna od zera. `wakes` = wybudzenia
  z głębokiego snu, `park-flips-asleep` = wybudzenia, po których stan czujników parkowania (ramka
  `126`) różnił się od stanu sprzed snu, `1A9 press` / `release` = ramki przycisków przekazane do
  kontrolera CAN (tylko w wersji zbudowanej z `-DCAN_TX_EXPERIMENTAL=1`). Gdy po wybudzeniu urządzenie
  wykryje taką różnicę, konsola wypisuje raz
  `[park] sensors state changed while asleep: was ON, now OFF` (albo odwrotnie). `compared` mówi, czy
  to sprawdzenie po ostatnim wybudzeniu już się odbyło: `-` = ten start nie był wybudzeniem, `0` = jeszcze
  nie (potrzeba 3,5 s włączonego zapłonu i dwóch jednakowych ramek `126`, więc `park-flips-asleep=0` nic jeszcze
  nie znaczy), `1` = odbyło się.

`radio` wypisuje między innymi `[radio] dropped without ACC=N no slot for a state frame=N too long to frame=N`.
Pierwszy licznik rośnie podczas normalnej pracy (przyciski i czujniki, gdy radio jest wyłączone).
Drugi i trzeci powinny zostać na 0 (trzeci liczy ramki, których protokół radia nie zmieścił w buforze).

### Dźwięk {#sound}

| Polecenie | Co robi |
|---|---|
| `tone`, `tone HZ`, `tone default` | Ton pikania czujników parkowania i `test`: bez argumentu pokazuje go (`[audio] tone=498Hz (car default)`), `tone 800` zapisuje 800 Hz (300 do 2500, całe Hz), `tone default` wraca do tonu brzęczyka auta (498 Hz, zmierzony). Zapisywany w ustawieniach (flash), nie w kopii ustawień; pomijany przy wstecznym albo aktywnych czujnikach. Inny argument jest odrzucany: `[audio] usage: ...`, ton bez zmian. |
| `vol N` | Głośność pikania, `N` = 0 do 100 procent. Urządzenie ogranicza ją do swojej górnej granicy (80 %, `AUDIO_VOLUME_MAX` w `firmware/src/config.h`). Gdy ogranicza wartość, mówi o tym. Inny argument (`vol abc`) jest odrzucany: `[audio] usage: ...`, głośność bez zmian. |
| `test` | 1,5 s próbnego pikania, bez auta. |

Głośność poniżej 15 % działa tylko do następnego restartu. Po restarcie głośność wynosi co
najmniej 15 % (`AUDIO_VOLUME_MIN_SAVED`). Powód: w trybie dekoder głośnik urządzenia może być
jedynym dźwiękiem czujników parkowania w aucie, więc jedno `vol 0` nie może go wyciszyć na stałe.

### Przyciski i radio {#buttons-and-the-radio}

Te polecenia sprawdzają, co radio robi z kodem przycisku. Wymagają trybu dekoder: w trybie obok
skrzynki urządzenie nic nie wysyła do radia, a odpowiedź kończy się na
`: not sent (listen mode)`.

| Polecenie | Co robi |
|---|---|
| `key CODE` | Wysyła do radia kod przycisku `CODE` (szesnastkowo, na przykład `key A5`) jako „wciśnięty”, a potem „puszczony”. |
| `kd CODE` | Wysyła tylko „wciśnięty”. |
| `ku CODE` | Wysyła tylko „puszczony”. Razem z `kd` sprawdza przyciski, które radio traktuje inaczej, gdy są przytrzymane. |
| `keys` | Włącza albo wyłącza wypisywanie zdarzeń przycisków. Każde wywołanie przełącza: `[key] printing=1`, potem `[key] printing=0`. |
| `map` | Wypisuje tabelę zamiany przycisków: `[key] swap 9F -> 9B` (przycisk auta z kodem `9F` wysyła do radia `9B`). |
| `map FROM TO` | Dodaje zamianę, oba kody szesnastkowo: `map 9B 1F`. `map 9B 9B` ją usuwa. Zapisywane we flash. Najwyżej 16 pozycji (`[key] swap table full`). Błędny zapis (`map 9B 1FF`) jest odrzucany i niczego nie zapisuje. Pusta tabela: `[key] swap table empty`. |
| `map reset` | Powrót do domyślnych zamian profilu auta (w `generic` brak). Zapisywane we flash. |
| `rxlog` | Włącza albo wyłącza wypisywanie ramek od radia (`[radio_rx] ...`). |
| `restart` | Tylko USB. Restartuje urządzenie od razu: nadajnik zamknięty, wyjścia 12 V wyłączone (radio traci ACC), wzmacniacz uśpiony. Odrzucane, gdy auto potrzebuje urządzenia (wsteczny albo aktywne czujniki), gdy radio ma ACC (tylko to omija `restart force`), gdy czeka zapis ustawień i gdy nowy program czeka na potwierdzenie albo trwa wgrywanie lub wycofanie. Nie działa z konsoli panelu ani z linii `api` (`/api/cmd` odpowiada `usb_only`); z panelu: zakładka System, która czeka na zgaszony zapłon. |
| `vcal` | Kalibracja napięcia zasilania: pokazuje przesunięcie, zmierzone napięcie szyny i pokazywaną wartość. Tylko na płytce z dzielnikiem zasilania. |
| `vcal VOLTS` | Kalibruje: wpisz napięcie zmierzone miernikiem na zaciskach akumulatora **teraz**, na przykład `vcal 14.70`. Urządzenie zapisuje różnicę miernik minus własny pomiar (średnia z 16 odczytów), -500..2000 mV; potrzebne 12 V na płytce. Od tej chwili `stat`, `#car` i panel pokazują napięcie akumulatora (`supply=14.70V (calibrated, rail 13.90V)`). Spadek na diodzie zmienia się trochę z prądem, więc stałe przesunięcie to przybliżenie. Nie wchodzi do kopii ustawień (należy do diody tej płytki); polityka zasilania Wi-Fi dalej używa napięcia bez kalibracji. Odrzucane, gdy auto potrzebuje urządzenia (zapis do flash). |
| `vcal reset` | Usuwa kalibrację. |
| `earlyacc` | Stan [ACC od otwarcia auta](#earlyacc): włączone, możliwe z tym profilem, aplikacja je zna, uzbrojone, zamek, aktywne, pozostały czas, progi napięcia. |
| `earlyacc on`, `earlyacc off` | Włącza albo wyłącza. Zapisywane. `on` jest odrzucane, dopóki aplikacja na tablecie nie wyśle `earlyacc app`; bez aplikacji użyj `earlyacc on force`. |
| `earlyacc app` | Wysyła aplikacja na tablecie: zna `pre=1` w linii `#car`. Ważne do restartu urządzenia. |
| `doorswap` | Zamienia lewe i prawe drzwi w ramce dla radia, do następnego restartu. |

Kody i to, co robią w radiu wzorcowym, są na stronach [Protokół XP](xp-protocol.md) i
[API panelu](panel-api.md#10-tables-for-the-panel).

### Język panelu i kopia ustawień {#panel-language-and-settings-backup}

| Polecenie | Co robi |
|---|---|
| `lang` | Pokazuje zapisany język panelu i języki wbudowane w ten obraz: `[lang] panel language=pl (stored in the device); available: de,en,es,pl,ru,uk`. |
| `lang CODE` | Zapisuje język panelu, na przykład `lang pl`. Tylko kod z listy `available`. Zapisywane we flash. |
| `lang default` | Zapomina zapisany język: panel otwiera się po angielsku. |
| `profile` | Pokazuje profil auta, protokół radia i prędkość magistrali tego startu, zapisany wybór i listy tego obrazu: `[profile] now car=psa_aee2010 radio=xp bus=125kbit/s; stored=none`. |
| `profile set CAR RADIO [BITRATE]` | Zapisuje wybór, na przykład `profile set vw_mqb raise` albo `profile set hyundai_kia none 500000`. Nazwy z list polecenia `profile`; działa po restarcie. Odrzucane w wersjach nadających (stała para) i gdy auto potrzebuje urządzenia. Zapisywane we flash. Zobacz [Wybierz swoje auto](../make-it-yours/choose-your-car.md). |
| `profile default` | Zapomina wybór: po restarcie auto i radio z kompilacji. |
| `settings` | Wypisuje kopię ustawień jako jedną linię JSON bez haseł: `[settings] {"v":1,"lang":"pl","vol":40,...}`. |
| `settings import JSON` | Wczytuje dowolny podzbiór pól kopii, na przykład `settings import {"vol":40}`. Urządzenie najpierw sprawdza wszystko; błędne pole niczego nie zmienia. `net` i `lan` nigdy nie są wczytywane. Zapisywane we flash. |

Pola, ograniczenia i przykłady: [Ustawienia](../../en/reference/settings.md#backup-and-restore) (po angielsku).

### Ramki CAN {#can-frames}

| Polecenie | Co robi |
|---|---|
| `dump` | Włącza albo wyłącza zrzut surowych ramek (`# CAN frame dump=1`). Ramki trafiają **tylko na USB**, nie do panelu: przy ok. 218 ramkach na sekundę w aucie wzorcowym (zmierzone) wypchnęłyby z panelu wszystko inne. |
| `ID#DATA` | Ramka wpisana ręcznie, na przykład `0E1#B0F000FCFC1EC200`. Cała linia sniffera `(12.345) can0 0E1#B0F0...` też działa. |

> [!NOTE]
> **Wpisana ramka nigdy nie trafia do auta**
>
> Wpisana ramka trafia tylko do wewnętrznej logiki urządzenia, tak jakby przyszła z auta. Urządzenie
> nigdy nie nadaje jej na magistralę CAN. Używaj jej do sprawdzania dekodowania na stole.
>
> Ramka wpisana w panelu WWW nie liczy się jako ruch na magistrali: nie powstrzymuje urządzenia
> ani jego Wi-Fi przed uśpieniem.

### Ustawienia pojazdu (tylko odczyt) {#vehicle-settings-read-only}

| Polecenie | Co robi |
|---|---|
| `vset` | Wypisuje tabelę ustawień pojazdu: ostatnie ramki `260` i `361`, wiek `260`, maskę, ramkę `260` widzianą przy starcie i bity zmienione od tamtej chwili, potem po jednym wierszu na pozycję ekranu radia (numer komendy radia `80`, nazwa, stan odczytany z `260`, podstawa, maska, wynik logiki ramki `15B`). |

`vset` tylko czyta. Niczego nie nadaje. Co znaczą pozycje, opisuje
[Peugeot 508 SW](vehicles/peugeot-508.md).

### Nadawanie na CAN {#can-transmission}

Te polecenia mają znaczenie tylko w programie zbudowanym w środowisku `decoder_tx_wifi`.
W każdym innym programie odpowiadają `[cantx] built=0: no CAN transmit in this build (CAN listen only)`
albo `[cantx] REFUSED: this program cannot transmit on CAN`.

> [!CAUTION]
> **Nadaje na magistralę auta**
>
> `cantx on` uzbraja program, który umie wysyłać ramki do auta. Przeczytaj
> [Nadawanie na magistralę CAN](../safety/transmit.md), zanim użyjesz któregokolwiek polecenia z tej tabeli.
> Kroki włączania są w [Włącz nadawanie krok po kroku](../safety/transmit.md#switch-transmitting-on-step-by-step).

| Polecenie | Co robi | Skąd wolno |
|---|---|---|
| `cantx` | Stan: zbudowane czy nie, uzbrojone teraz, uzbrojone po restarcie, tryb kontrolera, maska, stan bramy, liczniki, TEC / REC (liczniki błędów nadawania i odbioru), przyczyna blokady. | zewsząd W linii `controller:` `no ack=` liczy KAŻDE nieudane nadanie (alert TWAI `TX_FAILED`), nie tylko brak potwierdzenia: błąd bitu (np. rozpięta zworka nadawania JP2 na płytce v2) też tam trafia; rodzaj błędu nie jest zapisywany. |
| `cantx on` | Zapisuje uzbrojenie. Działa **po restarcie** urządzenia i tylko dla tego konkretnego programu (zapisywany jest napis kompilacji). Wgranie dowolnego innego programu rozbraja. | USB, panel w sieci urządzenia |
| `cantx off` | Rozbraja od razu i zapisuje ten stan. Kontroler wraca do trybu tylko nasłuchu przy następnym starcie. | USB, panel w sieci urządzenia |
| `cantx reset` | Zdejmuje blokadę bramy nadawania po błędzie. Po `transmit error counter` pomaga tylko restart. | tylko USB |
| `vset on NN`, `vset off NN` | Włącza albo wyłącza pozycję `NN` (szesnastkowo) w masce ustawień. Zapisywane we flash. | USB, panel w sieci urządzenia |
| `set NN VV` | To samo co komenda radia `80 NN VV`, do prób bez radia. Te same sprawdzenia, ta sama brama. | tylko USB |

Uwagi:

- `vset on NN` przyjmuje tylko pozycje ze znaną ramką: `01`, `02`, `06`, `07`, `09`, `0F`
  (ramka `15B`) oraz `05`, `0C` (ramka `1A9`). Na inne pozycje odpowiada
  `[vset] item NN cannot be enabled: fixed refusal in the program (no measurement or no frame)`.
- Domyślna wersja wysyła tylko ramkę `15B`, sprawdzaną wyłącznie po ID i długości. Ramka `1A9`
  jest na liście dozwolonych tylko w wersji zbudowanej z `-DCAN_TX_EXPERIMENTAL=1`; w domyślnej
  wersji brama ją odrzuca, nawet gdy pozycja jest w masce. Żadna wersja nic nie wysyła na polecenia
  klimatyzacji z radia (`8A`): te polecenia wypisują tylko linię `[climate]`.
- Pozycja `05` (czujniki parkowania) czyta stan z ramki `126` bajt 1 (`18` = wyłączone, `00` =
  włączone), pozycja `0C` z `227` bajt 3. Przez pierwsze 3,5 s po włączeniu zapłonu urządzenie
  odrzuca obie z `no fresh state frame` i nic nie wysyła (test lampek w `227` trwa 3 s).
- Wersja zbudowana z `-DCAN_TX_EXPERIMENTAL=1 -DCAN_TX_1A9_RELEASE=1` po każdym potwierdzonym
  naciśnięciu `1A9` wysyła jedną ramkę puszczenia `1A9 20 7F FF 00 FF 00 50 00`, gdy skończy się
  przerwa bramy po naciśnięciu (ok. 500 ms później). Wypisuje
  `[vset] 1A9 20 7F FF 00 FF 00 50 00 release sent (acked after N ms, M ms after the press)` albo
  `release not sent (<powód>)`, gdy brama ją odrzuciła (zajętą bramę ponawia najwyżej przez 1 s).
- Urządzenie porzuca polecenie czekające na poprzednie, gdy jego miejsce zajmie polecenie dla innej
  pozycji: `[vset] radio: 80 NN VV <nazwa> = VV: REFUSED (previous send in progress)`.
- Zmiany zapisujące flash (`cantx on`, maska) są pomijane, gdy auto potrzebuje urządzenia (bieg
  wsteczny albo aktywne czujniki parkowania): `[cantx] skipped: the car needs the device ...`.
  Spróbuj ponownie na postoju. `cantx off` zawsze działa od razu.
- Liczby `NN` i `VV` są szesnastkowe, jedna albo dwie cyfry, bez `0x`. Przy złej formie konsola wypisuje
  `[cantx] bad syntax. Commands: cantx | cantx on | cantx off | cantx reset | vset on NN | vset off NN | set NN VV`.

### Wi-Fi (tylko USB) {#wi-fi-usb-only}

Te polecenia istnieją tylko w programach z siecią (`listen_wifi`, `decoder_wifi`,
`decoder_tx_wifi`, `listen_generic_wifi`). Działają **tylko w konsoli USB**: część z nich pokazuje
albo ustawia hasła, a USB oznacza, że ktoś trzyma urządzenie w rękach. Z panelu odpowiedź to
`[wifi] USB console only` (sam panel odrzuca je wcześniej).

| Polecenie | Co robi |
|---|---|
| `wifi` | Stan: nazwa i adres sieci urządzenia, podłączeni klienci, sieć domowa i jej adres, nazwa `.local`. Bez hasła. |
| `wifi showpass` | Wypisuje hasło urządzenia (klucz jego sieci Wi-Fi i hasło logowania do panelu). Wypisywane tylko na USB, nigdy do panelu. |
| `wifi pass NEW` | Ustawia nowe hasło urządzenia: 10 do 63 drukowalnych znaków, bez spacji. Sieć startuje od nowa. |
| `wifi newpass` | Losuje nowe hasło. Stare przestaje działać na wszystkich telefonach i komputerach. Pokaż je poleceniem `wifi showpass`. |
| `wifi sta NAME|PASSWORD` | Zapisuje sieć domową. Urządzenie dzieli linię na **pierwszym** znaku `|`. Hasło jest wymagane, 8 do 63 znaków albo 64 cyfry szesnastkowe: sieci otwarte nie są obsługiwane. |
| `wifi sta off` | Zapomina sieć domową. |
| `wifi lan on`, `wifi lan off` | Zezwala na zmiany z sieci domowej albo je blokuje (domyślnie: zablokowane, panel jest tam tylko do odczytu). Zapisywane. |
| `wifi on`, `wifi off` | Włącza albo wyłącza sieć. Stan przetrwa restart. `wifi on` zeruje też liczniki nieudanych startów i restartów po awarii. |
| `wifi auto` | Sieć jest włączona, ale gaśnie, gdy aplikacja na tablecie działa przez kabel USB. Zapisywane; tryb kończy `wifi on` albo `wifi off`. Opis niżej. |
| `wifi auto open`, `wifi auto close` | Przy `wifi auto`: włącza sieć na 10 minut mimo podłączonej aplikacji; kończy to wcześniej. Bez zapisu. |

Przykład: `wifi sta MyHome|secret-pass-123`. Kreska pionowa `|` jest częścią polecenia: oddziela
nazwę sieci od jej hasła.

> [!WARNING]
> **Nie zostawiaj hasła we wspólnych logach**
>
> Nie zostawiaj linii `[wifi] password:` w logu, który publikujesz albo komuś wysyłasz.

W czasie wgrywania programu `wifi off`, `wifi pass`, `wifi sta` i `wifi newpass` zapisują
ustawienie, ale Wi-Fi zostaje bez zmian do końca wgrywania.

### Wi-Fi wyłączone, gdy aplikacja używa kabla (`wifi auto`) {#wifi-auto}

Dla radia, które pokazuje CarPlay przez Wi-Fi: połączone jednocześnie z siecią urządzenia może gubić obraz i dźwięk.
Zasady (`firmware/lib/core/wifi_auto.h`):

- Wi-Fi gaśnie, gdy aplikacja przez 10 s wysyła `car watch` i odbiera odpowiedzi. Sam kabel, zamknięta aplikacja albo
  terminal jej nie wyłączą.
- Wraca około 30 s po tym, jak aplikacja zamilknie, na przykład po wyjęciu kabla.
- Po starcie urządzenie czeka na aplikację do 20 s, zanim włączy Wi-Fi.
- Zostaje włączone podczas wgrywania przez Wi-Fi, do zatwierdzenia nowego programu i gdy telefon używa panelu (najwyżej
  10 minut).

Jeśli radio po wyjęciu kabla nadal łączy się z tą siecią, każ mu ją zapomnieć w jego ustawieniach Wi-Fi.

## Radio włączone od otwarcia auta (`earlyacc`) {#earlyacc}

Domyślnie wyłączone. Po włączeniu urządzenie podaje radiu ACC już po otwarciu auta, żeby radio i połączenie z telefonem były
gotowe przed zapłonem. Zmienia się tylko wyjście 12 V do radia: na CAN nic nie jest wysyłane. **Jeszcze niesprawdzone w
aucie.** Zasady (`firmware/lib/core/early_acc.h`):

- Zaczyna się tylko wtedy, gdy auto zamknięto przy wyłączonym zapłonie, a potem otwarto: raz na otwarcie. Magistrala, która
  budzi się przy zamkniętym aucie, nic nie uruchamia. Auto zostawione otwarte albo zamknięte od środka przed wyłączeniem
  zapłonu też nie.
- Kończy się, gdy włączysz zapłon (ACC trwa bez przerwy), gdy zamkniesz auto (od razu), po 3 minutach albo gdy akumulator ma
  poniżej 11,8 V przez 5 s. Poniżej 12,0 V w ogóle się nie zaczyna. Na proto_v1 progi są o 0,8 V niższe, bo płytka mierzy za
  diodą. Płytka bez dzielnika napięcia albo bez 12 V nigdy tego nie uruchomi.
- 2,5 s ACC po wyłączeniu zapłonu zostaje bez zmian. Po wczesnym ACC bez zapłonu urządzenie zasypia 30 s później, jak zwykle.
- Potrzebny jest tryb dekodera i profil auta, który zna centralny zamek (`psa_aee2010`: ramka `2AD`).

Aplikacja na tablecie musi znać pole `pre` linii `#car`: aplikacja, która go nie zna, wzięłaby to ACC za zapłon. Zgłasza to
poleceniem `earlyacc app` tuż przed `earlyacc on`, które bez tego jest odrzucane. Potrzebne tylko do włączenia opcji.

## Aktualizacja programu przez USB (`ota`) {#firmware-update-over-usb-ota}

Tylko przez USB i tylko w programach z panelem sieciowym (środowiska `*_wifi`); bez niego każda
linia `ota` dostaje odpowiedź `#ota err unsupported`. To ta sama aktualizacja co `POST /api/ota`
w [API panelu](panel-api.md#6-firmware-update), przesyłana w liniach konsoli: dla narzędzia albo
aplikacji, która ma dostęp do urządzenia tylko przez kabel USB (na przykład aplikacja na tablecie,
która przekazuje zdalny panel). Konsola panelu (`/api/cmd`, także linia `api`) odrzuca linie `ota`
(`usb_only`).

Plik jest ten sam co przez Wi-Fi: `.pio/build/<environment>/firmware.bin`, nie obraz scalony.

### Linie i odpowiedzi {#lines-and-replies}

| Linia od komputera | Odpowiedź | Znaczenie |
|---|---|---|
| `ota begin SIZE SHA256` | `#ota ok begin 512` | sesja otwarta; liczba to największy kawałek w bajtach na jedną linię `ota data`. `SIZE` w bajtach (dziesiętnie), `SHA256` = 64 cyfry szesnastkowe skrótu całego pliku |
| `ota data OFFSET BASE64` | `#ota ok NEXT` | kawałek przyjęty, `NEXT` = przesunięcie następnego kawałka. 1..512 bajtów, zwykły base64 z dopełnieniem `=` |
| `ota end` | `#ota ok end SIZE VERSION` | plik kompletny i sprawdzony, przy następnym restarcie urządzenie startuje z nowego programu |
| `ota abort` | `#ota ok abort` | sesja zamknięta, nic nie przełączono (także gdy sesji nie było) |
| `ota status` | `#ota status STATE NEXT SIZE LAST` | `STATE` = `idle`, `receiving` albo `restart` (plik przyjęty, czeka na restart); `LAST` = `none`, `ok` albo powód ostatniego błędu |

Poza nimi są dwa rodzaje odpowiedzi:

- `#ota retry offset NEXT` i `#ota retry data NEXT`: linia nie została przyjęta, **sesja trwa**.
  Wyślij ponownie od `NEXT`. `offset`: linia nie zaczynała się od `NEXT` (zgubiona linia) albo
  `ota end` przyszło przed wszystkimi bajtami. `data`: linii nie dało się odczytać (zły base64,
  więcej niż 512 bajtów, brak danych, linia dłuższa niż bufor USB).
- `#ota err REASON`: po `ota data` albo `ota end` **sesja się skończyła**, a urządzenie porzuca
  częściowo zapisane miejsce na program; zacznij od nowa od `ota begin`. Po `ota begin` oznacza, że
  sesja nie powstała (sesja, która już trwa, zostaje bez zmian).

| Powód | Kiedy |
|---|---|
| `usage` | linia w złej postaci |
| `unsupported` | program bez panelu sieciowego: brak aktualizacji przez USB |
| `busy` | inna aktualizacja (USB albo Wi-Fi), cofnięcie programu albo restart blokuje aktualizację; albo sesja USB już trwa (najpierw `ota abort`) |
| `restart_pending` | restart jest już zaplanowany (także po udanym `ota end`) |
| `ota_pending` | działający program właśnie wgrano i czeka na potwierdzenie (około 20 s od startu) |
| `not_ready` | moduł sieci nie wystartował przy tym uruchomieniu (restart i potwierdzenie go potrzebują) |
| `car_busy` | bieg wsteczny albo aktywne czujniki parkowania, na starcie albo w dowolnej chwili sesji |
| `not_parked` | auto jedzie, na starcie albo w czasie sesji (od 2.10.0). Nieznana prędkość nie daje odmowy |
| `saves_pending` | czeka jeszcze zapis ustawień do pamięci flash (spróbuj za chwilę) |
| `bad_image` | mniej niż 64 KB, nie jest to obraz aplikacji ESP32-S3 albo odrzuciło go końcowe sprawdzenie obrazu |
| `too_large` | większy niż wolne miejsce na program |
| `size` | więcej bajtów, niż zapowiedziano w `ota begin` |
| `sha256` | skrót SHA-256 odebranych bajtów różni się od podanego w `ota begin` |
| `wrong_product` | brak znacznika urządzenia w pliku albo znacznik innego produktu |
| `no_net` | program bez panelu sieciowego (po nim aktualizacja bez kabla byłaby niemożliwa) |
| `mode_change` | inny tryb pracy (`listen` / `decoder`) albo inna zdolność nadawania na CAN niż w działającym programie, albo (od 2.10.0) inny zestaw nadawanych ramek |
| `wrong_board` | program dla innej płytki (od 2.10.0) |
| `flash` | błąd pamięci flash |
| `timeout` | 30 s bez żadnej linii `ota` |
| `idle` | `ota data` albo `ota end` bez sesji |

Przez Wi-Fi zmianę trybu, inne nadawane ramki, inną płytkę i program bez panelu można dopuścić osobną zgodą
(`mode=1`, `board=1`, `force=1`).
Przez USB nie: użyj panelu w sieci urządzenia albo wgraj kablem przez esptool.

### Zasady dla programu wysyłającego {#rules-for-the-sending-program}

1. Poczekaj, aż urządzenie odpowie na `ver` (linia zaczynająca się od `[ver]`). Pomijaj każdą
   linię, która nie zaczyna się od `#ota`: urządzenie dalej wypisuje swoje zwykłe linie
   (`[ota] firmware upload: start; ...`, `#car`, ramki po `dump`).
2. Wyślij `ota begin SIZE SHA256` i poczekaj na `#ota ok begin N`. Używaj kawałków najwyżej po `N` bajtów.
3. Wysyłaj linie `ota data OFFSET BASE64` od przesunięcia 0, każdą po odpowiedzi na poprzednią.
   Po `#ota ok NEXT` idź dalej od `NEXT`. Po `#ota retry ... NEXT` idź dalej od `NEXT`. Brak
   odpowiedzi w ciągu 2 s: wyślij tę samą linię jeszcze raz (powtórzoną linię urządzenie potwierdza
   `#ota ok NEXT` i nie zapisuje jej drugi raz). Po 5 powtórkach bez odpowiedzi: wyślij
   `ota status`; gdy i na to nie ma odpowiedzi, przerwij.
4. Po ostatnim kawałku wyślij `ota end`. Urządzenie sprawdza rozmiar, SHA-256 i znacznik, potem
   cały obraz (czas niezmierzony: czekaj na odpowiedź do 10 s). Zgubiona odpowiedź: wyślij `ota end`
   jeszcze raz, urządzenie powtórzy `#ota ok end ...`.
5. Po `#ota err REASON` przerwij i pokaż powód. Całe wgrywanie powtarzaj tylko przy `timeout`,
   `car_busy` (gdy auto znów stoi) oraz `busy` / `saves_pending` (po kilku sekundach).
6. W czasie sesji nie zostawiaj linii bez ruchu dłużej niż 30 s (`ota status` podtrzymuje sesję).
7. Po `#ota ok end` urządzenie samo się restartuje, gdy zapłon jest wyłączony i auto go nie
   potrzebuje (ta sama zasada co po aktualizacji przez Wi-Fi; przy włączonym zapłonie czeka). Port
   USB znika na kilka sekund. Po restarcie nowy program czeka na potwierdzenie: `ver` pokazuje nową
   wersję, a po około 20 s normalnej pracy program sam się potwierdza. Jeśli nie (awaria, brak sieci
   przez 60 s mimo włączonego Wi-Fi), urządzenie samo wraca do poprzedniego programu. Panel pokazuje to jako `otaState`
   w `/api/status` i `GET /api/ota/status`; przez kabel czytaj `api <id> GET /api/ota/status`, aż
   `state` = `valid`. Reset w czasie oczekiwania też cofa program: otwieraj port ponownie bez DTR/RTS
   (pyserial: ustaw `dtr` i `rts` na `False` przed `open()`), inaczej samo otwarcie potrafi zresetować płytkę.

Czas: każdy blok flash 4096 bajtów zapisuje się po co ósmej linii 512-bajtowej; plik 1,5 MB to
około 3000 linii. Urządzenie obsługuje jedną linię `ota` na obieg pętli (około 1 ms); szybkość
zależy od czasu odpowiedzi programu wysyłającego (niezmierzone).

### Co urządzenie robi w tym czasie {#what-the-device-does-meanwhile}

To samo co przy aktualizacji przez Wi-Fi: od `ota begin` do końca sesji brama nadawania CAN jest
zamknięta, zgubione ramki `0F6` nie wyłączają zapłonu, ACC ani wstecznego, a urządzenie nie zasypia.
Zapis do flash zatrzymuje odbiór CAN na kilka milisekund; urządzenie wypisuje liczniki CAN na
początku i na końcu (`[ota] firmware upload: start; ...` / `end; ...`). Aktualizacja przez Wi-Fi
i aktualizacja przez USB nigdy nie trwają jednocześnie. Przed przełączeniem urządzenie kasuje
zapisane uzbrojenie nadawania CAN, tak jak przy aktualizacji przez Wi-Fi.

## Skąd może przyjść polecenie {#where-a-command-may-come-from}

| Źródło | Dozwolone |
|---|---|
| konsola USB | wszystko (`ota ...` tylko tutaj) |
| panel WWW, telefon w **sieci urządzenia** | wszystko oprócz `wifi ...`, `ota ...`, `cantx reset` i `set NN VV` |
| panel WWW przez **sieć domową** | nic: każde polecenie z konsoli panelu (także `stat`) dostaje odmowę `ap_only`, dopóki na USB nie wpiszesz `wifi lan on`; potem wszystko jak w sieci urządzenia oprócz `cantx on/off` i `vset on/off NN` |

Gdy włączony jest bieg wsteczny albo działają czujniki parkowania:

- panel odrzuca `test`, `vol N`, `map FROM TO`, `map reset`, `lang CODE` i `settings import`
  (`[www] skipped: the car needs the device (reverse or sensors active), try again when parked`);
- przez USB urządzenie wykonuje `test`, `vol N`, `map FROM TO` i `map reset` od razu, a do flash
  zapisuje je później. Mówi o tym linia `[audio] volume write deferred until reverse is off and the sensors are idle (works now, stored then)`, a potem
  `[audio] deferred volume write 40%: done`. Tak samo dla tabeli przycisków (`[key] ...`);
- przez USB urządzenie odrzuca `lang CODE` i `settings import` (`... try again shortly`).

Powód: zapis do flash zatrzymuje odbiór CAN na kilka milisekund, a próbne pikanie zagłuszyłoby
czujniki.

## Stare nazwy poleceń {#old-command-names}

Polecenia miały kiedyś polskie nazwy. Te nadal działają i robią dokładnie to samo:

| Stara nazwa | Obecna nazwa |
|---|---|
| `ust` | `vset` (także `ust on NN`, `ust off NN`) |
| `wifi haslo` | `wifi showpass` |
| `wifi nowehaslo` | `wifi newpass` |

Test `firmware/test_host/console_alias.cpp` sprawdza alias `ust`.

## Linie dla aplikacji na tablet {#lines-for-the-tablet-app}

Aplikacja na tablet rozmawia z urządzeniem tym samym kablem USB, poleceniami poniżej. Odpowiedzi
zaczynają się od `#` i słowa (zobacz [Format linii](#the-line-format)), idą tylko na USB i nie trafiają
do dziennika panelu. Żadne z tych poleceń nie nadaje na magistralę CAN. Aplikacja czyta te linie,
więc ich format zmienia się tylko zgodnie wstecz (zobacz [Wersje](versioning.md)). Wzorcem jest kod:
`firmware/lib/core/tablet_lines.h` i `firmware/lib/core/api_line.h` (testy na komputerze
`tablet_lines` i `api_line`).

| Polecenie | Co robi |
|---|---|
| `car` | Wypisuje jedną linię `#car` z bieżącym stanem. |
| `car watch` | Wypisuje od razu jedną linię `#car`, potem sama: `#car` po każdej zmianie (sprawdzane co 50 ms, zmiana biegu wstecznego od razu) i co najmniej co 2 s, `#car2` co 1 s, `#steer` na biegu wstecznym, `#key` przy każdym zdarzeniu klawisza auta. Działa do restartu urządzenia. Te same linie, bajt w bajt, idą do strumienia Wi-Fi [`GET /api/watch`](panel-api.md#get-apiwatch). Gdy nikt nie czyta portu (aplikacja zamknięta, tablet nadal podłączony), linie nie czekają w kolejce: po wznowieniu przychodzi bieżąca `#car`, a zdarzenia `#key` z tego czasu nie. |
| `api ID METODA ŚCIEŻKA [TREŚĆ]` | Zapytanie panelu przez kabel; odpowiedź w liniach `#api` (niżej). |

```text
#car ign=1 acc=1 rev=0 ill=0 doors=0 vbat=12.41 temp=6.0 park=- s260=A43497BA554000 pre=0
#car2 t0=00FFFF01040000 t1=11004C005B t2=240FFB003B air=0100000A0A4088 p126=00B000 l227=0000110000 e3E1=0000004000 h2AD=0E00003232 v1E8=- v2A7=- v267=- v0B6=00000000000000D0
#steer -5
#key 9F 1
#key 9F 0
api 8 POST /api/restart x
#api 8 403 1/1 eyJlcnJvciI6InVzYl9mb3JiaWRkZW4ifQ==
```

Pola `#car`:

- `ign`, `acc`, `rev`, `ill`: zapłon, ACC, bieg wsteczny i światła, `0` albo `1`.
- `doors`: otwarte drzwi jako liczba dziesiętna z bitów, tak samo jak `doors` w
  [`GET /api/status`](panel-api.md#get-apistatus): 64 kierowca, 128 pasażer, 16 tył lewe, 32 tył
  prawe, 8 bagażnik. `-1`, dopóki od startu nie przyszła ramka drzwi.
- `vbat`: napięcie zasilania w woltach z 2 miejscami po przecinku, po `vcal` napięcie akumulatora;
  `-` na płytce bez dzielnika napięcia albo bez 12 V (zasilanie z USB).
- `temp`: temperatura na zewnątrz w °C z 1 miejscem po przecinku (ramka `0F6` bajt 7: wartość / 2 - 40);
  `-`, gdy ta ramka jest starsza niż 1 s.
- `park`: sześć stref czujników parkowania `rl,rc,rr,fl,fc,fr` (tył lewa, środek, prawa, przód lewa,
  środek, prawa), każda od 0 (bardzo blisko) do 7 (daleko albo brak przeszkody); `-` bez świeżej
  ramki czujników parkowania.
- `s260`: ostatnia ramka ustawień pojazdu `260` szesnastkowo, bez spacji (wiek nie jest sprawdzany);
  `-`, gdy nigdy nie przyszła.
- `pre`: `1` = radio ma ACC, bo auto zostało otwarte, a zapłonu jeszcze nie było ([`earlyacc`](#earlyacc)), inaczej `0`.
  Wtedy jest `ign=0 acc=1 pre=1`, a po włączeniu zapłonu `ign=1 acc=1 pre=0`. `ign=0 acc=1 pre=0` = 2,5 s po wyłączeniu
  zapłonu. Ostatnie pole, nowe w 2.9.0: starsze urządzenie go nie wysyła.

`#car2` niesie surowe ramki szesnastkowo, bez spacji (najwyżej 8 bajtów); pole ma `-`, gdy jego ramka
nigdy nie przyszła albo jest starsza niż 3 s. `t0`, `t1`, `t2` = `221`, `2A1`, `261` (komputer
pokładowy), `air` = `350` (klimatyzacja), `p126` = `126` (stan czujników z BSI: bajt 1 z ustawionymi
bitami `18` = czujniki parkowania wyłączone, `park` w `#car` ma wtedy `7,7,7,7,7,7`; zmierzone w aucie wzorcowym), `l227` = `227`
(diody przycisków), `e3E1` = `3E1` (Stop and Start), `h2AD` = `2AD` (ogrzewanie tylnej szyby; bit `80` bajtu 1 = auto zamknięte),
`v1E8`, `v2A7`, `v267` = `1E8`, `2A7`, `267` (zapamiętane prędkości), `v0B6` = `0B6` (prędkości, na magistrali
mniej więcej co 50 ms; aplikacja na tablecie odróżnia z niego tylko „stoi” od „jedzie”). `v0B6` jest ostatnim
polem, nowe w 2.5.0: klient czyta pola po nazwie i pomija nieznane, a starszy program po prostu nie ma
`v0B6`. Linia ma najwyżej 263 bajty.

`#steer V` (od 2.8.0) to kąt kierownicy do linii pomocniczych na obrazie kamery cofania. Przychodzi tylko przy
`rev=1`: pierwsza linia zaraz po linii `#car` z `rev=1`, potem po zmianie najwyżej co 100 ms, a bez zmiany co 1 s.
Po zejściu ze wstecznego nic już nie przychodzi, więc klient zapomina kąt przy `rev=0`. `V` to liczba dziesiętna ze
znakiem, w aucie wzorcowym ramka `10B` bajty 1–2 bez przeliczania: skala i to, który znak oznacza lewo, nie są
zweryfikowane. `#steer -` = ramka nigdy nie przyszła, jest starsza niż 500 ms albo profil auta nie ma kąta
kierownicy.

`#key KK S` to jedno zdarzenie klawisza auta: `KK` = kod klawisza szesnastkowo, tak jak przyszedł
z auta, przed zamianą dla radia (`map`); `S` = `1` wciśnięty, `2` przytrzymany, `0` puszczony.

Zapytania i odpowiedzi `api`:

- Zapytanie: `api <id> <GET|POST> <ścieżka> [treść]`. `id` = 1..65535, wraca w odpowiedzi. Treść
  tylko przy `POST`, w formacie formularza jak przez Wi-Fi. Cała linia ma najwyżej 127 znaków.
- Odpowiedź: jedna lub więcej linii `#api <id> <kod> <n>/<razem> <dane>`. `kod` = kod HTTP,
  `dane` = 120 bajtów odpowiedzi HTTP w base64 (160 znaków); części 1..razem trzeba skleić.
  Pusta odpowiedź to `1/1 -`. Treść jest taka sama jak przez Wi-Fi.
- Dozwolone: `GET /api/hello`, `/api/status`, `/api/log`, `/api/frames`, `/api/table`,
  `/api/keymap`, `/api/settings`, `/api/trace.log`, `/api/ota/status`; `POST /api/cmd`,
  `/api/keymap`, `/api/lang`, `/api/settings`, `/api/profile`, `/api/ota/rollback`, a `/api/restart` tylko z treścią
  `from=app` i gdy auto stoi (od 2.10.0, zobacz [API panelu](panel-api.md#post-apirestart)). Nie przez USB: wgrywanie
  programu (służą do tego [linie `ota`](#firmware-update-over-usb-ota)), hasło i Wi-Fi (polecenia `wifi`).
- Bez logowania. USB liczy się jak klient we własnej sieci urządzenia: `POST /api/cmd` przechodzi
  te same sprawdzenia zgody co z panelu w tej sieci.
- Błędy, w kolejności sprawdzania, z treścią `{"error":"<nazwa>"}`: `400 bad_id` (odpowiedź z id 0),
  `413 too_large` (za długa linia), `503 busy` (poprzednia odpowiedź jeszcze się wysyła),
  `400 bad_method`, `400 bad_path`, `400 bad_request` (`GET` z treścią), `411 length_required`
  (`POST` bez treści, poza `ota/rollback`), `403 usb_forbidden` (ścieżki nie ma na liście albo
  `/api/restart` bez treści `from=app`).

## Format linii {#the-line-format}

Ta część jest dla osób, które piszą narzędzia czytające konsolę. Format jest stały
(zobacz [Wersjonowanie](versioning.md)). Konsola wypisuje trzy rodzaje linii:

| Linia | Przykład | Znaczenie |
|---|---|---|
| ramka CAN | `(734.501) can0 0E1#B0F000FCFC1EC200` | surowa ramka, tylko po poleceniu `dump`. Czas w sekundach od startu urządzenia, ID w trzech cyfrach szesnastkowych, dane szesnastkowo |
| komentarz | `# version: ...` | zaczyna się od `#`. Komunikaty startowe, uwagi, błędy bibliotek ESP-IDF (`# idf: ...`) |
| odpowiedź dla programu | `#ota ok 4096` | zaczyna się od `#` i słowa bez spacji: `#ota` (zobacz [Aktualizacja programu przez USB](#firmware-update-over-usb-ota)), `#api`, `#car`, `#car2`, `#steer`, `#key` (aplikacja na tablet). Narzędzie, któremu wystarczą komentarze, może traktować je jak komentarze |
| linia ze znacznikiem | `[stat] rx=160131 lost=0 ...` | zaczyna się od znacznika w nawiasach kwadratowych, który mówi, która część programu się odzywa |

Znaczniki, które możesz spotkać: `[stat]`, `[radio]`, `[ver]`, `[park]`, `[car]`, `[key]`,
`[audio]`, `[vset]`, `[cantx]`, `[climate]`, `[sound]`, `[radio_rx]`, `[can]`, `[wifi]`, `[www]`,
`[ota]`, `[sleep]`, `[diag]`, `[lang]`, `[settings]`, `[con]`.

Po `car watch` urządzenie samo wysyła `#car`, gdy zmieni się pole (sprawdzane co 50 ms), i co 2 s;
zmiana `rev` (bieg wsteczny) idzie od razu, bez czekania na krok 50 ms.
Przez USB każda linia `#car`, `#car2`, `#steer` i `#key` idzie w całości albo wcale: gdy program po drugiej stronie czyta za
wolno i linia się nie mieści, zostaje pominięta (`#car` jest ponawiana przy następnym sprawdzeniu co 50 ms, a za nią idzie bieżąca `#steer`). Gdy
wcześniejszy tekst został ucięty, przed linią jest znak końca linii.

Format nagrania z polecenia `dump` (`(s.mmm) can0 ID#DATA`) jest taki sam jak w nagraniach
w `firmware/test_data/captures/` i w pliku, który pobiera panel.

Każde polecenie i każdą linię na tej stronie porównano z `firmware/src/console_cmds.cpp`,
`firmware/src/net/net.cpp`, `firmware/lib/core/can_tx_arm.cpp` i (dla `ota`) `firmware/lib/core/usb_ota.cpp`
(test `firmware/test_host/usb_ota.cpp`). Jeśli ta strona i kod się różnią,
rację ma kod: otwórz zgłoszenie (issue).

## Zobacz też {#see-also}

- [Przewodnik po panelu WWW](panel-guide.md): zakładka Konsola.
- [API panelu](panel-api.md): `POST /api/cmd` wysyła linię konsoli z panelu.
- [Konfiguracja i piny](config-and-pins.md): środowiska kompilacji.
- Coś nie działa: [Rozwiązywanie problemów](../troubleshooting/index.md).
