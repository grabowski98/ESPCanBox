<!-- Nazwa projektu: "project_name" w project.json. tools/set_project_name.py --apply przepisuje wiersz tytułu ("# ...") pod logo. Logo jest rysunkiem: żadne narzędzie go nie przepisuje; animowane logo w nagłówku powstaje z niego przez tools/make_logo_animation.py (docs/pl/contributing/brand.md). -->
<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/assets/brand/logo-animated.svg">
    <source media="(prefers-color-scheme: light)" srcset="docs/assets/brand/logo-animated.svg">
    <img src="docs/assets/brand/logo-transparent.svg" alt="Logo projektu: wyświetlacz z kropek z nazwą projektu" width="527">
  </picture>
</p>

# ESPCanBox

Otwarte urządzenie na ESP32-S3, które łączy magistralę CAN auta z radiem na Androidzie i może
zastąpić skrzynkę CAN sprzedawaną razem z radiem.

[English](README.md) | Polski | [Deutsch](README.de.md) | [Español](README.es.md) | [Русский](README.ru.md) | [Українська](README.uk.md)

<p align="center">
  <a href="hardware/board-v2/photos/board-v2_angle.jpg"><img src="hardware/board-v2/photos/board-v2_angle.jpg" alt="Assembled ESPCanBox board v2, angled view" width="600"></a>
  <br>
  <a href="hardware/board-v2/photos/board-v2_top.jpg"><img src="hardware/board-v2/photos/board-v2_top.jpg" alt="Board v2, top" width="290"></a>
  <a href="hardware/board-v2/photos/board-v2_bottom.jpg"><img src="hardware/board-v2/photos/board-v2_bottom.jpg" alt="Board v2, bottom" width="290"></a>
  <br>
  <sub>Płytka v2, zmontowana i sprawdzona w aucie. Więcej: <a href="hardware/board-v2/">hardware/board-v2</a></sub>
</p>

