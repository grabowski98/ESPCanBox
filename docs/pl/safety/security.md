# Model zabezpieczeń

> [!NOTE]
> **Tłumaczenie maszynowe, wymaga sprawdzenia**
>
> Tę stronę przetłumaczono automatycznie. Wiążący jest tekst angielski. Jak zgłosić poprawkę:
> [Tłumaczenia](../contributing/translations.md#send-your-work).

Ta strona opisuje, co zakłada konstrukcja urządzenia i przed czym ono nie chroni. Przeczytaj ją, zanim
skompilujesz środowisko z Wi-Fi (`*_wifi`) albo z nadawaniem (`decoder_tx_wifi`). Wszystko, co tu
opisano, wynika z kodu, chyba że zaznaczono inaczej.

Jak zgłosić problem z bezpieczeństwem: `SECURITY.md` w głównym katalogu repozytorium.

## Magistrala auta {#the-car-bus}

- Domyślnie urządzenie **tylko słucha**. W każdym środowisku poza `decoder_tx_wifi` kod nadawania
  (`firmware/src/can_tx/`) w ogóle nie jest kompilowany. `firmware/tools/check_no_can_tx.sh`
  sprawdza, czy w skompilowanych obrazach jest funkcja nadawania.
- W `decoder_tx_wifi` urządzenie może wysłać tylko ramki z listy dozwolonych ramek profilu auta
  (`firmware/lib/car_psa_aee2010/tx_allowlist.cpp`). Domyślnie jest to ramka `15B`, sprawdzana
  **wyłącznie po identyfikatorze i długości, nie po treści**. `1A9` jest na liście tylko
  w kompilacji z `-DCAN_TX_EXPERIMENTAL=1`. Lista to stałe dane w pamięci flash; w czasie pracy
  urządzenia nic nie może jej rozszerzyć.
- Nadawanie wymaga też uzbrojenia (`cantx on`) i restartu. Brama wysyła po jednej ramce, w
  odstępach co najmniej 500 ms, najwyżej 30 na minutę (puszczenie `1A9` po naciśnięciu nie jest liczone), i trzyma nadajnik włączony najwyżej
  20 ms. Szczegóły: [Nadawanie na magistralę CAN](transmit.md).
- Środowisko z nadawaniem nie kompiluje się z profilem `generic` ani z pustą listą.

> [!CAUTION]
> **Przy zwartej JP1 jedyną barierą jest program**
>
> Otwarta JP1 = nadawanie niemożliwe: zworka JP1 w linii TX modułu CAN prototypu daje sprzętową
> gwarancję trybu tylko do nasłuchu. Do codziennej pracy zostaw ją otwartą. Zewrzyj ją tylko po
> to, żeby celowo nadawać z `decoder_tx_wifi` ([Nadawanie na magistralę CAN](transmit.md#switch-transmitting-on-step-by-step)).
> Przy zwartej JP1 decyduje wgrany program. W prototypie autora JP1 jest zwarta.

## Wi-Fi i panel WWW {#wi-fi-and-the-web-panel}

- Urządzenie tworzy własną sieć Wi-Fi (WPA2). Jej hasło jest też hasłem panelu: kto je zna, może
  się zalogować.
- Przy pierwszym starcie urządzenie tworzy losowe 12-znakowe hasło. Hasło, które ustawiasz sam
  (`wifi pass`), ma od 10 do 63 drukowalnych znaków, bez spacji. Hasło można zobaczyć tylko w
  konsoli USB (`wifi showpass`). `wifi newpass` tworzy nowe losowe hasło.
- Panel używa **zwykłego HTTP, bez TLS**. We własnej sieci urządzenia jedyną ochroną ruchu jest
  WPA2. W sieci domowej (`wifi sta`) każdy w tej sieci może odczytać ruch, łącznie z danymi logowania.
- Logowanie to HTTP Basic, a hasło jest porównywane w stałym czasie. Dla klienta w sieci domowej
  5 błędnych haseł w ciągu 60 s blokuje logowanie na 30 s; każda kolejna blokada podwaja przerwę,
  do 5 minut. Klienci we własnej sieci urządzenia nie są blokowani.
- Przeglądarka trzyma hasło jako zwykły tekst, bo panel dołącza je do każdego zapytania. Domyślnie
  trzyma je w `sessionStorage`: widzi je tylko ta karta, a po jej zamknięciu hasło znika. Jeśli przy
  logowaniu zaznaczysz **Zapamiętaj na tym urządzeniu**, hasło trafia do `localStorage`: widzi je
  każda karta tej przeglądarki, zostaje po jej ponownym uruchomieniu i może je odczytać każdy, kto
  ma dostęp do tego profilu przeglądarki albo jego plików. **Wyloguj** usuwa je z obu miejsc; odrzucone hasło (`401`) też jest usuwane.
  Zaznaczaj to pole tylko na własnym urządzeniu.
- Z sieci domowej panel jest **tylko do odczytu**, chyba że w konsoli USB wpiszesz `wifi lan on`.
- Polecenia, które uzbrajają albo rozbrajają nadawanie (`cantx on`, `cantx off`, `vset on NN`,
  `vset off NN`), panel przyjmuje **tylko** od klienta we własnej sieci urządzenia, nawet po
  `wifi lan on`. Polecenia `wifi` (zawierają hasła), `cantx reset` i `set NN VV` działają tylko
  w konsoli USB.
- Ramka CAN wpisana do konsoli (`0E1#...`) trafia tylko do logiki samego urządzenia, tak jakby
  została odebrana. Nigdy nie jest wysyłana do auta.

## Aktualizacja programu przez Wi-Fi {#firmware-update-over-wi-fi}

> [!WARNING]
> **Obrazy aktualizacji nie są podpisane**
>
> Każdy, kto może się zalogować do panelu, może wgrać dowolny program, także taki, który nadaje.
> Kontrole przed aktualizacją (nazwa produktu i znacznik w obrazie) chronią przed pomyłkami,
> nie przed atakami. Podpisu wydania urządzenie też nie sprawdza: pobrane pliki sprawdź samodzielnie
> ([Podpisane wydania](signed-releases.md)).

- Obraz z innym trybem pracy, z inną możliwością nadawania na CAN albo (od 2.10.0) z innym zestawem nadawanych ramek niż działający program wymaga
  osobnego potwierdzenia w panelu (API najpierw odpowiada `409 mode_change`), a obraz dla innej płytki także (`409 wrong_board`). To pytanie
  zabezpieczające, a nie podpis.
- Uzbrojenie jest zapisane razem z identyfikatorem kompilacji programu, więc każdy inny program startuje
  rozbrojony.

API aktualizacji: [API panelu](../reference/panel-api.md).

## Czego to nie obejmuje {#what-is-not-covered}

- **Fizycznego dostępu.** Każdy z kablem USB może odczytać hasło i wgrać dowolny program.
- **Radia i auta.** Ten projekt nie zwiększa ani nie zmniejsza ich bezpieczeństwa i nie chroni
  auta przed innymi urządzeniami na jego magistrali.
- **Secure boot i szyfrowanie pamięci flash** układu ESP32-S3 nie są używane.

## Zanim cokolwiek udostępnisz {#before-you-share-anything}

Nagrania magistrali auta zawierają VIN (ramki `336`, `3B6` i `2B6` w aucie wzorcowym) i pokazują,
kiedy i jak auto jeździło. Zanim udostępnisz nagranie, oczyść je. Wpisz to w głównym katalogu
repozytorium (nie w `firmware/`):

```
python -I tools/sanitize_capture.py IN.log OUT.log
```

Powinieneś zobaczyć linię `IN.log -> OUT.log: ... frames overwritten ...` i nowy plik `OUT.log`.
Potem `python -I tools/sanitize_capture.py --check OUT.log` musi wypisać `0 problem(s)`.

Nigdy nie publikuj linii `[wifi] password:` z konsoli.

Dalej: jak udostępnić nagranie, opisuje strona [Udostępnij swoje auto](../make-it-yours/contribute.md).
