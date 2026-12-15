<!-- Nombre del proyecto: "project_name" en project.json. tools/set_project_name.py --apply reescribe la línea de título ("# ...") bajo el logotipo. El logotipo es un dibujo: ninguna herramienta lo reescribe; el logotipo animado de la cabecera se genera a partir de él con tools/make_logo_animation.py (docs/en/contributing/brand.md). -->
<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/assets/brand/logo-animated.svg">
    <source media="(prefers-color-scheme: light)" srcset="docs/assets/brand/logo-animated.svg">
    <img src="docs/assets/brand/logo-transparent.svg" alt="Logotipo del proyecto: una pantalla de matriz de puntos con el nombre del proyecto" width="527">
  </picture>
</p>

# ESPCanBox

Un dispositivo abierto basado en ESP32-S3 que se conecta entre el bus CAN del coche y una radio
Android, y que puede sustituir a la caja CAN (la interfaz CAN de posventa) que viene con la radio.

[English](README.md) | [Polski](README.pl.md) | [Deutsch](README.de.md) | Español | [Русский](README.ru.md) | [Українська](README.uk.md)

<p align="center">
  <a href="hardware/board-v2/photos/board-v2_angle.jpg"><img src="hardware/board-v2/photos/board-v2_angle.jpg" alt="Assembled ESPCanBox board v2, angled view" width="600"></a>
  <br>
  <a href="hardware/board-v2/photos/board-v2_top.jpg"><img src="hardware/board-v2/photos/board-v2_top.jpg" alt="Board v2, top" width="290"></a>
  <a href="hardware/board-v2/photos/board-v2_bottom.jpg"><img src="hardware/board-v2/photos/board-v2_bottom.jpg" alt="Board v2, bottom" width="290"></a>
  <br>
  <sub>Placa v2, montada y probada en un coche. Más: <a href="hardware/board-v2/">hardware/board-v2</a></sub>
</p>

