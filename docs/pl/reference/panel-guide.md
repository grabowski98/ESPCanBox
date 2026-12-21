# Przewodnik po panelu WWW

> [!NOTE]
> **Tłumaczenie maszynowe, wymaga sprawdzenia**
>
> Tę stronę przetłumaczono automatycznie. Wiążący jest tekst angielski. Jak zgłosić poprawkę:
> [Tłumaczenia](../contributing/translations.md#send-your-work).

Z tej strony dowiesz się, jak otworzyć panel WWW i do czego służy każda karta i każdy przycisk.
Panel WWW to mała strona internetowa, którą udostępnia samo urządzenie. Otwierasz ją na telefonie,
laptopie albo w przeglądarce radia. Pokazuje, co urządzenie widzi na magistrali CAN i na łączu
z radiem. Pozwala też zmienić kilka ustawień i zaktualizować program przez Wi-Fi.

Panel jest tylko w programach zbudowanych z obsługą sieci (`listen_wifi`, `decoder_wifi`,
`decoder_tx_wifi`, `listen_generic_wifi`). Ta strona opisuje `firmware/web/index.html`
i angielski słownik `firmware/web/i18n/en.json`. Zapytania, z których korzysta każda karta, opisuje
strona [API panelu](panel-api.md).

> [!TIP]
> **Wypróbuj bez płytki**
>
> `firmware/tools/mock_device.py` odtwarza nagranie CAN i serwuje ten sam panel na twoim
> komputerze. W `firmware/` uruchom
> `python -I tools/mock_device.py test_data/synthetic/psa_demo.log` i otwórz
> `http://127.0.0.1:8080/`. Hasło makieta wypisuje przy starcie. Więcej opcji:
> [API panelu, rozdział 9](panel-api.md#9-requirements-for-the-mock-firmwaretoolsmock_devicepy).

Zrzuty ekranu na tej stronie pochodzą z makiety urządzenia odtwarzającej nagranie, nigdy z auta.
Pokazują schemat ciemny. Na polskich zrzutach panel jest po polsku, na pozostałych po angielsku.
Wszystkie ekrany w jednym miejscu: [Przegląd panelu](panel-tour.md).

## Otwieranie panelu {#open-the-panel}

1. Znajdź hasło urządzenia. Podłącz USB i wpisz `wifi showpass` w
   [konsoli](console.md). To hasło jest też kluczem sieci Wi-Fi urządzenia.
2. Połącz telefon albo laptop z siecią urządzenia. Jej nazwa kończy się czterema cyframi
   szesnastkowymi. Dokładną nazwę pokazuje polecenie `wifi` w konsoli:
   `[wifi] device network: <name>, address http://10.50.8.1`.
3. Otwórz `http://10.50.8.1/`. Nazwa `.local`, którą wypisuje `wifi`, też działa, ale nie
   w każdym systemie. Użyj `http`, nie `https`.
4. Wpisz hasło i naciśnij **Zaloguj**. Na tym samym ekranie możesz wybrać język.
   Oczekiwane: karty Pulpitu wypełniają się danymi.

[![Ekran logowania panelu WWW](../../assets/screenshots/pl/panel-login.png)](../../assets/screenshots/pl/panel-login.png)

Panel pamięta hasło tylko w bieżącej karcie przeglądarki: w nowej karcie albo po ponownym
uruchomieniu przeglądarki pyta o nie znowu. Zaznacz **Zapamiętaj na tym urządzeniu** przed
**Zaloguj**, żeby zamiast tego zapamiętała je przeglądarka: wtedy panel otwiera się bez pytania
w każdej karcie, także po ponownym uruchomieniu przeglądarki. Zaznaczaj to tylko na własnym telefonie albo laptopie: hasło zostaje zapisane w tej
przeglądarce do naciśnięcia **Wyloguj** (zakładka System), a panel działa po nieszyfrowanym HTTP.
Gdy zmienisz hasło w panelu, zapisana kopia też się zmieni. Gdy urządzenie odrzuci zapisane hasło (zmienione
gdzie indziej), panel je zapomina i pyta ponownie.

Urządzenie wyłącza Wi-Fi, gdy auto śpi. Wi-Fi działa, gdy:

- auto jest wybudzone (ramki na magistrali albo ACC do radia), albo
- do USB jest podłączony komputer.

Gdy magistrala ucichnie, Wi-Fi zostaje włączone tylko dla zalogowanego klienta, który o coś pytał
w ostatnich 60 s. Trwa to najwyżej 10 minut i tylko dopóki napięcie za diodą wejściową wynosi
co najmniej 11,0 V w proto_v1 (ok. 11,8 V na akumulatorze; płytka v2 mierzy na wejściu i ma próg 11,8 V), o ile płytka je mierzy. Po starcie przy cichej
magistrali pierwsze 60 s liczy się jak takie zapytanie. Więcej zasad:
[API panelu](panel-api.md#post-apirestart). Jeśli panel się nie otwiera, zobacz
[Rozwiązywanie problemów](../troubleshooting/index.md#the-web-panel-does-not-open).

Nazwa sieci i nazwa `.local` pochodzą z `ap_ssid_prefix` i `mdns_host` w `project.json`; zmieniaj
je tam tylko wtedy, gdy zmieniasz nazwę projektu.

> [!WARNING]
> **Sieć domowa jest mniej bezpieczna**
>
> Panel używa zwykłego HTTP. W sieci domowej każde urządzenie, które podsłuchuje ruch, może
> poznać hasło, a to hasło chroni też aktualizacje programu. Z sieci domowej panel jest tylko do
> odczytu, dopóki nie wpiszesz `wifi lan on` przez USB. Zobacz [Model zabezpieczeń](../safety/security.md).

[![Logowanie z zaznaczonym „Zapamiętaj na tym urządzeniu”](../../assets/screenshots/panel-login-remember.png)](../../assets/screenshots/panel-login-remember.png)

[![Logowanie odrzucone: złe hasło](../../assets/screenshots/panel-login-wrong-password.png)](../../assets/screenshots/panel-login-wrong-password.png)

[![Blokada logowania po pięciu złych hasłach z sieci domowej](../../assets/screenshots/panel-login-locked-out.png)](../../assets/screenshots/panel-login-locked-out.png)

## Górny pasek i zakładki {#the-top-bar-and-the-tabs}

- **Kropka** obok nazwy: połączenie z urządzeniem. Gdy połączenie się zerwie, baner pokazuje
  „Brak połączenia z urządzeniem”, a panel ponawia próby.
- **Plakietki:** wersja programu i tryb pracy (`tryb: obok skrzynki` albo `tryb: dekoder`,
  plakietka dekodera jest wyróżniona). „Obok skrzynki” to ten sam tryb, który konsola wypisuje
  jako `alongside the box`, a `ver` jako `listen`.
- **Pasek stanu:** cztery kafle widoczne na każdej zakładce, wypełniane z tego samego odczytu
  stanu co Pulpit (bez dodatkowych zapytań do urządzenia):

  | Kafel | Co mówi | Dokąd prowadzi |
  |---|---|---|
  | **CAN** | „żyje, N/s”, „cisza” albo „błąd” | karta Magistrala CAN |
  | **Radio** | „odpowiada” (ramka od radia w ostatnich 90 s), „milczy”, „nie odezwało się” albo „port: błąd” | zakładka Radio |
  | **Czujniki** | stan czujników parkowania z ramki auta albo „dźwięk: błąd” | karta Czujniki parkowania |
  | **Nadawanie** | „tylko nasłuch”, „czeka na restart”, „uzbrojone” (kafel wypełniony kolorem akcentu), „ZABLOKOWANE” (czerwony) albo „program tylko słucha” | karta Nadawanie na CAN |

  Gdy panel przez 3 s nie dostanie odczytu stanu, wszystkie kafle szarzeją i pokazują „brak danych”.
- Panel pamięta ostatnią zakładkę w tej przeglądarce i wraca do niej po zalogowaniu (z wyjątkiem
  zakładki CAN, bo ona dodatkowo odpytuje urządzenie).

- **Zakładki**: Pulpit, CAN, Radio, Konsola, System; na telefonie są na dole, a na szerokim ekranie
  pod górnym paskiem. Karta przeglądarki w tle nie odpytuje urządzenia. W oknie niższym niż ok.
  420 px (np. okienko aplikacji na żywo w launcherze samochodowym) panel przechodzi w układ
  kompaktowy: jeden niski rząd zakładek, mniejsze kafelki stanu, logowanie mieszczące się w oknie.

[![Pulpit na telefonie](../../assets/screenshots/pl/panel-phone-dashboard.png)](../../assets/screenshots/pl/panel-phone-dashboard.png) [![Konsola na telefonie](../../assets/screenshots/pl/panel-phone-console.png)](../../assets/screenshots/pl/panel-phone-console.png)

## Pulpit {#dashboard}

[![Zakładka Pulpit](../../assets/screenshots/pl/panel-dashboard.png)](../../assets/screenshots/pl/panel-dashboard.png)

### Auto {#car}

- Etykiety: **zapłon** (pokazywany jako „silnik pracuje”, gdy tak mówi bajt zapłonu), **ACC**,
  **wsteczny**, **światła**. Podświetlona etykieta oznacza „włączone”.
- Widok auta z góry: trzy strefy czujników z przodu i trzy z tyłu, w kolorach od „bardzo blisko”
  do „daleko”, oraz pięcioro drzwi, które podświetlają się, gdy są otwarte.
- Wiersze: **Zasilanie 12 V (za diodą)** (płytka v2: **Zasilanie 12 V (na wejściu)**; albo „brak 12 V (zasilanie z USB)”), **Temperatura
  zewn.**, **Otwarte** (które drzwi są otwarte, albo „wszystko zamknięte”, albo „brak ramki”),
  **Zapłon (0F6)**, **Ustawienia pojazdu (260 → radio 38)**.

Wiersz ustawień pojazdu służy tylko do odczytu. Pokazuje ostatnią ramkę `260` i jej wiek, stan,
który urządzenie wysyła do radia w ramce `38`, oraz ostatnie polecenie radia `80` i jego wynik, na
przykład `260: A4 1C 8F BB C5 50 00 (212 ms ago) → 38: 02 90 A9 B8 40; radio commands: none`.

### Czujniki parkowania {#parking-sensors}

- Wiersze: **Przód**, **Tył** (stan i strefy), **Auto prosi o dźwięk**, **Odstęp piknięć**,
  **Urządzenie gra** (cisza, pika, ton ciągły). Gdy ramka `0E1` przestaje przychodzić, pojawia się
  oznaczenie „brak świeżej ramki”.
- Suwak **Głośność pikania urządzenia**: 0 do 80 %. Panel wysyła nową wartość dopiero po puszczeniu
  suwaka, bo każda zmiana to zapis do pamięci flash. Poniżej 15 % wartość działa tylko do restartu.
- Suwak **Ton pikania**: 300 do 2500 Hz, zapisywany po puszczeniu (`tone N`); **Ton auta** przywraca ton
  własnego brzęczyka auta (498 Hz). Próbne pikanie używa wybranego tonu.
- **Próbne pikanie (1,5 s)**.

Gdy włączony jest bieg wsteczny albo czujniki są aktywne, urządzenie ignoruje zmiany głośności
i tonu oraz próbne pikanie z panelu.

[![Przeszkoda bardzo blisko: ton ciągły](../../assets/screenshots/panel-dashboard-park-continuous.png)](../../assets/screenshots/panel-dashboard-park-continuous.png)

[![Głośność poniżej 15 %: tylko do restartu](../../assets/screenshots/panel-dashboard-volume-low.png)](../../assets/screenshots/panel-dashboard-volume-low.png)

### Radio {#dashboard-radio}

Radio włączone albo wyłączone, głośność, źródło i czas, który podaje radio. Więcej pokazuje zakładka
Radio.

[![Program dekodera z radiem, które odpowiada: wypełniona karta Radio](../../assets/screenshots/panel-dashboard-radio-linked.png)](../../assets/screenshots/panel-dashboard-radio-linked.png)

### Magistrala CAN {#can-bus}

Wiersze: **Ramek / s**, **Odebrane**, **Zgubione (kolejka)**, **Zgubione (kontroler)**, **Błędy
magistrali**, **Magistrala żyje**. W programie bez nadawania jest też wiersz **Nadawanie na CAN**
z tekstem „brak (program bez nadawania)”.

### Nadawanie na CAN {#can-transmission}

Karta jest widoczna tylko w programie zbudowanym z `decoder_tx_wifi`. Zbiera wszystko o nadawaniu:
stan teraz, stan po restarcie lub wybudzeniu, stan bramy (z przyczyną blokady), ostatnie polecenie
radia i jego wynik, liczniki i włączone pozycje ustawień.

> [!CAUTION]
> **Nadaje na magistralę auta**
>
> **Uzbrój nadawanie 15B** pozwala urządzeniu wysyłać ramkę `15B` do BSI (modułu nadwozia) po
> następnym restarcie. Najpierw przeczytaj [Nadawanie na magistralę CAN](../safety/transmit.md). Przycisk
> jeszcze raz pyta, zanim cokolwiek zrobi.

- **Uzbrój nadawanie 15B** wysyła `cantx on`. Uzbrojenie zapisuje się od razu, a działa od
  następnego startu programu: po restarcie albo po wybudzeniu z uśpienia, i tylko dla tego programu.
  Do tego czasu karta pokazuje stały wiersz z przyciskami **Zleć restart** i **Cofnij uzbrojenie**
  (oba tylko z sieci urządzenia). Restart z panelu wykona się dopiero przy zgaszonym zapłonie (radio
  bez ACC) i gdy auto nie potrzebuje urządzenia.
- **Rozbrój** wysyła `cantx off`, działa od razu i nie pyta (to kierunek bezpieczny). Stoi na
  przeciwnym końcu wiersza niż „Uzbrój”.
- Wynik widać w karcie, nie w znikającym dymku: gdy stan się nie zmienił (na przykład auto używa
  urządzenia: wsteczny albo czujniki), karta mówi „Nie zapisano”.
- Oba przyciski działają tylko wtedy, gdy telefon jest połączony z **siecią urządzenia**. Przez
  sieć domową są nieaktywne, a karta o tym informuje.
- `cantx on` i `vset on NN` wpisane w zakładce Konsola zadają to samo pytanie co przycisk.
- Gdy uzbrojenie jest zapisane, ale jeszcze nie działa, każde pytanie o restart zawiera dodatkowe
  zdanie: po tym restarcie urządzenie będzie nadawać.

[![Pulpit programu z nadawaniem na CAN (decoder_tx_wifi), rozbrojony: zrzut sprzed paska stanu i karty Nadawanie na CAN](../../assets/screenshots/pl/panel-dashboard-decoder-tx.png)](../../assets/screenshots/pl/panel-dashboard-decoder-tx.png)

## CAN {#can}

[![Zakładka CAN: tabela ramek i podgląd nagrania na żywo](../../assets/screenshots/pl/panel-can.png)](../../assets/screenshots/pl/panel-can.png)

- **Filtr ID** (na przykład `0E1`): pokazuje w podglądzie na żywo tylko jeden identyfikator.
  Możesz też dotknąć wiersza tabeli.
- **Pauza / Wznów**: zatrzymuje podgląd na żywo na ekranie.
- **Nagrywaj / Zatrzymaj nagrywanie** i **Pobierz nagranie .log**: przeglądarka zbiera ramki tak
  długo, jak chcesz, i zapisuje plik w formacie nagrania `(s.mmm) can0 ID#DATA`. Nagrywanie działa,
  dopóki karta przeglądarki z panelem jest widoczna: ukryta karta przestaje odpytywać urządzenie
  i ramki przepadają.
- **Pobierz z urządzenia (ok. 9 s)**: pobiera ramki, które są jeszcze w pamięci urządzenia
  (`/api/trace.log`).
- **Pobierz archiwum (do ok. 3,5 h)**: archiwum CAN (`/api/canarchive.log`): każda zmiana wartości
  od wybudzenia urządzenia, z ostatnich kilku godzin, plus migawka wszystkich ID co 10 s. Głęboki sen
  (dłużej wyłączony zapłon) i restart je czyszczą, więc pobierz je wcześniej.
- **maskuj VIN** (domyślnie włączone): ukrywa dane ramek z numerem VIN (`336`, `3B6`, `2B6`) na
  ekranie i w pobieranych plikach. Zostaw tę opcję włączoną, gdy udostępniasz zrzut ekranu
  albo plik.
- **Tabela ramek**: jeden wiersz na każdy identyfikator: ID, nazwa (z profilu auta), okres, liczba,
  wiek i ostatnie dane. Osobna uwaga mówi, ile identyfikatorów nie zmieściło się w tabeli.
- **Podgląd na żywo**: najnowsze ramki.

[![Podgląd CAN wstrzymany; ramki z numerem VIN pokazują kropki](../../assets/screenshots/panel-can-paused.png)](../../assets/screenshots/panel-can-paused.png)

[![Zakładka CAN z filtrem jednego identyfikatora](../../assets/screenshots/panel-can-filter.png)](../../assets/screenshots/panel-can-filter.png)

## Radio {#radio-tab}

[![Zakładka Radio w trybie obok skrzynki](../../assets/screenshots/pl/panel-radio.png)](../../assets/screenshots/pl/panel-radio.png)

- **Od radia**: port UART, nadawanie do radia (wyłączone w trybie obok), czy radio się odezwało,
  ostatnia ramka, radio włączone, głośność, wyciszone, źródło, surowa ramka źródła (`C0`), czas.
- **Łącze UART**: liczniki ramek odebranych i wysłanych, błędy (zła suma kontrolna, zła długość,
  urwane ramki, bajty poza ramkami), kolejka, zgubione ramki i przyciski, ramki odrzucone bez ACC,
  ramki stanu, dla których zabrakło miejsca, oraz ostatnie polecenia radia dotyczące ustawień
  pojazdu i klimatyzacji.
- **Próba przycisku**: wpisz dwucyfrowy kod szesnastkowy i naciśnij **Wciśnij i puść**,
  **Wciśnij** albo **Puść**. Wynik zobaczysz w konsoli. Naciśnięcie trafia do radia tylko w trybie dekoder.
- **Zamiana przycisków**: tabela „przycisk auta → funkcja radia”. **Ostatnio naciśnięty**
  pokazuje ostatni przycisk z auta; **Dodaj do tabeli** wstawia go do nowego wiersza. **Dodaj
  zamianę**, **Zapisz**, **Cofnij zmiany**, **Zamiany wbudowane** (przywraca ustawienia
  domyślne programu). Najwyżej 16 wierszy. Wiersz pod spodem pokazuje, co jest zapisane na
  urządzeniu, a co jest wbudowane.

Kod `16` to dwa przyciski auta naraz (oba przyciski głośności oraz wciśnięcie pokrętła panelu).
Zamiana dla `A4` (księżyc) nie działa. Listę kodów znajdziesz w
[API panelu, rozdział 10](panel-api.md#10-tables-for-the-panel).

[![Edytor zamiany przycisków z nowym, niezapisanym wierszem](../../assets/screenshots/panel-radio-keymap-edit.png)](../../assets/screenshots/panel-radio-keymap-edit.png)

[![Próba przycisku w programie dekodera: wysłano do radia](../../assets/screenshots/panel-radio-key-test-decoder.png)](../../assets/screenshots/panel-radio-key-test-decoder.png)

## Konsola {#console}

[![Zakładka Konsola po poleceniach ver i stat](../../assets/screenshots/pl/panel-console.png)](../../assets/screenshots/pl/panel-console.png)

Te same linie co w konsoli USB, z filtrem tekstu i przyciskiem **Wyczyść widok** (czyści tylko
ekran). Wpisz polecenie i naciśnij **Wyślij** albo użyj szybkich przycisków `stat`, `radio`,
`test`, `keys (wł./wył. log)`, `ver`, `map`.

- Ramka wpisana jako `ID#DATA` trafia tylko do logiki urządzenia, nigdy na magistralę auta.
- Polecenia `wifi` działają tylko przez USB: zawierają hasła.
- `cantx reset` i `set NN VV` działają tylko przez USB.

Wszystkie polecenia: [Konsola USB](console.md).

[![Polecenie tylko z konsoli USB](../../assets/screenshots/panel-console-usb-only.png)](../../assets/screenshots/panel-console-usb-only.png)

[![Z sieci domowej panel tylko czyta](../../assets/screenshots/panel-console-home-network-read-only.png)](../../assets/screenshots/panel-console-home-network-read-only.png)

## System {#system}

[![Zakładka System](../../assets/screenshots/pl/panel-system.png)](../../assets/screenshots/pl/panel-system.png)

- **Urządzenie**: wersja, czas kompilacji, skrót obrazu (`elf`), tryb pracy, czas pracy, przyczyna
  startu, stan programu, temperatura układu, głośność pikania.
- **Obciążenie i pamięć**: obciążenie pętli głównej, najdłuższy przebieg, przebiegi na sekundę,
  obciążenie rdzenia 0, wolna pamięć, najmniej od startu, największy blok, zapas stosów (pętla /
  WWW / Wi-Fi), zgubione rekordy podglądu.
- **Wi-Fi**: stan, nazwa i adres sieci urządzenia, kanał, podłączone urządzenia, sieć domowa,
  połączenie, adres w sieci domowej, sygnał, ostatnie rozłączenie, nazwa, najdłuższy krok Wi-Fi,
  nieudane starty, czy zmiany z sieci domowej są dozwolone.
- **Sieć domowa**: nazwa i hasło (8 do 63 znaków albo 64 cyfry szesnastkowe). **Zapisz sieć** albo **Zapomnij sieć domową**.
  Wi-Fi urządzenia uruchamia się po zmianie ponownie, co trwa ok. 1 do 3 s; przy pracującym silniku
  urządzenie nie łączy się z siecią domową.
- **Hasło urządzenia**: obecne hasło, dwa razy nowe hasło (10 do 63 znaków ASCII, bez spacji). Po
  zmianie każdy telefon musi ponownie połączyć się z siecią urządzenia, już z nowym hasłem.
- **Kalibracja napięcia zasilania**: przy 12 V na płytce wpisz napięcie zmierzone miernikiem na
  zaciskach zasilania (w aucie: na akumulatorze) i naciśnij **Kalibruj**; **Usuń kalibrację**
  przywraca własny pomiar urządzenia. To samo co polecenie konsoli `vcal` (przesunięcie od −0,50
  do +2,00 V; urządzenie odmawia, gdy auto go potrzebuje), zobacz [Konsola](console.md). Kalibracja
  należy do płytki i nie trafia do kopii ustawień.
- **Kopia ustawień**: **Zapisz do pliku** pobiera plik `.json` z językiem panelu, głośnością
  piknięć i tabelą przycisków; **Wczytaj z pliku** wysyła taki plik z powrotem. Plik nigdy
  nie zawiera haseł, sieci domowej, nadawania na CAN ani ustawień pojazdu. Szczegóły:
  [Ustawienia](../../en/reference/settings.md) (po angielsku).
- **Program**: zobacz niżej.
- **Język** i **Wyloguj** na dole.

[![Karta Kopia ustawień](../../assets/screenshots/pl/panel-system-settings-backup.png)](../../assets/screenshots/pl/panel-system-settings-backup.png)

[![Formularze sieci domowej i hasła urządzenia](../../assets/screenshots/pl/panel-system-network-password.png)](../../assets/screenshots/pl/panel-system-network-password.png)

[![Otwarte z sieci domowej po „wifi lan on”: zmiany dozwolone](../../assets/screenshots/panel-system-home-network-admin.png)](../../assets/screenshots/panel-system-home-network-admin.png)

### Aktualizacja programu {#firmware-update}

> [!WARNING]
> **Aktualizuj tylko na postoju**
>
> Gdy urządzenie zapisuje nowy program, na chwilę przestaje odbierać ramki CAN i obsługiwać
> radio, a dźwięk czujników może się rwać. Urządzenie odmawia aktualizacji albo ją przerywa, gdy
> włączy się bieg wsteczny albo czujniki.

1. Na komputerze zbuduj obraz środowiska, którego chcesz używać, na przykład `listen_wifi`.
   W terminalu w katalogu `firmware` wpisz:

    ```bash
    uvx platformio run -e listen_wifi
    ```

    Oczekiwane: `SUCCESS`. Plik wynikowy to `firmware/.pio/build/listen_wifi/firmware.bin` (dla innego
    środowiska jego nazwa zamiast `listen_wifi`).
2. Karta **Program** to kreator w trzech krokach. **Krok 1, Wybierz plik programu:** wskaż
   `firmware.bin` ze swojego builda albo plik `.bin` z wydania, który nie ma `-merged` w nazwie
   (plik `-merged` służy tylko do wgrywania kablem USB, panel go odrzuci).
3. **Krok 2, Sprawdź plik:** panel czyta znacznik w pliku i pokazuje produkt, wersję, czas
   kompilacji i tryb pracy oraz to, czy program może nadawać na CAN auta i czy ma panel sieciowy.
   Plik bez znacznika tego urządzenia panel odrzuca, zanim cokolwiek wyśle. Gdy plik ma
   inny tryb pracy, inne ustawienie nadawania na CAN albo nie ma panelu sieciowego, każda różnica
   dostaje własne ostrzeżenie z polem do zaznaczenia; krok 3 otwiera się dopiero, gdy wszystkie
   pola są zaznaczone.
4. **Krok 3, Wgraj i poczekaj na wynik:** naciśnij **Wgraj program** i potwierdź. Panel pokazuje
   postęp, potem czeka na restart i sprawdza, który program działa. „Gotowe” oznacza, że nowy
   program działa i jest potwierdzony. Jeśli nowy program się nie potwierdzi, urządzenie wraca do
   poprzedniego, a panel mówi „Nastąpiło COFNIĘCIE”. Po błędzie panel podpowiada, co zrobić.

[![Karta Program: wybrano plik trybu dekoder dla urządzenia w trybie obok skrzynki, więc krok 2 pokazuje ostrzeżenie z polem do zaznaczenia](../../assets/screenshots/pl/panel-system-firmware-wizard.png)](../../assets/screenshots/pl/panel-system-firmware-wizard.png)

**Po każdej aktualizacji:** program z nadawaniem na CAN (`decoder_tx_wifi`) startuje rozbrojony, także po powrocie
do poprzedniego programu: wpisz `cantx on` i jeszcze raz zrestartuj urządzenie
([Uzbrajanie](../safety/transmit.md#arming)). W trybie dekoder każdy restart przy włączonym zapłonie sprawia, że
radio zgłasza wyłączenie i włączenie (`81 00`, potem cztery razy `81 01`; zmierzone, zapis autora, 20.11.2026).

**Powrót do poprzedniego programu:** urządzenie ma dwa miejsca na program, a po aktualizacji
program, który działał wcześniej, zostaje w drugim miejscu (wiersz „Drugie miejsce” w stanie
pokazanym wyżej). **Wróć do poprzedniego** uruchamia go ponownie; urządzenie się restartuje. Gdy przycisk jest wyszarzony, linia
pod przyciskami mówi dlaczego (puste miejsce, jeszcze niesprawdzone, cudzy albo uszkodzony program). Inne przyciski:
**Odśwież stan**, **Restart urządzenia**.

> [!CAUTION]
> **Obraz w trybie dekoder załącza wyjścia 12 V**
>
> Obraz w trybie dekoder wysyła ramki do radia i załącza ACC, podświetlenie i wsteczny. Wgrywaj go
> tylko przy wypiętej skrzynce CAN: dwa nadajniki na jednej linii i dwa źródła ACC
> zwierają wyjścia.

[![Nowy program działa i czeka na potwierdzenie](../../assets/screenshots/panel-ota-pending.png)](../../assets/screenshots/panel-ota-pending.png)

[![Aktualizacja zakończona i potwierdzona; dostępny powrót](../../assets/screenshots/panel-ota-done.png)](../../assets/screenshots/panel-ota-done.png)

## Języki {#languages}

Domyślnie panel mówi po angielsku. Wybrany język urządzenie zapisuje u siebie (klucz NVS
`ui_lang`), więc każda przeglądarka otwiera panel w tym języku; przeglądarka trzyma tylko kopię
podręczną (`localStorage`, klucz `ui_lang`). Strona panelu zawiera tylko angielski: inny słownik
panel pobiera z urządzenia (`GET /i18n/<lang>.json`) dopiero po wybraniu języka, a do tego czasu
pokazuje angielski.
Słowniki są w `firmware/web/i18n/`.
Polski słownik napisał autor; niemiecki, hiszpański, rosyjski i ukraiński to tłumaczenia maszynowe
oznaczone „needs native review”, a panel pokazuje uwagę, gdy wybierzesz jeden z nich.
Jak je poprawić: [Tłumaczenia](../contributing/translations.md) i
[Słowniczek](../contributing/glossary.md).

Dalej: wszystkie polecenia są na stronie [Konsola USB](console.md). Gdy coś nie działa, zobacz
[Rozwiązywanie problemów](../troubleshooting/index.md).
