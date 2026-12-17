# Wybierz swoje auto

> [!NOTE]
> **Tłumaczenie maszynowe, wymaga sprawdzenia**
>
> Tę stronę przetłumaczono automatycznie. Wiążący jest tekst angielski. Jak zgłosić poprawkę:
> [Tłumaczenia](../contributing/translations.md#send-your-work).

Jeden obraz firmware zna kilka aut i radiów. Swoje wybierasz w panelu albo w konsoli; nic nie
trzeba kompilować. Ta strona mówi jak, czym są profile eksperymentalne, jak je sprawdzić w aucie
i jak zgłosić, co jest źle.

> [!CAUTION]
> **Profile eksperymentalne nie są sprawdzone przy radiu**
>
> Tylko profil wzorcowy (`psa_aee2010` z radiem `xp`) zmierzono w aucie. Pozostałe profile aut
> powstały z publicznych opisów ramek (zobacz „Skąd są profile”), a linia radia `raise` z
> publicznych opisów protokołu. Sprawdź każdy sygnał w swoim aucie, zanim na nim polegasz.

## Co nie może pójść źle

- Każdy profil poza własnym profilem wersji nadającej tylko słucha. Kontroler CAN nawet nie
  potwierdza ramek, więc złe auto albo zła prędkość magistrali niczego do auta nie wysyła.
- Profil eksperymentalny nigdy nie włącza wyjść 12 V (ACC, wsteczny, podświetlenie). Radio dostaje
  przyciski i stan drzwi tylko przez UART.
- Wersje nadające (`decoder_tx_wifi`, `decoder_tx_wifi_v2`) nie mają wyboru: auto i radio są stałe,
  bo ramki, które mogą wysłać, należą do tego auta.
- Nadawanie dla innego auta nie jest dostępne. Jeśli kiedyś będzie, to eksperymentalnie i na
  własne ryzyko, domyślnie wyłączone, włączane tylko po potwierdzeniu ostrzeżenia i ograniczone do
  ramek zweryfikowanych nagraniem z tego auta (źródło i nagranie podane w profilu). Ramka
  niezweryfikowana nigdy nie trafia do buildu. `tools/check_no_can_tx.sh` zgłasza błąd, gdy inny
  profil niż wzorcowy ma listę nadawania.

## Auta

| Id | Auto | Prędkość magistrali | Sygnały | Źródło |
|---|---|---|---|---|
| `psa_aee2010` | Peugeot / Citroen / DS AEE2010 (wzorcowy) | 125 kbit/s, zmierzone | wsteczny, drzwi, światła, temperatura, przyciski, czujniki parkowania, kąt kierownicy | własne pomiary |
| `generic` | nieznane auto: słucha, nic nie dekoduje | 125 kbit/s | brak | - |
| `psa_aee2004` | Peugeot / Citroen AEE2004 (około 2004-2010) | 125 kbit/s, podane przez źródło | wsteczny, zapłon, drzwi, światła, prędkość, temperatura, 6 przycisków | PSA-RE (Apache-2.0) |
| `psa_aee2010_hs` | Peugeot / Citroen / DS AEE2010, magistrala szybka | 500 kbit/s, założone | wsteczny, przednie drzwi, prędkość, temperatura | opendbc (MIT) |
| `vw_mqb` | Volkswagen / Audi / Skoda / Seat MQB | 500 kbit/s, założone | wsteczny, drzwi, światła, prędkość, temperatura | opendbc (MIT) |
| `vw_pq` | Volkswagen / Audi / Skoda / Seat PQ35 / PQ46 | 500 kbit/s, założone | wsteczny, drzwi, światła, prędkość, temperatura | opendbc (MIT) |
| `hyundai_kia` | Hyundai / Kia (CAN, nie CAN FD) | 500 kbit/s, założone | wsteczny, światła, prędkość | opendbc (MIT) |
| `toyota_2017` | Toyota / Lexus 2017+ | 500 kbit/s, założone | wsteczny, drzwi, światła, prędkość | opendbc (MIT) |
| `honda` | Honda / Acura | 500 kbit/s, założone | drzwi, światła, prędkość | opendbc (MIT) |
| `mazda_2017` | Mazda 2017+ | 500 kbit/s, założone | wsteczny, drzwi, prędkość, temperatura | opendbc (MIT) |
| `subaru_global` | Subaru Global platform | 500 kbit/s, założone | drzwi, światła, prędkość | opendbc (MIT) |
| `stellantis_us` | Chrysler / Jeep / Dodge / Ram | 500 kbit/s, założone | wsteczny, drzwi, prędkość | opendbc (MIT) |
| `ford_cgea12` | Ford, CGEA 1.2 body CAN (około 2011) | 125 kbit/s, założone | drzwi, światła, prędkość, temperatura | opendbc (MIT) |
| `mercedes_e350_2010` | Mercedes-Benz E 350 (2010) | 500 kbit/s, założone | drzwi | opendbc (MIT) |

„Założone” znaczy, że źródło nie podaje prędkości. Większość tych opisów pochodzi z szybkiej
magistrali przy złączu diagnostycznym albo za bramką, która często **nie** jest magistralą przy
radiu. Najpierw znajdź magistralę: [Znajdź swoją magistralę CAN](find-your-bus.md).

Prędkość jest pokazywana tylko w sprawdzeniu sygnałów w panelu; radio dostaje przyciski i drzwi.

## Radia

| Id | Ustawienie radia | Stan |
|---|---|---|
| `xp` | XP (linia canboxa Simple Soft, radia FYT) | wzorcowe, zmierzone |
| `raise` | Raise, wariant Volkswagen (ustawienie canboxa „VW Raise” w radiu) | eksperymentalne: tylko przyciski `01`..`07` i drzwi, zobacz [radios/raise-vw](https://github.com/grabowski98/ESPCanBox/blob/main/radios/raise-vw/protocol.md) |
| `none` | bez radia: bez UART, nic nie wysyła | - |

## Wybór w panelu

1. Otwórz panel, zakładka **System**, karta **Auto i radio**.
2. Wybierz auto, radio i, tylko jeśli zmierzyłeś inną, prędkość magistrali (inaczej **Jak w
   profilu auta**).
3. **Zapisz wybór**, potem **Restart**. Linia „Teraz: ...” pokazuje używany profil.

**Wróć do domyślnego** zapomina wybór: po restarcie auto i radio, dla których zbudowano obraz.

## Wybór w konsoli

```
profile                                 shows the active choice and the lists
profile set vw_mqb raise                stores a car and a radio
profile set hyundai_kia none 500000     with a bus speed in bit/s
profile default                         forgets the choice
restart                                 USB only; the panel has its own button
```

Przez kabel USB program może zrobić to samo przez `api <id> GET /api/profile` i
`api <id> POST /api/profile car=...&radio=...` ([API panelu](../reference/panel-api.md#get-apiprofile)).

## Sprawdź sygnały w aucie

Karta ma **Sprawdzenie sygnałów**: ostatnią wartość każdego sygnału aktywnego profilu i jej wiek.
Przy włączonym zapłonie:

| Zrób to | Oczekuj |
|---|---|
| otwórz i zamknij każde drzwi, potem bagażnik | **Drzwi** się zmieniają; bity 01 kierowca, 02 pasażer, 04 lewe tylne, 08 prawe tylne, 10 bagażnik |
| włącz i wyłącz światła mijania | **Światła** tak / nie |
| wrzuć wsteczny (silnik pracuje, hamulec postojowy zaciągnięty) | **Bieg wsteczny** tak |
| jedź powoli po parkingu | **Prędkość** idzie za prędkościomierzem |
| odczekaj minutę | **Temperatura zewnętrzna** zgadza się z wyświetlaczem auta |

Sygnał, który zostaje „nie widziano od startu”, znaczy, że ramki nie ma na twojej magistrali albo
prędkość jest zła. Wartość, która się zmienia, ale znaczy coś innego (inne drzwi, zła skala), to
błąd profilu: zgłoś go.

## Zgłoś poprawkę

1. Nagraj magistralę, powtarzając test, ze znacznikami: [Nagrywanie magistrali](record.md).
2. Znajdź bit, który się zmienił: [Dekodowanie ramek](decode.md).
3. Otwórz zgłoszenie albo pull request z autem (marka, model, rok), id profilu, co było źle, ramką
   i bitem, które znalazłeś, i oczyszczonym nagraniem: [Udostępnij swoje auto](contribute.md).

Zmierzona poprawka przenosi sygnał z „eksperymentalny” do „zmierzony” dla twojego auta.

## Skąd są profile

- **opendbc** (github.com/commaai/opendbc), licencja MIT, Copyright (c) 2020 Comma.ai, Inc.:
  położenia ramek i bitów z plików DBC podanych w tabeli. Wzięto tylko położenia i skale
  wymienionych sygnałów.
- **PSA-RE** (github.com/prototux/PSA-RE), Apache-2.0: ramki magistrali komfortu AEE2004.
- Linia radia `raise`: opisana własnymi słowami na podstawie publicznych opisów, zobacz
  `radios/raise-vw/protocol.md`.

Teksty licencji i informacje: `NOTICE` i `LICENSES/third-party/` w repozytorium.