> [!NOTE]
> **Tłumaczenie maszynowe, wymaga sprawdzenia.** Ten plik to tłumaczenie [README.md](README.md).
> Wiążący jest tekst angielski. Jak zgłosić poprawkę:
> [Tłumaczenia](docs/pl/contributing/translations.md#send-your-work).

> [!WARNING]
> **Projekt hobbystyczny, udostępniony „tak jak jest” (AS IS), bez żadnej gwarancji.**
> Używasz go na własne ryzyko, we własnym aucie.
>
> - Domyślnie urządzenie **tylko słucha** magistrali auta. Nadawanie wymaga osobnej kompilacji
>   (`decoder_tx_wifi`) i ręcznego uzbrojenia. Zanim ją zbudujesz, przeczytaj
>   [Nadawanie na magistralę CAN](docs/pl/safety/transmit.md).
> - Nie używaj go do niczego, co wpływa na bezpieczeństwo (hamulce, układ kierowniczy, poduszki
>   powietrzne, światła wymagane przepisami). Nie był do tego projektowany ani sprawdzany.
> - Program i płytka powstały i były mierzone w **jednym** aucie z **jednym** radiem. Na żadnym
>   innym aucie go nie sprawdzano.
> - Projekt nie jest związany z firmami Peugeot, Stellantis, Simple Soft, Raise, Junsun ani FYT
>   ani przez nie wspierany. Ich nazwy służą tylko do opisu tego, na czym go sprawdzono.

## Zrzuty ekranu

<table>
  <tr>
    <td align="center" valign="top" width="50%"><a href="docs/assets/screenshots/pl/panel-dashboard.png"><img src="docs/assets/screenshots/pl/panel-dashboard.png" alt="Pulpit, silnik pracuje, przednie czujniki pikają" width="250"></a><br><sub>Pulpit: stan auta i czujniki parkowania</sub></td>
    <td align="center" valign="top" width="50%"><a href="docs/assets/screenshots/pl/panel-can.png"><img src="docs/assets/screenshots/pl/panel-can.png" alt="Karta CAN: tabela ramek i podgląd nagrania na żywo" width="250"></a><br><sub>Karta CAN: ramki na żywo</sub></td>
  </tr>
  <tr>
    <td align="center" valign="top" width="50%"><a href="docs/assets/screenshots/panel-radio-keymap.png"><img src="docs/assets/screenshots/panel-radio-keymap.png" alt="Edytor zamiany przycisków z domyślnymi zamianami i ostatnio naciśniętym przyciskiem" width="250"></a><br><sub>Karta Radio: zamiana przycisków</sub></td>
    <td align="center" valign="top" width="50%"><a href="docs/assets/screenshots/pl/panel-system-firmware-wizard.png"><img src="docs/assets/screenshots/pl/panel-system-firmware-wizard.png" alt="Kreator aktualizacji: plik dekodera dla urządzenia tylko do nasłuchu wymaga zaznaczenia" width="250"></a><br><sub>Aktualizacja programu z przeglądarki</sub></td>
  </tr>
</table>

Wszystkie ekrany z opisem: [Przegląd panelu](docs/pl/reference/panel-tour.md). Obrazki pochodzą z makiety urządzenia, nie z auta.

## Dla kogo

Dla hobbystów, którzy umieją przylutować małą płytkę, posługiwać się miernikiem i zbudować program
w PlatformIO (opisy podają każde polecenie). Co dostajesz, zależy od auta i radia:

- **Peugeot 508 SW (PSA AEE2010) z radiem na Androidzie, które obsługuje protokół „XP”:**
  urządzenie może zastąpić skrzynkę CAN: przyciski, czujniki parkowania, komputer pokładowy
  i zasilanie radia.
- **Każde inne auto:** nasłuch i nagrywanie magistrali CAN (kompilacja `listen_generic_wifi`),
  potem rozpoznanie ramek i własny profil auta według opisów
  [Dostosuj do siebie](docs/pl/make-it-yours/porting-checklist.md). Dopóki nie ma twojego
  profilu, do radia nic nie trafia.
- **Każde inne radio:** „XP” to na razie jedyny protokół radia. Inne radio wymaga nowego
  protokołu w programie ([Przyciski i radio](docs/pl/make-it-yours/radio-mapping.md)).

## Co robi

- **Słucha magistrali CAN auta** i w domyślnych kompilacjach nigdy nie nadaje. Kod nadawania ma
  tylko osobna kompilacja `decoder_tx_wifi`; skrypt sprawdza to po każdej kompilacji.
- **Pika przy czujnikach parkowania** z własnego małego głośnika.
- **Rozmawia z radiem** w trybie dekoder, tak jak wcześniej skrzynka CAN: przyciski przy kierownicy
  i panelu środkowego, wykres czujników parkowania, komputer pokładowy, temperatura zewnętrzna,
  stan klimatyzacji, drzwi i ustawienia pojazdu.
- **Przełącza trzy linie 12 V** dla radia w trybie dekoder: ACC (zasilanie radia), podświetlenie,
  bieg wsteczny.
- **Panel WWW** przez własną sieć Wi-Fi: stan, ramki CAN na żywo, konsola, nagrywanie,
  aktualizacja programu. Języki panelu: angielski, polski, niemiecki, hiszpański, rosyjski,
  ukraiński (cztery ostatnie to tłumaczenia maszynowe do sprawdzenia).
- **Konsola USB** ze stałym formatem linii, który odczytają narzędzia
  (zobacz [Konsola USB](docs/pl/reference/console.md)).
- **Profile aut i protokoły radia wybierane przy kompilacji:** `psa_aee2010` (auto wzorcowe) albo
  `generic` (dowolne auto, tylko nasłuch); protokół radia `XP` albo `NONE`. Szablon własnego auta
  jest w `firmware/lib/car_example` (zobacz [Pisanie profilu auta](docs/pl/make-it-yours/write-a-profile.md)).
- **Testy na komputerze** całej logiki, na nagraniach z auta, bez sprzętu
  (zobacz [Testy na komputerze](docs/pl/testing/host-tests.md)).
- **Opcjonalna kompilacja z nadawaniem** (`decoder_tx_wifi`): domyślnie może wysłać tylko jedną
  ramkę, żądanie ustawień pojazdu `15B` (sprawdzane tylko po identyfikatorze i długości), i to
  dopiero po uzbrojeniu. Ramka próbna `1A9` istnieje tylko w kompilacji z `-DCAN_TX_EXPERIMENTAL=1`.
  Sterowanie klimatyzacją z radia w ten sposób **nie zadziałało**. Szczegóły:
  [Nadawanie na magistralę CAN](docs/pl/safety/transmit.md).

Stan wydania 2.0.0: program w tym repozytorium powstał przez przebudowę wersji, która wcześniej pracowała
w aucie wzorcowym; kompiluje się, przechodzi testy na komputerze i został sprawdzony na stole na płytce
ESP32-S3-WROOM-1-N16R8. 20.11.2026 przeszedł próbę w jednym aucie, razem z głębokim uśpieniem
i wybudzeniem z magistrali; zabezpieczenia nadawania (po włączeniu zapłonu, przy rozruchu, na
wstecznym) sprawdzają tylko testy na komputerze. Szczegóły: [CHANGELOG.md](CHANGELOG.md).

## Obsługiwane auta

| Auto | Profil w programie | Stan |
|---|---|---|
| Peugeot 508 SW, 2015 (PSA AEE2010) | `psa_aee2010` | zmierzone w jednym aucie |
| dowolne auto | `generic` (kompilacja `listen_generic_wifi`) | tylko nasłuch: zapisuje ramki, nic nie wysyła do radia, wyjścia 12 V wyłączone |

W aucie wzorcowym magistrala przy radiu pracuje z prędkością 125 kbit/s (zmierzone). Napięcia linii
wyglądają na CAN low-speed fault-tolerant (CANH ok. 0,65 V, CANL ok. 4,5 V średnio przy
włączonym zapłonie); nie jest to jeszcze potwierdzone oscyloskopem. Szczegóły:
`vehicles/peugeot-508-sw-2015/README.md` i `vehicles/SUPPORTED.md`.

## Obsługiwane radia

| Protokół radia | W programie | Stan |
|---|---|---|
| „XP” (protokół skrzynki Simple Soft, radio Android na platformie FYT, profil CAN „XP Simple Soft -> Peugeot 508 -> Type 2”) | `-DRADIO_PROTOCOL=XP` | zmierzone na jednym radiu (nagrania linii UART skrzynki i radia) |
| bez radia | `-DRADIO_PROTOCOL=NONE` | nic nie idzie na UART |

Opis protokołu, wyłącznie z nagrań: `radios/xp-simple-soft/protocol.md`.

## Szybki start

Tak uruchomisz urządzenie na biurku, bez auta. Potrzebujesz płytki ESP32-S3 z 16 MB flash i 8 MB
PSRAM (N16R8) i kabla USB. Pełny opis: [Szybki start](docs/pl/quick-start/flash.md).

1. **Przeczytaj [Bezpieczeństwo](docs/pl/getting-started/safety.md).** Przed tym krokiem nie podłączaj
   niczego do auta.
2. **Zainstaluj narzędzia.** Zainstaluj [uv](https://docs.astral.sh/uv/); uruchamia PlatformIO bez
   osobnej instalacji. Git for Windows (Git Bash) nie jest potrzebny do wgrania programu:
   przydaje się do testów na komputerze i do stron działu „Dostosuj do siebie” (własne auto albo radio).
3. **Zbuduj i wgraj kompilację tylko do nasłuchu, z panelem WWW.** Wpisz to w głównym folderze
   repozytorium (w Windowsie w PowerShellu):

   ```
   uvx platformio run -d firmware -e listen_wifi -t upload
   ```

4. **Otwórz konsolę USB** (115200), na przykład `uvx platformio device monitor -d firmware`.
   Wpisywanych liter nie widać; po każdym poleceniu naciśnij Enter. Wpisz `ver`, potem `stat`,
   potem `wifi` (nazwa sieci) i `wifi showpass` (hasło). Nie wklejaj hasła do żadnego logu, który udostępniasz.
5. **Otwórz panel.** Połącz telefon albo laptop z siecią Wi-Fi urządzenia (jej nazwę wypisuje
   `wifi`), wejdź na `http://10.50.8.1` i zaloguj się tym hasłem. Język wybierzesz na ekranie
   logowania.

Dla innego auta niż wzorcowe użyj później `listen_generic_wifi`.

Dalej: [Test na stole](docs/pl/quick-start/bench-test.md), potem
[Dostosuj do siebie](docs/pl/make-it-yours/porting-checklist.md) dla innego auta albo
[Montaż w aucie](docs/pl/install-in-car/checklist.md) dla auta wzorcowego.

Nie masz jeszcze płytki? Makieta urządzenia uruchomi panel na twoim komputerze, z nagraniem:
`python -I firmware/tools/mock_device.py firmware/test_data/captures/can_20261111_191045.log`
(w Linuksie i macOS: `python3`; zobacz [Pierwsze uruchomienie](docs/pl/quick-start/first-boot.md)).

## Dokumentacja

- [Przegląd](docs/pl/index.md) i [Jak to działa](docs/pl/getting-started/how-it-works.md)
- [Bezpieczeństwo](docs/pl/getting-started/safety.md), [Nadawanie na magistralę CAN](docs/pl/safety/transmit.md),
  [Model zabezpieczeń](docs/pl/safety/security.md)
- [Sprzęt](docs/pl/hardware/overview.md): płytka prototypu, lista części, obudowa, okablowanie
- [Dostosuj do siebie](docs/pl/make-it-yours/porting-checklist.md): nagranie, rozpoznanie i dodanie
  własnego auta
- [Informacje techniczne](docs/pl/reference/architecture.md): protokół, konsola, API panelu, piny
- [Rozwiązywanie problemów](docs/pl/troubleshooting/index.md) i [Najczęstsze pytania](docs/pl/troubleshooting/faq.md)

Dokumentację najlepiej czytać jako zbudowaną stronę: z menu, wyszukiwarką i przełącznikiem języków.
Żeby ją zobaczyć na swoim komputerze, uruchom to polecenie w głównym folderze repozytorium i otwórz
http://127.0.0.1:8000:

```
uvx --from mkdocs-material==9.8.1 --with mkdocs-static-i18n==1.3.1 mkdocs serve
```

Adres strony w sieci zostanie tu dodany po publikacji. Pliki w `docs/` da się też czytać wprost na
GitHubie; wszystkie linki między nimi działają także tam.

## Języki

- Dokumentacja: angielski (`docs/en/`, wiążący). Tłumaczenia maszynowe, jeszcze niesprawdzone:
  [polski](docs/pl/index.md) (wszystkie strony), [niemiecki](docs/de/index.md),
  [hiszpański](docs/es/index.md), [rosyjski](docs/ru/index.md), [ukraiński](docs/uk/index.md)
  (po 13 stron); strona bez tłumaczenia pokazuje się po angielsku. Jak pomóc:
  [Tłumaczenia](docs/pl/contributing/translations.md).
- Panel WWW: en, pl, de, es, ru, uk w `firmware/web/i18n/`.
- Konsola USB, jej polecenia i kody API: celowo tylko po angielsku (czytają je narzędzia).

## Współpraca

Zobacz [CONTRIBUTING.md](CONTRIBUTING.md), [CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md) i
[ROADMAP.md](ROADMAP.md). Problemy z bezpieczeństwem: [SECURITY.md](SECURITY.md). Zmiany:
[CHANGELOG.md](CHANGELOG.md).

To projekt hobbystyczny. Pytania i pull requesty są mile widziane, ale nikt nie obiecuje odpowiedzi
ani poprawki w żadnym terminie.

## Licencje

- kod: Apache-2.0 ([LICENSE](LICENSE), [NOTICE](NOTICE));
- dokumentacja i obrazy: CC BY 4.0 ([LICENSE-docs](LICENSE-docs));
- sprzęt (pliki KiCad, obudowa): CERN-OHL-S-2.0 ([LICENSE-hardware](LICENSE-hardware)).

Która licencja obejmuje które pliki:

| Licencja | Pliki |
|---|---|
| Apache-2.0 | `firmware/` (z panelem WWW, danymi testowymi i nagraniami), `tools/`, kod w `extras/`, `vehicles/*/*.dbc`, `hardware/prototype-v1/enclosure/gen_enclosure.py`, pliki budowania i CI oraz każdy plik niewymieniony w dwóch wierszach niżej |
| CC BY 4.0 | `docs/`, każdy plik Markdown (`*.md`), logo (`docs/assets/brand/`, `hardware/brand/`), zdjęcia, zrzuty ekranu, rendery i rysunki |
| CERN-OHL-S-2.0 | w `hardware/prototype-v1/`: pliki KiCad, pliki PDF i do druku, `bom.csv`, modele obudowy (STL) |

**Licencje plików.** Pliki nie mają własnych nagłówków licencyjnych. Plik bez własnego nagłówka
obejmuje tabela wyżej; plik, który podaje własną licencję, jest na tej licencji. Części innych
projektów zawarte w obrazie programu (rdzeń Arduino dla ESP32 na licencji LGPL-2.1-or-later,
ESP-IDF z komponentami, biblioteki uruchomieniowe kompilatora) są wymienione z licencjami
i odnośnikami w [NOTICE](NOTICE). Każde archiwum wydania zawiera teksty licencji, NOTICE i notkę,
skąd wziąć źródła dokładnie tej wersji ([LICENSES/](LICENSES/THIRD-PARTY.md)).

Peugeot, Stellantis, Simple Soft, Raise, Junsun, FYT i inne nazwy produktów i firm należą do
ich właścicieli. Służą tylko do opisu zgodności. Projekt nie jest z nimi związany ani przez nie
wspierany. ESP32 jest znakiem towarowym firmy Espressif Systems; pozostałe nazwy są znakami
towarowymi ich właścicieli i służą tylko do opisu zgodności.

Autor: grabowski98.
