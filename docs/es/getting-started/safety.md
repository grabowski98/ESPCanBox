# Primero, la seguridad

> [!NOTE]
> **Traducción automática, todavía sin revisar**
>
> Esta página se ha traducido de forma automática; en caso de duda, prevalece la página en inglés.
> Para avisar de un error: [Traducciones](../../en/contributing/translations.md#send-your-work).

Lee esta página antes de compilar, flashear o conectar nada. Es corta a propósito.

## Términos usados en estas páginas {#words-used-on-these-pages}

- **el dispositivo**: la placa ESP32-S3 de este proyecto;
- **la caja** o **caja CAN**: la interfaz CAN de posventa que viene con la radio;
- **la radio**: el equipo multimedia Android del salpicadero;
- **solo escucha** (listen-only): el dispositivo recibe tramas CAN y no envía nada al bus del
  coche;
- **TWAI**: el controlador CAN integrado en el ESP32-S3;
- **SLNT**: el pin de silencio del módulo transceptor CAN; a nivel alto, su transmisor está
  desactivado;
- **BSI**: la centralita de carrocería del coche;
- **`JP1`**: un puente (jumper) de la placa prototipo en la línea TX que va al módulo CAN;
- **entorno**: un conjunto de opciones de compilación con nombre propio; determina qué puede hacer
  el programa.

En el [glosario](../../en/contributing/glossary.md) encontrarás más términos.

## Qué es este proyecto {#what-this-project-is}

- Un proyecto de aficionado que se ofrece **tal cual**, sin ninguna garantía. Lo usas bajo tu
  propia responsabilidad.
- Se desarrolló y midió en **un solo coche** (un Peugeot 508 SW de 2015) con una radio Android.
  En cualquier otro coche, todas las tramas están **sin verificar** (unverified) hasta que las
  hayas grabado tú mismo.
- **No** sirve para nada de lo que dependa la seguridad de las personas. No lo conectes a los
  frenos, la dirección, los airbags, la gestión del motor ni a ningún bus por el que circulen.
- El proyecto no tiene relación con Peugeot, Stellantis, Simple Soft, Raise, Junsun ni FYT. Sus
  nombres aparecen solo para indicar qué se ha probado.

## El dispositivo escucha por defecto {#the-device-listens-by-default}

Por el lado del coche, el dispositivo es un receptor CAN. En todas las compilaciones normales
**solo escucha**:

- el controlador TWAI funciona en modo de solo escucha (ni siquiera envía el bit de
  reconocimiento, ACK);
- el programa mantiene a nivel alto el pin `SLNT` del transceptor CAN, así que el transmisor del
  chip está desactivado;
- las compilaciones `listen`, `decoder`, `listen_wifi`, `decoder_wifi` y `listen_generic_wifi` no
  llevan ni una línea del código de transmisión (el directorio `firmware/src/can_tx/` no se
  compila; `firmware/tools/check_no_can_tx.sh` lo comprueba en los programas compilados).

> [!CAUTION]
> **Transmitir puede cambiar el estado del coche**
>
> No flashees `decoder_tx_wifi` sin haber leído
> [Transmitir en el bus CAN](../../en/safety/transmit.md) y aceptar el riesgo. Nunca envíes
> tramas que no hayas grabado en el propio coche.

Solo `decoder_tx_wifi` (y el mismo programa para la placa v2, `decoder_tx_wifi_v2`) puede
transmitir en el bus del coche, y solo después de que lo armes a propósito y reinicies el
dispositivo:

| Compilación | Tramas que puede enviar al bus del coche |
|---|---|
| todos los entornos salvo `decoder_tx_wifi` y `decoder_tx_wifi_v2` | ninguna |
| `decoder_tx_wifi` (por defecto) | solo la trama `15B`, que se comprueba solo por ID y longitud, después de `cantx on` y un reinicio |
| `decoder_tx_wifi` con `-DCAN_TX_EXPERIMENTAL=1` en tu propio `platformio_override.ini` | `15B` y, además, la trama de prueba `1A9` (solo los botones de los sensores de aparcamiento y del ángulo muerto) |

Manejar el climatizador desde la radio **no** funciona con este proyecto. Con `15B` la BSI aceptó
los ajustes (se ve en la trama `260`), pero **no se comprobó** el efecto visible en el coche. Qué
hizo cada trama en el coche de referencia: [Transmitir en el bus CAN](../../en/safety/transmit.md).

## Bloqueo por hardware en la placa prototipo {#hardware-lock-on-the-prototype-board}

La [placa prototipo](../../en/hardware/prototype-pcb.md), tal y como está en el esquema, tiene un
bloqueo por hardware: una resistencia de pull-up lleva el pin `SLNT` del módulo CAN a 3.3 V, y el
puente `JP1` queda **abierto**. Con `JP1` abierto, ningún programa puede transmitir en el bus.

La placa del propio autor se modificó más tarde para las pruebas de transmisión (`JP1` cerrado,
`SLNT` cableado a GPIO6). En una placa así, **solo el firmware** decide si el dispositivo
transmite. Deja `JP1` abierto, salvo que vayas a compilar a propósito el firmware con
transmisión.

## Antes de empezar {#before-you-start}

Estas reglas salen de cómo se construyó el propio proyecto. Síguelas en este orden.

1. **Mide antes de conectar.** Averigua qué pines llevan el CAN, qué tipo de bus es (alta
   velocidad o baja velocidad tolerante a fallos) y a qué velocidad va, con un multímetro y, mejor
   aún, con un osciloscopio o un analizador lógico. No conectes nada al bus mientras no lo sepas.
   La página [Encuentra tu bus CAN](../make-it-yours/find-your-bus.md) explica cómo.
2. **Sin resistencia de terminación.** El bus del coche ya está terminado. Desactiva la
   terminación de 120 Ω de tu módulo CAN y no añadas ninguna.
3. **Primero, escuchar.** En la mesa vale cualquier compilación de solo escucha. En un coche, usa
   `listen` o `listen_wifi` solo en el coche de referencia (Peugeot 508, perfil PSA AEE2010); en
   cualquier otro coche usa solo `listen_generic_wifi` (perfil genérico: graba tramas y no envía
   nada a la radio). Graba, decodifica y compara. Transmitir es lo último, si es que llegas a
   hacerlo.
4. **Nada de escribir en las centralitas del coche.** Este proyecto no hace diagnosis y nunca
   escribe en los módulos del coche (ni en la BSI ni en ningún otro). No añadas código de ese tipo.
5. **Una sola fuente por cable.** Usa el modo decodificador (`decoder`, `decoder_wifi`) solo con la
   caja CAN de posventa desconectada. Dos transmisores en la línea de datos de la radio, o dos
   fuentes en el cable ACC, ponen las salidas en cortocircuito.
6. **Primero en el banco, luego en el coche.** Alimenta la placa portadora desde una fuente de
   laboratorio con limitación de corriente (unos 100 mA para el primer encendido) antes de llevarla
   al coche. La placa ESP32-S3 sola, con un cable USB, no necesita fuente de laboratorio. Consulta
   [Prueba en banco](../quick-start/bench-test.md).

## 12 V y la batería {#12-v-and-the-battery}

> [!WARNING]
> **Monta la protección de entrada antes de ir al coche**
>
> En la placa prototipo, monta el diodo supresor de transitorios `D2` (SMBJ18A) y usa un
> condensador de entrada de 35 V o más antes de conectar la placa al coche. Deja los fusibles
> puestos; puentear un fusible con un cable es solo para el banco.

- El dispositivo va conectado a 12 V permanentes (como la caja CAN a la que sustituye). Entra en
  sueño profundo tras 30 s de silencio en el bus. El sueño y el consumo en sueño **no se han
  medido** todavía en el hardware. Mide el consumo en reposo del coche con y sin el dispositivo
  antes de dejarlo conectado varios días.
- Con el Wi-Fi activado, el dispositivo consume más. El firmware apaga el Wi-Fi cuando el coche
  está dormido y nadie usa el panel.

## El panel web y las actualizaciones por Wi-Fi {#the-web-panel-and-updates-over-wi-fi}

Las compilaciones `*_wifi` crean su propia red Wi-Fi con un panel web. Ten en cuenta sus límites:

- el panel usa HTTP sin cifrar; no hay más cifrado que el WPA2 de la red Wi-Fi;
- la contraseña del dispositivo es también la clave del Wi-Fi;
- las imágenes de firmware que se envían por Wi-Fi **no están firmadas**. Cualquiera que tenga la
  contraseña puede flashear otro programa. En una placa sin el bloqueo por hardware, ese programa
  podría transmitir.

Más información en la página [Modelo de seguridad](../../en/safety/security.md).

## Siguiente paso {#next}

[Qué necesitas](../../en/getting-started/requirements.md): placa, componentes y herramientas.
