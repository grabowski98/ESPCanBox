# Podpisane wydania

> [!NOTE]
> **Tłumaczenie maszynowe, wymaga sprawdzenia**
>
> Tę stronę przetłumaczono automatycznie. Wiążący jest tekst angielski. Jak zgłosić poprawkę:
> [Tłumaczenia](../contributing/translations.md#send-your-work).

Suma kontrolna obok pliku mówi tylko, że plik pobrał się w całości: kto może podmienić plik, podmieni
też sumę. Podpis dowodzi, że dokładnie tę listę sum podpisano kluczem prywatnym opiekuna projektu.
Tego klucza nie ma w repozytorium ani na GitHubie.

> [!NOTE]
> **Od którego wydania**
>
> Wydanie jest podpisane, gdy ma plik `SHA256SUMS.sig`. Pierwsze takie to 2.5.2, starsze nie
> mają podpisu. Samo urządzenie nie sprawdza podpisu; pliki sprawdzasz na komputerze przed wgraniem.

## Sprawdź pobrane pliki {#check-a-download}

Obrazy, `SHA256SUMS` i `SHA256SUMS.sig` z jednego wydania włóż do jednego katalogu. W kopii tego
repozytorium, której ufasz:

```bash
python -I tools/release_sign.py verify DIR
```

`signature valid` i kod wyjścia 0 = pliki z listy są tymi podpisanymi. `NOT SIGNED`, `BAD SIGNATURE`
albo `CHANGED` = nie wgrywaj. Narzędzie potrzebuje Pythona i `openssl` 3 (jest w Git for Windows).
To samo samym `openssl`:

```bash
openssl dgst -sha256 -verify keys/release.pub.pem -signature SHA256SUMS.sig SHA256SUMS
sha256sum -c --ignore-missing SHA256SUMS
```

Klucz publiczny weź z kopii, którą już masz, albo porównaj ze starszą: klucz pobrany razem
z podrobionym wydaniem niczego nie dowodzi.

## Przed czym to chroni {#what-it-protects-against}

- Tak: przed podmianą plików albo sum w wydaniu, na przykład po przejęciu konta GitHub, oraz w drodze
  do Ciebie.
- Nie: przed szkodliwą zmianą, która była w kodzie albo w kompilacji już przed podpisem. Podpis mówi,
  kto wydał pliki, a nie że są bez błędów.
- Nie: przed starym wydaniem podanym jako nowe. Jego podpis pozostaje ważny, więc patrz na wersję
  w nazwie pliku.
- Nie: przed kimś z kablem USB przy płytce. Program rozruchowy układu przyjmie każdy program.

## Własne kompilacje {#your-own-builds}

Do skompilowania i wgrania własnego programu podpis nie jest potrzebny. Jeśli wydajesz własną wersję
dla innych, użyj własnych kluczy, żeby Twoi użytkownicy ufali Tobie, a nie temu projektowi:

1. Utwórz dwie pary kluczy, główną i zapasową, w katalogu poza repozytorium. Narzędzie pyta o hasło
   do każdej i odmawia zapisu w katalogu wewnątrz repozytorium:

    ```bash
    python -I tools/release_sign.py new-keys KEYDIR
    ```

2. Podmień `keys/release.pub.pem` i `keys/spare.pub.pem` na swoje. Plików `*.key.pem` nie trzymaj
   w projekcie; klucz zapasowy i kopię głównego trzymaj na pendrivie w innym miejscu.
3. Przy każdym wydaniu, na własnym komputerze i po testach: porównaj commit kompilacji, potem

    ```bash
    python -I tools/release_sign.py sign DIR --key KEYDIR/release.key.pem
    ```

    Narzędzie porównuje każdy plik z `SHA256SUMS`, pyta o hasło i zapisuje `SHA256SUMS.sig`. Ten plik
    opublikuj razem z wydaniem.

Ten sam podpis może sprawdzać aplikacja: ECDSA P-256 z SHA-256, DER, na dokładnych bajtach
`SHA256SUMS` (w Androidzie `SHA256withECDSA`). `release_sign.py public` wypisuje klucze publiczne
w base64, a w `tools/test_data/release_sig/` są pliki do testów. Taka aplikacja musi też porównać
wersję i wariant z podpisanej nazwy pliku z tym, co ma wgrać.

## Zgubiony albo skradziony klucz {#a-lost-or-stolen-key}

- **Zgubiony klucz główny albo jego hasło:** podpisuj zapasowym, wszyscy już mu ufają. Potem utwórz
  nowy zapasowy i dodaj jego część publiczną.
- **Klucz skradziony:** następne wydanie podpisz drugim kluczem, usuń plik publiczny skradzionego
  i napisz o tym w opisie wydania i w `SECURITY.md`. Starsze kopie ufają skradzionemu kluczowi do
  czasu aktualizacji.
- **Zgubione oba:** utwórz nową parę i ogłoś to; samym podpisem nikt nie odróżni jej od podrobionej.
