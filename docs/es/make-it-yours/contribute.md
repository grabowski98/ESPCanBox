# Comparte tu coche

> [!NOTE]
> **Traducción automática, todavía sin revisar**
>
> Esta página se ha traducido de forma automática; en caso de duda, prevalece la página en inglés.
> Para avisar de un error: [Traducciones](../../en/contributing/translations.md#send-your-work).

Has medido un coche que no aparece en `vehicles/SUPPORTED.md`. Tus notas le sirven a la próxima
persona que tenga el mismo coche, aunque no haya un perfil de firmware. Esta página explica qué
compartir, cómo limpiarlo antes y dónde va cada archivo. Las reglas generales para contribuir están
en `CONTRIBUTING.md`, en la raíz del repositorio.

Es un proyecto de aficionado con un solo mantenedor. No se promete ninguna respuesta ni revisión en
ningún plazo.

## Qué puedes compartir {#what-you-can-share}

| Contribución | Dónde va |
|---|---|
| Una descripción del coche y de su bus | `vehicles/<make>-<model>-<year>/README.md`, partiendo de `vehicles/_template/README.md` |
| Tramas y señales | `vehicles/<make>-<model>-<year>/<car>.dbc`; cada comentario empieza por su estado |
| Vistas de conectores y tablas de pines | `vehicles/<make>-<model>-<year>/wiring.md`, indicando desde qué lado se mira |
| Grabaciones que usa una prueba | `firmware/test_data/captures/`, con una fila en su `README.md` |
| Un perfil de firmware | `firmware/lib/car_<name>/` ([Escribe un perfil de coche](write-a-profile.md)) |
| Su prueba en el ordenador | `firmware/test_host/<name>_car.cpp`, la referencia en `firmware/test_host/expected/` y un bloque en `firmware/tools/run_host_tests.sh` ([Prueba tu perfil](test-your-profile.md)) |
| Qué hace tu radio con cada código de botón | la página de tu vehículo, sección "Radio side" ([Asigna la radio](radio-mapping.md)) |
| Una fila en la lista de coches compatibles | `vehicles/SUPPORTED.md`: vehículo, perfil, estado, qué funciona y enlace a tu página |

Un pull request que solo traiga la página del vehículo es bienvenido. También lo es un issue con la
plantilla "New vehicle", si no usas Git.

## Las reglas para los datos {#the-rules-for-facts}

- Cada dato lleva un estado: **medido** (measured; cómo: multímetro, grabación, consola del
  dispositivo; si es una grabación, el archivo y el paso) o **sin verificar** (unverified; la
  fuente: una base de datos pública, un foro, un esquema de un vendedor).
- Una conclusión no es una medición. «Por sus tensiones parece un CAN de baja velocidad tolerante
  a fallos» es una conclusión; indica qué la confirmaría.
- Escribe solo lo que hayas visto. «No medido» es una entrada perfectamente válida.
- Solo trabajo propio: tus grabaciones, tus fotos y tus palabras. No envíes código descompilado,
  firmware ni aplicaciones de fabricantes de cajas o de radios, tablas sacadas de ellos, hojas de
  datos ni código copiado de proyectos con una licencia incompatible. En lugar de copiar una fuente
  pública, enlázala.

## Limpia antes tus grabaciones {#clean-your-recordings-first}

Una grabación del bus puede contener el VIN (número de bastidor) de tu coche, y revela cuándo y
cómo has conducido. Limpia cada archivo antes de que salga de tu ordenador.

### 1. Encuentra las tramas que llevan el VIN {#1-find-the-frames-that-carry-the-vin}

En el coche de referencia, el VIN va en las tramas `336`, `3B6` y `2B6` (medido: grabaciones del
coche de referencia). Esos tres ID son los que usan por defecto la herramienta de limpieza y
`record.py`. **En otra marca el VIN puede ir en otras tramas, o no estar en este bus.**
Compruébalo antes de compartir:

1. Copia el VIN de la documentación del coche (permiso de circulación). No lo escribas en ningún
   archivo que vayas a compartir.
2. El VIN tiene 17 letras y cifras. Convierte los tres primeros caracteres a sus códigos ASCII en
   hexadecimal: por ejemplo, `V` = `56`, `F` = `46`, `3` = `33`.
3. Busca esos bytes en tu grabación con un editor de texto y, después, los códigos hexadecimales
   del resto de caracteres. Cualquier trama cuyos datos formen una parte del VIN es una trama de
   VIN. Como texto, 17 caracteres no caben en una sola trama de 8 bytes, así que lo normal es que
   haya más de una. Si no encuentras nada, puede que el coche no envíe el VIN como texto por este
   bus; indícalo en la página de tu vehículo.
4. Apunta los ID. Si no encuentras ninguno, escribe "VIN frames: none found" en la página de tu
   vehículo.

### 2. Sobrescríbelas {#2-overwrite-them}

Desde la raíz del repositorio:

```bash
python -I tools/sanitize_capture.py my_drive.log my_drive_clean.log --ids 336,3B6,2B6,ABC
python -I tools/sanitize_capture.py --check my_drive_clean.log --ids 336,3B6,2B6,ABC
```

Cambia `ABC` por los ID de tus tramas de VIN (deja los tres que vienen por defecto; no molestan).
La herramienta sobrescribe con ceros los datos de esas tramas, manteniendo la longitud: el número
de líneas, los tiempos, los ID y las longitudes no cambian, así que las pruebas siguen funcionando.
Además, si hay una línea de cabecera con el nombre de tu puerto serie, la sustituye por
`# capture`. `--check` tiene que indicar `0 problem(s)`.

### 3. Lee tú mismo los comentarios {#3-read-the-comments-yourself}

La herramienta copia las líneas de comentario (`# ...`) tal cual, y en ellas están los textos de
tus marcadores. Abre el archivo y busca nombres, lugares, direcciones, nombres de redes o cualquier
otra cosa privada.

### 4. Revisa todo lo que añadas {#4-scan-everything-you-add}

```bash
python -I tools/scan_private.py .
```

Busca VIN, tramas de VIN con datos, direcciones de correo electrónico, rutas de usuario de Windows,
direcciones MAC y nombres de red del dispositivo con un sufijo real. Tiene que terminar sin
errores.

> [!WARNING]
> **El escáner solo conoce el formato de VIN del coche de referencia**
>
> `scan_private.py` reconoce un VIN del grupo PSA (`VF3` + 14 caracteres) y las tramas de VIN de
> PSA. No reconoce el VIN de otras marcas ni tus propias tramas de VIN. Los pasos 1 a 3 siguen
> siendo cosa tuya.

## Antes de abrir un pull request {#before-you-open-a-pull-request}

La plantilla del pull request incluye una lista de comprobación. Para un coche nuevo, estos son
los puntos que importan:

| Comprobación | Comando | Resultado esperado |
|---|---|---|
| Grabaciones limpias | `python -I tools/sanitize_capture.py --check <files> --ids ...` | `0 problem(s)` |
| Sin datos privados | `python -I tools/scan_private.py .` | sin errores |
| Pruebas en el ordenador (desde `firmware/`) | `bash tools/run_host_tests.sh` | `All tests match the references.` |
| Separación en capas (desde `firmware/`) | `python -I tools/check_layering.py` | `Layering OK.` |
| Tu compilación (desde `firmware/`) | `uvx platformio run -e listen_mycar` | `SUCCESS` |
| Enlaces de la documentación, si has cambiado `docs/` | `python -I tools/check_doc_links.py` | ningún enlace roto |

Tu `platformio_override.ini` se queda en tu ordenador: Git lo ignora. Indica en el pull request
qué entorno de compilación has usado para tu coche y si has probado el firmware en una placa y en
el coche.

En un pull request que añade un coche, no cambies las referencias de prueba que ya existen
(`firmware/test_host/expected/`, `golden/`, `golden_060/`). Añadir tu propio archivo de referencia
sí está bien.

## La transmisión no forma parte de una contribución de coche {#transmission-is-not-part-of-a-car-contribution}

Un perfil compilado con `-DCAR_PROFILE=CUSTOM` no puede transmitir, y el firmware no permite añadir
una trama de transmisión en tiempo de ejecución. Para que el dispositivo pueda enviar una trama,
hace falta su propia medición, una comprobación del contenido escrita en C++, una prueba en el
ordenador y un perfil con nombre en `firmware/src/config.h`. Eso es un tema aparte, no forma parte
de añadir un coche: lee [Transmitir en el bus CAN](../../en/safety/transmit.md) y abre primero un
issue.

## Licencias {#licences}

Al enviar una contribución, aceptas que se publique bajo las licencias de este repositorio: código
Apache-2.0, documentación CC BY 4.0, hardware CERN-OHL-S-2.0. Qué licencia cubre cada archivo se
indica en `README.md`, sección «Licences».

Este proyecto no tiene relación con ningún fabricante de coches, de radios ni de cajas CAN. Cítalos
solo para indicar qué has probado.