> [!NOTE]
> **Traducción automática, todavía sin revisar.** Este archivo es una traducción de
> [README.md](README.md); en caso de duda, prevalece el texto en inglés. Para avisar de un error:
> [Traducciones](docs/en/contributing/translations.md#send-your-work).

> [!WARNING]
> **Proyecto de aficionado que se ofrece TAL CUAL (AS IS), sin ninguna garantía.** Lo usas bajo
> tu propia responsabilidad y en tu propio coche.
>
> - De fábrica el dispositivo **solo escucha** el bus del coche. Para transmitir hace falta una
>   compilación aparte (`decoder_tx_wifi`) y armarla a mano. Lee
>   [Transmitir en el bus CAN](docs/en/safety/transmit.md) antes de compilarla.
> - No lo uses para nada que afecte a la seguridad (frenos, dirección, airbags, luces obligatorias
>   por ley). No está diseñado ni probado para eso.
> - El firmware y la placa se desarrollaron y midieron en **un solo** coche con **una sola** radio.
>   Ningún otro coche se ha probado.
> - Este proyecto no tiene relación con Peugeot, Stellantis, Simple Soft, Raise, Junsun ni FYT,
>   ni cuenta con su respaldo. Sus nombres se citan solo para indicar qué se ha probado.

## Capturas de pantalla

<table>
  <tr>
    <td align="center" valign="top" width="50%"><a href="docs/assets/screenshots/panel-dashboard.png"><img src="docs/assets/screenshots/panel-dashboard.png" alt="Resumen, motor en marcha, sensores delanteros pitando" width="250"></a><br><sub>Resumen: estado del coche y sensores de aparcamiento</sub></td>
    <td align="center" valign="top" width="50%"><a href="docs/assets/screenshots/panel-can.png"><img src="docs/assets/screenshots/panel-can.png" alt="Pestaña CAN: tabla de tramas y vista previa en vivo de una grabación" width="250"></a><br><sub>Pestaña CAN: tramas en vivo</sub></td>
  </tr>
  <tr>
    <td align="center" valign="top" width="50%"><a href="docs/assets/screenshots/panel-radio-keymap.png"><img src="docs/assets/screenshots/panel-radio-keymap.png" alt="Editor de reasignación de botones con los cambios por defecto y el último botón pulsado" width="250"></a><br><sub>Pestaña Radio: reasignación de botones</sub></td>
    <td align="center" valign="top" width="50%"><a href="docs/assets/screenshots/panel-system-firmware-wizard.png"><img src="docs/assets/screenshots/panel-system-firmware-wizard.png" alt="Asistente de actualización: un archivo de decodificador para un dispositivo solo de escucha necesita una marca explícita" width="250"></a><br><sub>Actualización de firmware desde el navegador</sub></td>
  </tr>
</table>

Todas las pantallas, con lo que significa cada una: [Recorrido por el panel](docs/en/reference/panel-tour.md) (en inglés). Las imágenes salen del simulador del dispositivo, no de un coche.

## Para quién es

Para aficionados que saben soldar una placa pequeña, manejan un multímetro y pueden compilar un
firmware con PlatformIO (las guías muestran cada comando). Lo que consigues depende de tu coche y
de tu radio:

- **Peugeot 508 SW (PSA AEE2010) con una radio Android que usa el protocolo «XP»:** el
  dispositivo puede sustituir a la caja CAN: botones, sensores de aparcamiento, ordenador de a
  bordo y alimentación de la radio.
- **Cualquier otro coche:** escucha y graba el bus CAN (compilación `listen_generic_wifi`); luego
  decodifícalo y escribe tu propio perfil de coche con las guías
  [Adáptalo a tu coche](docs/es/make-it-yours/porting-checklist.md). No se envía nada a la radio
  mientras no exista tu perfil.
- **Cualquier otra radio:** de momento «XP» es el único protocolo de radio. Para otra radio hace
  falta añadir un protocolo nuevo al firmware ([Asigna la radio](docs/es/make-it-yours/radio-mapping.md)).

## Qué hace

- **Escucha el bus CAN del coche** y nunca transmite en las compilaciones estándar. Solo la
  compilación aparte `decoder_tx_wifi` lleva código de transmisión; un script lo comprueba
  después de cada compilación.
- **Emite los pitidos de los sensores de aparcamiento** por su propio altavoz pequeño.
- **Se comunica con la radio** en modo decodificador, igual que la caja CAN: botones del volante
  y de la consola central, pantalla de los sensores de aparcamiento, ordenador de a bordo,
  temperatura exterior, estado del climatizador, puertas y ajustes del vehículo.
- **Conmuta tres líneas de 12 V** para la radio en modo decodificador: ACC (alimentación de la
  radio), iluminación y marcha atrás.
- **Panel web** a través de su propia red Wi-Fi: estado, tramas CAN en directo, consola, grabación
  y actualización del firmware. Idiomas del panel: inglés, polaco, alemán, español, ruso y
  ucraniano (los cuatro últimos son traducciones automáticas pendientes de revisión).
- **Consola USB** con un formato de línea fijo que las herramientas pueden leer
  (consulta [Consola](docs/en/reference/console.md)).
- **Perfiles de coche y protocolos de radio que se eligen al compilar:** `psa_aee2010` (coche de
  referencia) o `generic` (cualquier coche, solo escucha); protocolo de radio `XP` o `NONE`. En
  `firmware/lib/car_example` tienes una plantilla para tu propio coche (consulta
  [Escribe un perfil de coche](docs/es/make-it-yours/write-a-profile.md)).
- **Pruebas de toda la lógica en tu ordenador**, con grabaciones del coche y sin hardware
  (consulta [Pruebas en el ordenador](docs/en/testing/host-tests.md)).
- **Compilación opcional con transmisión** (`decoder_tx_wifi`): de serie solo puede enviar una
  trama, la petición de ajustes del vehículo `15B` (que solo se comprueba por ID y longitud), y
  únicamente después de armarla. La trama de prueba `1A9` solo existe en una compilación
  con `-DCAN_TX_EXPERIMENTAL=1`. Manejar el climatizador desde la radio de esta forma **no**
  funcionó. Detalles: [Transmitir en el bus CAN](docs/en/safety/transmit.md).

Estado de la versión 2.0.0: el firmware de este repositorio es una reorganización de la versión
que funcionaba antes en el coche de referencia; compila, pasa las pruebas en el ordenador y se
probó en banco en una placa ESP32-S3-WROOM-1-N16R8. Se probó en un coche el 20-11-2026, incluidos
el sueño profundo y el despertar desde el bus; las protecciones de la transmisión (tras poner el
contacto, durante el arranque del motor, con la marcha atrás) solo están cubiertas por las pruebas
en el ordenador. Detalles: [CHANGELOG.md](CHANGELOG.md).

## Coches compatibles

| Coche | Perfil de firmware | Estado |
|---|---|---|
| Peugeot 508 SW, 2015 (PSA AEE2010) | `psa_aee2010` | medido en un coche |
| cualquier coche | `generic` (compilación `listen_generic_wifi`) | solo escucha: graba tramas, no envía nada a la radio, salidas de 12 V apagadas |

En el coche de referencia, el bus que llega a la radio va a 125 kbit/s (medido). Por sus tensiones
parece un CAN de baja velocidad tolerante a fallos (low-speed fault-tolerant): CANH unos 0.65 V y
CANL unos 4.5 V de media con el contacto puesto. Todavía no se ha confirmado con un osciloscopio.
Detalles: `vehicles/peugeot-508-sw-2015/README.md` y `vehicles/SUPPORTED.md`.

## Radios compatibles

| Protocolo de radio | Firmware | Estado |
|---|---|---|
| «XP» (protocolo de la caja CAN Simple Soft, radio Android de la plataforma FYT, perfil CAN «XP Simple Soft -> Peugeot 508 -> Type 2») | `-DRADIO_PROTOCOL=XP` | medido en una radio (grabaciones UART de la caja y de la radio) |
| sin radio | `-DRADIO_PROTOCOL=NONE` | no se envía nada por la UART |

Descripción del protocolo, elaborada solo a partir de grabaciones: `radios/xp-simple-soft/protocol.md`.

## Inicio rápido

Con esto pones el dispositivo en marcha en tu mesa, sin coche. Necesitas una placa ESP32-S3 con
16 MB de flash y 8 MB de PSRAM (N16R8) y un cable USB. Guía completa:
[Inicio rápido](docs/es/quick-start/flash.md).

1. **Lee [Seguridad](docs/es/getting-started/safety.md).** No conectes nada al coche antes.
2. **Instala las herramientas.** Instala [uv](https://docs.astral.sh/uv/); con él se ejecuta
   PlatformIO sin tener que instalarlo aparte. Git for Windows (Git Bash) no hace falta para
   flashear: lo necesitas para las pruebas en el ordenador y para las páginas de «Adáptalo a tu
   coche» (tu propio coche o tu propia radio).
3. **Compila y flashea la versión de solo escucha con panel web.** Escribe esto en la carpeta
   raíz del repositorio (en Windows, en PowerShell):

   ```
   uvx platformio run -d firmware -e listen_wifi -t upload
   ```

4. **Abre la consola USB** (115200 baudios), por ejemplo con
   `uvx platformio device monitor -d firmware`. Lo que tecleas no aparece en pantalla; pulsa Intro
   después de cada comando. Escribe `ver`, luego `stat`, luego `wifi` (nombre de la red) y
   `wifi showpass` (contraseña). Que la contraseña no aparezca en ningún registro que compartas.
5. **Abre el panel.** Conecta un móvil o un portátil a la red Wi-Fi del dispositivo (su nombre lo
   muestra `wifi`), abre `http://10.50.8.1` e inicia sesión con esa contraseña. El idioma se elige
   en la pantalla de inicio de sesión.

Para un coche distinto del de referencia, usa más adelante `listen_generic_wifi`.

Siguiente paso: [Prueba en banco](docs/es/quick-start/bench-test.md); después,
[Adáptalo a tu coche](docs/es/make-it-yours/porting-checklist.md) si tienes otro coche, o
[Instalación en el coche](docs/en/install-in-car/checklist.md) si tienes el coche de referencia.

¿Todavía no tienes placa? El simulador del dispositivo ejecuta el panel en tu ordenador con una
grabación:
`python -I firmware/tools/mock_device.py firmware/test_data/captures/can_20261111_191045.log`
(en Linux y macOS: `python3`; consulta [Primer arranque](docs/es/quick-start/first-boot.md)).

## Documentación

- [Presentación](docs/es/index.md) y [Cómo funciona](docs/en/getting-started/how-it-works.md)
- [Seguridad](docs/es/getting-started/safety.md), [Transmitir en el bus CAN](docs/en/safety/transmit.md),
  [Modelo de seguridad](docs/en/safety/security.md)
- [Hardware](docs/en/hardware/overview.md): placa prototipo, lista de componentes, caja, cableado
- [Adáptalo a tu coche](docs/es/make-it-yours/porting-checklist.md): graba, decodifica y añade tu
  propio coche
- [Referencia](docs/en/reference/architecture.md): protocolo, consola, API del panel, pines
- [Solución de problemas](docs/en/troubleshooting/index.md) y [Preguntas frecuentes](docs/en/troubleshooting/faq.md)

La documentación se lee mejor como sitio web generado, con menú, buscador y selector de idioma.
Para verla en tu ordenador, ejecuta esto en la carpeta raíz del repositorio y abre
http://127.0.0.1:8000:

```
uvx --from mkdocs-material==9.8.1 --with mkdocs-static-i18n==1.3.1 mkdocs serve
```

La dirección del sitio en internet se añadirá aquí cuando se publique. Los archivos de `docs/`
también se pueden leer directamente en GitHub; allí funcionan igualmente todos los enlaces entre
ellos.

## Idiomas

- Documentación: inglés (`docs/en/`, la versión que manda). Traducciones automáticas, todavía sin
  revisar: [Polski](docs/pl/index.md) (todas las páginas), [Deutsch](docs/de/index.md),
  [Español](docs/es/index.md), [Русский](docs/ru/index.md), [Українська](docs/uk/index.md)
  (13 páginas cada una); si falta una página, se muestra la inglesa. Cómo ayudar:
  [Traducciones](docs/en/contributing/translations.md).
- Panel web: en, pl, de, es, ru, uk en `firmware/web/i18n/`.
- Consola USB, comandos de consola y códigos de la API: solo en inglés, a propósito (los leen
  herramientas).

## Contribuir

Consulta [CONTRIBUTING.md](CONTRIBUTING.md), [CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md) y
[ROADMAP.md](ROADMAP.md). Problemas de seguridad: [SECURITY.md](SECURITY.md). Cambios:
[CHANGELOG.md](CHANGELOG.md).

Es un proyecto de aficionado. Las preguntas y los pull requests son bienvenidos, pero no se
promete ninguna respuesta ni arreglo en ningún plazo.

## Licencias

- código: Apache-2.0 ([LICENSE](LICENSE), [NOTICE](NOTICE));
- documentación e imágenes: CC BY 4.0 ([LICENSE-docs](LICENSE-docs));
- hardware (archivos de KiCad, caja): CERN-OHL-S-2.0 ([LICENSE-hardware](LICENSE-hardware)).

Qué licencia cubre cada archivo:

| Licencia | Archivos |
|---|---|
| Apache-2.0 | `firmware/` (con el panel web, los datos de prueba y las grabaciones), `tools/`, el código de `extras/`, `vehicles/*/*.dbc`, `hardware/prototype-v1/enclosure/gen_enclosure.py`, los archivos de compilación y de CI, y cualquier archivo que no aparezca en las dos filas siguientes |
| CC BY 4.0 | `docs/`, todos los archivos Markdown (`*.md`), los logotipos (`docs/assets/brand/`, `hardware/brand/`), las fotos, capturas de pantalla, renders y dibujos |
| CERN-OHL-S-2.0 | en `hardware/prototype-v1/`: los archivos de KiCad, los PDF y los archivos de impresión, `bom.csv` y los modelos de la caja (STL) |

**Licencia de cada archivo.** Los archivos no llevan una cabecera de licencia propia. A un archivo
sin cabecera propia se le aplica la tabla anterior; un archivo que indica su propia licencia se
rige por ella. Las partes de otros proyectos que incluye una imagen de firmware (el núcleo Arduino
para ESP32, bajo LGPL-2.1-or-later; ESP-IDF y sus componentes; las bibliotecas de ejecución del
compilador) figuran con su licencia y su enlace en [NOTICE](NOTICE). Cada archivo de versión
publicada incluye los textos de las licencias, NOTICE y una nota sobre dónde conseguir el código
fuente de esa versión exacta ([LICENSES/](LICENSES/THIRD-PARTY.md)).

Peugeot, Stellantis, Simple Soft, Raise, Junsun, FYT y los demás nombres de productos y empresas
pertenecen a sus propietarios. Se usan solo para describir la compatibilidad. Este proyecto no
tiene relación con ninguno de ellos ni cuenta con su respaldo. ESP32 es una marca comercial de
Espressif Systems; los demás nombres son marcas de sus respectivos propietarios y se usan solo
para describir la compatibilidad.

Autor: grabowski98.
