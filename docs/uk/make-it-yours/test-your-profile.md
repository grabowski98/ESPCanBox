# Перевірте свій профіль

> [!NOTE]
> **Машинний переклад, ще не перевірений людиною**
>
> Цю сторінку перекладено автоматично. Якщо щось розходиться, правильною є англійська версія.
> Як надіслати виправлення: [Переклади](../../en/contributing/translations.md#send-your-work).

Перш ніж підпускати профіль до автомобіля, запустіть його на ПК. **Тест на ПК** (host test)
проганяє запис кадр за кадром через той самий код декодера, що працює на пристрої, і виводить, що
зробив би пристрій: рядки консолі, кадри для магнітоли і кожну зміну на виходах 12 V та пищалці.
Ви один раз читаєте цей вивід, звіряєте з тим, що робили в автомобілі, і зберігаєте як еталон.
Відтоді тест сам скаже, якщо якась зміна щось зламала.

Нічого не прошивається, жоден порт не відкривається. Ні плата, ні автомобіль не потрібні.

Ця сторінка продовжує посібник [Напишіть профіль автомобіля](write-a-profile.md) з вигаданим
профілем `mine`. Кожну команду справді запускали на копії репозиторію. Усі команди виконуйте з
теки `firmware` у Git Bash.

> [!TIP]
> **Спочатку — пробний прогін**
>
> Ще до того, як вписувати в `car_mine` свої кадри, можна перевірити копіювання і перейменування.
> Виконайте кроки 2–4, поки в `car_mine` ще стоять значення шаблону, а в кроці 3 вкажіть
> `run_file mine_car test_host/synthetic/example_car.log`. Вивід має закінчуватися рядками
> `example profile works on every axis` і `### code=0`. Потім переробіть профіль під свій
> автомобіль і впишіть у рядок `run_file` свій запис.

## Що вам потрібно {#what-you-need}

- Git Bash у Windows або термінал у Linux чи macOS;
- `uv`: через нього тестовий скрипт отримує компілятор C++ (пакет `ziglang`; під час першого запуску
  він завантажується, тож один раз потрібен інтернет), або вкажіть свій через `CXX=g++`.
  Подробиці: [Тести на ПК](../../en/testing/host-tests.md);
- ваш профіль у `firmware/lib/car_<name>/`;
- запис вашого автомобіля з маркерами ([Запишіть шину](record.md)), очищений через
  `python -I ../tools/sanitize_capture.py`, якщо ви збираєтеся ним ділитися
  ([Поділіться своїм автомобілем](contribute.md)).

## Крок 1: покладіть запис на місце {#step-1-put-the-recording-in-place}

| Запис | Куди |
|---|---|
| справжній запис вашого автомобіля | `firmware/test_data/captures/`, плюс один рядок у тамтешньому `README.md` (що це, як записано, який тест його використовує) |
| кадри, написані вручну, щоб перевірити певний випадок | `firmware/test_host/synthetic/`, з коментарем угорі про те, що кадри вигадані |

Формат звичний: `(seconds) can0 ID#DATA`. Рядки, які не є кадрами CAN (коментарі, рядки UART),
тест пропускає. Написані вручну файли для тестів профілю кладіть у `test_host/synthetic/`, а не в
`test_data/synthetic/`: та тека — для `can_diff.py`.

Файл, написаний вручну, — добрий початок, бо ви точно знаєте, що має статися. Файл із посібника,
`test_host/synthetic/mine_car.log`, починався так (навчальний автомобіль зі сторінки
[Напишіть профіль](write-a-profile.md); у репозиторії цього файлу немає, тож напишіть свій):

```text
# Invented frames for the "mine" profile (tutorial). Not a real car.
# 2C0 = ignition / reverse, 1F0 = buttons + knob, 350 = rear parking, 2C8 = lights
(0.000000) can0 2C0#00000000
(0.200000) can0 2C0#00010000
(0.400000) can0 2C0#00020000
(0.600000) can0 1F0#01000000
(0.700000) can0 1F0#01000000
```

## Крок 2: скопіюйте приклад тесту {#step-2-copy-the-example-test}

Профіль-шаблон має власний тест — `firmware/test_host/example_car.cpp`. Скопіюйте його, перебуваючи
в теці `firmware`:

```bash
cp test_host/example_car.cpp test_host/mine_car.cpp
```

Потім змініть у `mine_car.cpp` чотири речі:

1. `#include "profile_example.h"` замініть на `#include "profile_mine.h"`;
2. усі `kCarExample` замініть на `kCarMine` (шість разів у чотирьох рядках; найпростіше —
   «знайти і замінити»);
3. текст підказки `example_car <capture.log>` замініть на `mine_car <capture.log>` (у коментарі
   вгорі і в рядку `fprintf`);
4. останню перевірку — рядок, що починається з `const bool ok =`. Вона вимагає, щоб **кожен**
   вихід щось зробив. Частини такі: `r.accMs` = ACC, `r.illMs` = світло, `r.revMs` = задня
   передача, `r.toneMs` = пищалка, `r.uartFrames` = кадри для магнітоли, `d.haveLastKey()` = хоча б
   одна кнопка. Приберіть те, чого у вашому профілі немає. Профіль без парктроніків не пройде
   `r.toneMs > 0`, і тест завершиться з кодом виходу 1. Готові рядки:
    - лише запалювання і кнопки:
      `const bool ok = r.accMs > 0 && r.uartFrames > 0 && d.haveLastKey();`
    - лише запалювання: `const bool ok = r.accMs > 0;`

    Текст `example profile works on every axis` можна не чіпати: це просто підпис.

## Крок 3: додайте тест до тестового скрипта {#step-3-add-the-test-to-the-test-script}

Відкрийте `firmware/tools/run_host_tests.sh` і знайдіть блок, що закінчується на
`finish example_car`. Одразу після нього додайте свій тест:

```bash
# My car profile
# shellcheck disable=SC2086
build mine_car $S38_LIBS profile_mine.cpp
rm -f "$OUT/mine_car.actual.txt"
run_file mine_car test_host/synthetic/mine_car.log
finish mine_car
```

`build` компілює ваш тест разом із декодером, його бібліотеками і файлом вашого профілю.
`$S38_LIBS` — перелік файлів декодера, потрібних тесту; залиште його як є. `run_file` запускає тест
на вказаному файлі, шлях — відносно `firmware/`. Для запису з `test_data/captures/` вкажіть цей
шлях.

## Крок 4: перший запуск, прочитайте вивід, збережіть еталон {#step-4-first-run-read-the-output-store-the-reference}

Запустіть усі тести на ПК (`cd firmware` потрібен, лише якщо ви зараз у теці репозиторію):

```bash
cd firmware
bash tools/run_host_tests.sh
```

Має бути так: усі наявні тести виводять `OK`, а ваш зупиняє скрипт, бо еталона для нього ще немає:

```text
OK     example_car
FAIL   mine_car: no reference test_host/expected/mine_car.txt
```

Вивід тепер лежить у `firmware/.build_host/mine_car.actual.txt`. **Прочитайте його** і порівняйте з
тим, що ви робили в автомобілі (або записали у файл). Справжній тест — саме це; збережений файл
лише повторюватиме його надалі. Уривок із прогону посібника:

```text
### mine_car test_host/synthetic/mine_car.log
profile mine: 500000 bit/s, 4 key rows, 1 knob(s), txAllow 0
     0 outputs acc=0 ill=0 rev=0 tone=0 continuous=0
console [car] acc=1
   200 radio 2E EA 02 01 0A 08
   200 outputs acc=1 ill=0 rev=0 tone=0 continuous=0
console [key] code=14 state=1
   600 radio 2E 20 02 14 01 C8
console [key] code=14 state=2
   800 radio 2E 20 02 14 02 C7
...
console [park] rear=4 front=0 sound=1 rear interval=0x00 zones rear 707 front 777
  1600 radio 2E 32 07 02 05 00 05 05 05 05 AB
  1600 outputs acc=1 ill=1 rev=1 tone=1 continuous=1
...
frames=21 uart_bytes=106 uart_frames=13 acc_ms=3101 ill_ms=1001 rev_ms=800 tone_ms=390 keys_dropped=0
example profile works on every axis
### code=0
```

Як це читати:

| Рядок | Що означає |
|---|---|
| `profile mine: ...` | що є у вашому профілі: швидкість, кількість рядків кнопок і регуляторів, список для передачі (для власного профілю завжди 0) |
| `console ...` | рядок, який пристрій вивів би в USB-консоль |
| `200 radio 2E EA ...` | кадр для магнітоли на 200 ms (час за годинником запису). `EA` = живлення ввімкнено, `20` = кнопка, `32` = парктроніки, `3E` = прапорець перешкоди. Див. [Протокол XP](../../en/reference/xp-protocol.md) |
| `outputs acc=1 ill=0 rev=0 tone=0 continuous=0` | зміна на виходах 12 V (ACC, підсвічування, задній хід) або на пищалці |
| `[key] code=14 state=1` | кнопка з кодом магнітоли `14` (гучність +): 1 — натиснуто, 2 — утримується, 0 — відпущено |
| останні рядки | підсумки в мілісекундах і ваша перевірка `ok` |

Що варто перевірити у своєму виводі:

- ACC вмикається вашим кадром увімкнення запалювання і вимикається через 2.5 s після вимкнення
  запалювання. В уривку він так і не вимикається, бо відтворення закінчується через 1 s після
  останнього кадру.
- Вихід підсвічування вимикається через 1 s після останнього кадру світла (у прогоні посібника:
  кадр світла на 1100 ms, `ill=0` на 2101 ms). Якщо ваш автомобіль повторює кадр світла, такого
  не буде.
- Кожна кнопка дає `state=1`, потім, поки її тримають, кожні 200 ms `state=2`, потім `state=0`.
- Пищалка вмикається з першою зоною, меншою за 7, і стає суцільною лише з інтервалом `0x00`.
- Кнопка дає не той код, на який ви чекали: див. [Зіставте кнопки з магнітолою](radio-mapping.md).
  Типові перепризначення беруться з профілю автомобіля; у профілі-прикладі їх немає, тому тест
  прикладу показує SRC як `code=21 state=1`, надісланий без змін.

> [!WARNING]
> **Збережений `### code=1` теж проходить як OK**
>
> Скрипт лише порівнює вивід зі збереженим файлом. На збереженому `### code=1` він не зупиняється.
> Перш ніж копіювати, перевірте останні рядки (пункт 1 нижче), інакше тест проходитиме, хоча
> насправді провалився.

Коли вивід правильний, збережіть його як еталон:

1. Перевірте два останні рядки `.build_host/mine_car.actual.txt`. Там має бути
   `example profile works on every axis` і `### code=0`.
2. Якщо бачите `FAIL: an axis of the example profile did nothing` і `### code=1`, виправте рядок
   `const bool ok =` (крок 2, пункт 4) і запустіть скрипт ще раз.
3. Скопіюйте файл і знову запустіть скрипт:

```bash
cp .build_host/mine_car.actual.txt test_host/expected/mine_car.txt
bash tools/run_host_tests.sh
```

Має бути: `OK     mine_car` і `All tests match the references.`

> [!WARNING]
> **Не використовуйте для цього `--record-golden`**
>
> `bash tools/run_host_tests.sh --record-golden` заново записує еталони **всіх** тестів, разом із
> golden-файлами еталонного автомобіля. Запускайте його, лише якщо ви навмисно змінили поведінку і
> перевірили кожну відмінність. Для одного нового тесту скопіюйте його файл, як показано вище.

## Швидший цикл для одного тесту {#a-faster-loop-for-one-test}

У прогоні посібника повний скрипт працював 30–50 секунд. Поки ви доводите профіль, можна
компілювати й запускати лише свій тест. Спочатку один раз запустіть повний тестовий скрипт: він
завантажує компілятор у кеш `uv`, а команда нижче бере його з цього кешу (`--offline`). З теки
`firmware`, у Git Bash:

```bash
LIBS="vehicle_settings.cpp radio_commands.cpp can_tx_gate.cpp settings_changer.cpp car_state.cpp decoder.cpp candump.cpp psa_frames.cpp xp_protocol.cpp xp_keys.cpp xp_keys_custom.cpp xp_parking.cpp xp_car.cpp psa_signals.cpp xp_signals.cpp radio_session.cpp power_policy.cpp parking_beeper.cpp xp_settings.cpp profile_psa_aee2010.cpp tx_allowlist.cpp protocol_xp.cpp profile_generic.cpp profile_mine.cpp vehicle_signals.cpp"
SRCS=""; for f in $LIBS; do SRCS="$SRCS $(ls lib/*/$f)"; done
INC=""; for d in lib/*/; do INC="$INC -I ${d%/}"; done
mkdir -p .build_host
uvx --offline --from ziglang python -I -m ziglang c++ -std=c++17 -O1 -Wall $INC -I include \
    test_host/mine_car.cpp $SRCS -o .build_host/mine_car.exe < /dev/null
./.build_host/mine_car.exe test_host/synthetic/mine_car.log
```

Перелік файлів той самий, що й `$S38_LIBS` у тестовому скрипті, плюс ваш профіль і
`vehicle_signals.cpp`. Якщо перелік у скрипті зміниться, скопіюйте його звідти. Перш ніж будь-чим
ділитися, проженіть повний скрипт.

## Запустіть також перевірку шарів {#also-run-the-layering-check}

```bash
python -I tools/check_layering.py
```

Вона перевіряє, що ваш профіль не підключає нічого з протоколу магнітоли, з `src/` чи з фреймворку
Arduino і що жодна назва заголовного файлу не повторюється. У прогоні посібника вона показала
`car_mine` серед бібліотек і завершилася рядком `Layering OK.`

## Чого цей тест не покриває {#what-this-test-does-not-cover}

- Код у `firmware/src/` (драйвер CAN, UART, виходи 12 V, звук) на ПК не виконується. Справжнє
  залізо вперше перевіряється на [стенді](../quick-start/bench-test.md).
- Часові параметри справжньої шини: відтворення йде кроками по 1 ms і не губить кадрів.
- Чи правильно ви декодуєте свій автомобіль. Тест показує лише те, що ваш профіль робить із
  кадрами. Саме тому ви звіряєте вивід зі своїми маркерами, перш ніж його зберегти.

Далі: [Зіставте кнопки з магнітолою](radio-mapping.md).
