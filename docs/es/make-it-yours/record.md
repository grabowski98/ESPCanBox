# Graba el bus

> [!NOTE]
> **Traducción automática, pendiente de revisión**
>
> Esta página es una traducción automática. En caso de duda, la que vale es la versión en inglés.
> Si encuentras un error, mira [cómo enviar una corrección](../../en/contributing/translations.md#send-your-work).

Una grabación (o captura) es un archivo de texto con todas las tramas CAN que vio el dispositivo,
en orden y con su hora. La haces mientras manipulas cosas en el coche: pulsar un botón, abrir una
puerta, meter la marcha atrás. Después buscas los bits que cambiaron en esos momentos
([Decodifica tramas](decode.md)).

Antes necesitas lo que averiguaste en [Encuentra tu bus](find-your-bus.md): los cables, el tipo de
bus y la velocidad.

> [!CAUTION]
> **Graba con una compilación de solo escucha**
>
> Usa `listen_generic_wifi` o el sniffer independiente de `extras/sniffer/`. Los dos solo
> escuchan. No grabes un coche desconocido con una compilación que pueda transmitir.

## El formato {#the-format}

Un evento por línea, con el mismo formato en todo el proyecto:

```
(416.094276) can0 532#0800000000000000      CAN frame: time in s, interface, ID#DATA
(12.346900) uartA FD04021117                UART bytes (only the sniffer's recorder variant)
# STEP 3 19:06:41.149 Volume + three times   comment line: a marker
# stat rx=30529 ...                          comment line: statistics
```

Las líneas que empiezan por `#` son comentarios. Algunos comentarios son **marcadores**: líneas que
añades durante la grabación, justo cuando empiezas una acción. Gracias a los marcadores, una
grabación es fácil de decodificar. Cada herramienta escribe los suyos:

| Herramienta | Línea de marcador |
|---|---|
| `record.py` | `# MARKER n (time) computer clock HH:MM:SS: text` |
| `record_serial.py` (sniffer) | `# STEP n HH:MM:SS.mmm text` (Intro), `# MARK d HH:MM:SS.mmm` (una cifra del `1` al `9` + Intro) |

Más sobre el formato: [Grabaciones del coche](../../en/testing/captures.md).

## Elige una herramienta {#choose-a-tool}

- Usa `firmware/tools/record.py` si tienes el dispositivo con `listen_generic_wifi` y un portátil
  conectado a su Wi-Fi. El archivo se guarda en una carpeta `logs` junto a la del repositorio.
- Usa `extras/sniffer/record_serial.py` si tienes la placa sniffer independiente conectada por USB.
  El archivo se guarda en la carpeta que indiques con `--out`.
- Usa `dump` en la consola USB solo para echar un vistazo rápido: no escribe marcadores.

## Planifica antes los pasos {#plan-the-steps-first}

Escribe los pasos antes de sentarte en el coche. Un buen plan:

- **Empieza con unos segundos sin hacer nada**, para que la grabación muestre el coche en reposo.
- **Una acción por paso.** «Subir volumen» y «bajar volumen» son dos pasos.
- **Repite cada acción tres veces**, con una pausa de 2 a 3 segundos. Un bit que cambia tres veces
  es tu señal. Un bit que cambia continuamente es un contador o ruido.
- **Pon el marcador justo antes de la acción**, no después.
- **Anota el estado del coche** al principio de cada paso: contacto, motor, puertas, qué muestra la
  radio.

Tienes un plan de ejemplo en inglés en `extras/sniffer/scenarios/example_buttons.txt`. Empieza así:

```
START: ignition off, key out, radio off, wait 10 s
Insert the key, ignition on (engine off), wait until the radio has started, then 10 s
Steering wheel: volume + three times, every 2 s
Steering wheel: volume - three times, every 2 s
```

Las grabaciones del coche de referencia de `firmware/test_data/captures/` se hicieron con planes
como este. Sus líneas de paso están en polaco (`# KROK n` = «paso n») y se han dejado tal cual se
grabaron.

## Graba por Wi-Fi con `record.py` {#record-over-wi-fi-with-recordpy}

1. Compila y flashea `listen_generic_wifi` con la velocidad que encontraste: desde la carpeta
   `firmware`, `uvx platformio run -e listen_generic_wifi -t upload`
   ([Flashear el firmware](../quick-start/flash.md)).
2. Conecta el dispositivo al coche ([Conexión CAN](../../en/install-in-car/can-connection.md)).
3. Conecta un portátil a la red Wi-Fi del dispositivo ([Primer arranque](../quick-start/first-boot.md)).
   Usa el portátil con batería o alimentado desde el coche.
4. Desde la carpeta del repositorio, ejecuta:

    ```
    python -I firmware/tools/record.py
    ```

    La dirección por defecto es `10.50.8.1`. Si es otra, pásala como primer argumento.
5. Cuando te la pida, escribe la contraseña del dispositivo. Es la misma que la clave de la Wi-Fi;
   puedes verla con `wifi showpass` en la consola USB ([Primer arranque](../quick-start/first-boot.md)).
   No se muestra en pantalla ni se guarda.
6. Espera a que salga `[ok] connected, recording`. El script muestra los nombres de dos archivos:
   uno con las tramas CAN y otro con las líneas de consola del dispositivo.
7. En cada paso: escribe un texto corto (por ejemplo `volume up 3x`), pulsa Intro y luego haz la
   acción.
8. Escribe `q` y pulsa Intro para parar.

`record.py` solo lee del dispositivo. No envía comandos ni cambia nada. Las tramas `336`, `3B6` y
`2B6` se escriben como `# masked`, porque en el coche de referencia llevan el VIN. En tu coche el
VIN puede ir en otras tramas: localízalas antes de compartir nada ([Comparte tu coche](contribute.md)).

> [!WARNING]
> **`record.py` siempre oculta `336`, `3B6` y `2B6`**
>
> En otro coche, estos tres ID pueden llevar señales normales, y el script no tiene ninguna opción
> para conservarlos. Si no encuentras una señal, haz una grabación con el sniffer o con `dump`: los
> dos conservan todas las tramas, así que limpia ese archivo antes de compartirlo.

Si se corta la conexión Wi-Fi, el script sigue intentándolo. Las tramas que el dispositivo no pudo
entregar quedan anotadas como `# lost N frames`. El dispositivo guarda en memoria unos 9 s de
tramas, así que en los cortes breves no se pierde nada.

> [!NOTE]
> **No grabes desde el panel del navegador**
>
> La vista CAN del panel web solo graba mientras su pestaña está visible en el navegador. Cuando el
> autor cambió a otra pestaña durante una grabación en el panel, se perdieron 26 593 tramas
> (medido: la línea `# zgubiono 26593 ramek`, «se perdieron 26593 tramas» en polaco, en
> `centralka_can_20261117_184411.log`). Usa `record.py`.

## Graba por USB con el sniffer {#record-over-usb-with-the-sniffer}

El sniffer es un pequeño programa independiente para una placa ESP32-S3 con un módulo transceptor
CAN y sin ningún cable de transmisión. La compilación, el cableado y el comando para grabar están
en `extras/sniffer/README.md`. En resumen:

```
uv run --with pyserial python -I extras/sniffer/record_serial.py COM7 --scenario extras/sniffer/scenarios/example_buttons.txt
```

Ejecútalo desde la carpeta del repositorio. Cambia `COM7` por tu puerto; lo puedes ver con
`uvx platformio device list`. El script muestra el siguiente paso del escenario. Pulsa Intro
cuando empieces ese paso.

## Cómo obtienen su hora los marcadores {#how-markers-get-their-time}

Una línea de comentario no tiene hora propia. La herramienta de decodificación
([Decodifica tramas](decode.md)) asigna a cada marcador la hora de la primera trama CAN que viene
después. Un marcador de `record.py` lleva entre paréntesis la hora del dispositivo, y en ese caso
se usa esa.

Esto importa cuando el bus está dormido. En la grabación de referencia `can_20261110_190421.log`,
el bus estuvo en silencio durante los dos primeros pasos («inicio, esperar 10 s» y «poner el
contacto»). Los dos marcadores recibieron la misma hora, la del momento en que despertó el bus:

```
    1  line     21     397.922 s  # KROK 1 19:04:37.265 START: zaplon OFF, kluczyk wyjety, drzwi zamkniete, czekaj 10 s (magistrala w spoczynku)
    2  line     39     397.922 s  # KROK 2 19:04:54.247 Wloz kluczyk i wlacz zaplon (bez odpalania), czekaj 10 s
```

Así que, para «poner el contacto», fíjate en las primeras tramas de la grabación, no en un cambio
cerca del marcador.

## Después de grabar {#after-the-recording}

- Revisa los números que muestra el script al final: tramas, marcadores, tramas perdidas.
- Abre el archivo con un editor de texto y lee las líneas de comentario. Los textos de tus
  marcadores se copian tal cual en el archivo: no escribas en ellos nada privado.
- Conserva el archivo original y trabaja sobre una copia.
- Antes de compartir una grabación con otras personas, quita el VIN y revisa el archivo
  ([Comparte tu coche](contribute.md)).

Siguiente: [Decodifica tramas](decode.md).
