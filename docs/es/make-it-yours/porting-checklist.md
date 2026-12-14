# Lista de adaptación

> [!NOTE]
> **Traducción automática, pendiente de revisión**
>
> Esta página es una traducción automática. En caso de duda, la que vale es la versión en inglés.
> Si encuentras un error, mira [cómo enviar una corrección](../../en/contributing/translations.md#send-your-work).

Todo el proceso, desde «un coche que nadie ha medido» hasta «el dispositivo funciona en lugar de
la caja CAN», en una sola página. Síguela de arriba abajo. Cada fila indica cuándo se da por hecho
el paso. No te saltes ninguna fila porque otro coche «seguramente» funcione igual: cada dato sobre
tu coche necesita un estado, **medido** (measured) o **sin verificar** (unverified).

Anota los resultados sobre la marcha en una copia de `vehicles/_template/README.md`. Los comandos
con `tools/` se ejecutan desde la carpeta que indica la fila: la del repositorio o `firmware`.

> [!CAUTION]
> **Nada de esta lista transmite en el bus del coche**
>
> Todas las compilaciones que se usan aquí solo escuchan el bus CAN del coche. Tu propio perfil ni
> siquiera se puede compilar con transmisión. Transmitir en un coche nuevo es un proyecto aparte,
> con sus propias reglas: [Transmitir en el bus CAN](../../en/safety/transmit.md).

## 1. El bus {#1-the-bus}

| Paso | Hecho cuando | Página |
|---|---|---|
| Localizar los cables CANH y CANL en la radio | continuidad medida desde el conector hasta un punto conocido, y tramas recibidas por esos cables | [Encuentra tu bus](find-your-bus.md) |
| Medir la tensión de cada línea respecto a masa, con el contacto puesto | tensiones de CANH y CANL anotadas | [Encuentra tu bus](find-your-bus.md) |
| Decidir si es CAN de alta velocidad o de baja velocidad tolerante a fallos | conclusión anotada como conclusión; comprobación con osciloscopio anotada como hecha o pendiente | [Conexión CAN](../../en/install-in-car/can-connection.md) |
| Medir la resistencia de terminación de la caja CAN antigua | resistencia entre CANH y CANL, sin alimentación, anotada | [Encuentra tu bus](find-your-bus.md#check-the-terminator-of-the-old-box) |
| Compilar y flashear `listen_generic_wifi` con la velocidad del bus que te parezca más probable | la consola muestra `# profile: car=generic radio=none board=proto_v1` | [Flashear el firmware](../quick-start/flash.md) |
| Dar con la velocidad del bus | tramas recibidas sin errores a una de estas velocidades: 50, 100, 125, 250, 500 o 1000 kbit/s | [Encuentra tu bus](find-your-bus.md) |
| Comprobar que el bus se queda en silencio con la llave quitada | tiempo desde que quitas la llave hasta el silencio, sacado de una grabación | [Encuentra tu bus, paso 4](find-your-bus.md#step-4-when-is-the-bus-awake) |

## 2. Grabaciones {#2-recordings}

| Paso | Hecho cuando | Página |
|---|---|---|
| Planificar los pasos | plan por escrito: una acción por paso, cada una repetida tres veces | [Graba el bus](record.md) |
| Grabar con marcadores | archivo con un marcador por paso; número de tramas perdidas revisado | [Graba el bus](record.md) |
| Localizar las tramas que llevan el VIN | ID anotados, o «no encontrado» | [Comparte tu coche](contribute.md) |
| Limpiar la grabación (desde la carpeta del repositorio) | `python -I tools/sanitize_capture.py --check` da 0 problemas, con los ID de tus tramas del VIN en `--ids` | [Comparte tu coche](contribute.md) |

## 3. Señales {#3-signals}

Decodifica solo lo que te haga falta. De más a menos útil:

| Señal | Hecho cuando | Para qué sirve |
|---|---|---|
| Estado del contacto y del motor | byte y valores para apagado / contacto / motor en marcha, vistos en tres repeticiones; [periodo de la trama](decode.md#how-often-a-frame-comes) conocido (tiene que ser menor de 1 s) | ACC de la radio |
| Marcha atrás | byte.bit, visto tres veces | salida de marcha atrás (cámara) |
| Luces | byte.bit; [periodo de la trama](decode.md#how-often-a-frame-comes) conocido (tiene que ser menor de 1 s) | salida de iluminación |
| Mandos del volante | un patrón byte.bit por botón, ninguno presente en reposo | botones hacia la radio |
| Mandos giratorios | byte contador, sentido de giro en cada clic | siguiente / anterior |
| Sensores de aparcamiento | estado, zonas 0 a 7 de cada sensor, petición de pitido, intervalo si el coche lo envía; [periodo de la trama](decode.md#how-often-a-frame-comes) (tiene que ser menor de 400 ms) | zumbador, gráfico de los sensores en la radio |
| Puertas, maletero, capó (opcional) | un bit por puerta, cada puerta vista abierta y cerrada | gráfico de las puertas en la radio |
| Temperatura exterior, climatizador, modo económico, ajustes, ordenador de a bordo (opcional) | byte y escala de cada valor, cotejados con la pantalla del propio coche | las pantallas correspondientes de la radio |

Cada señal va a la página del vehículo con su trama, su `byte.bit`, sus valores, su estado y el
paso de la grabación en el que apareció. En [Decodifica tramas](decode.md) se explica cómo.

## 4. Perfil {#4-profile}

| Paso | Hecho cuando | Página |
|---|---|---|
| Copiar `firmware/lib/car_example` a `firmware/lib/car_<name>` y cambiar los nombres | archivos, objeto, espacio de nombres y nombre en `library.json` renombrados | [Escribe un perfil de coche](write-a-profile.md) |
| Rellenar solo las señales medidas | todo puntero desconocido es `nullptr` y toda tabla desconocida está vacía | [Escribe un perfil de coche](write-a-profile.md) |
| Números de byte convertidos | tus notas (byte 1 = el primero) pasadas a índices del código (`data[0]`, `byteIndex 0`) | [Escribe un perfil de coche](write-a-profile.md) |
| `powerOutputs` decidido | `true` solo con un `decodeBody` fiable | [Escribe un perfil de coche](write-a-profile.md) |
| Compilar `listen_mycar` | `SUCCESS`, `car_<name>` en la lista de dependencias | [Escribe un perfil de coche](write-a-profile.md) |

## 5. Pruebas en el PC {#5-tests-on-the-pc}

| Paso | Hecho cuando | Página |
|---|---|---|
| Prueba en el PC con tu grabación limpia | salida revisada línea a línea frente a tus marcadores y guardada después en `firmware/test_host/expected/` | [Prueba tu perfil](test-your-profile.md) |
| Todas las pruebas en el PC (desde `firmware`) | `All tests match the references.` | [Pruebas en el PC](../../en/testing/host-tests.md) |
| Comprobación de capas (desde `firmware`) | `python -I tools/check_layering.py` termina con `Layering OK.` | [Prueba tu perfil](test-your-profile.md) |
| Códigos de la radio comprobados | cada uno de tus botones da el código que quieres; reasignaciones por defecto (`keyRemapDefaults`) solo las que quieras, con `keyRemapProtocol` indicando el protocolo al que pertenecen esos códigos. Con un protocolo de radio propio (`-DRADIO_PROTOCOL=CUSTOM`): copia `firmware/test_host/radio_example.cpp` como prueba tuya, enlaza tu `protocol_<name>.cpp` en lugar de `protocol_example.cpp` (las líneas de `radio_example` en `firmware/tools/run_host_tests.sh` muestran cómo se compila) y comprueba que en la línea de la radio solo aparece tu formato de trama, ninguna trama XP | [Asigna la radio](radio-mapping.md) |

## 6. Banco y coche {#6-bench-and-car}

| Paso | Hecho cuando | Página |
|---|---|---|
| Prueba en banco con tu compilación | las líneas de arranque muestran tu perfil y `# can=ok`; salidas de 12 V apagadas en la compilación de escucha | [Prueba en banco](../quick-start/bench-test.md) |
| En el coche, junto a la caja CAN (`listen_mycar`) | tus botones salen con `keys`, el contacto y la marcha atrás en la consola, los pitidos de aparcamiento por el altavoz del dispositivo; nada enviado a la radio | [Primer viaje](../../en/install-in-car/first-drive.md) |
| Modo decodificador (`decoder_mycar`, caja CAN desconectada) | la radio se enciende y se apaga con el contacto; funcionan los botones, la cámara de marcha atrás y el gráfico de los sensores | [Conexión de la radio](../../en/install-in-car/radio-connection.md) |
| Notas de lo que no funciona | apuntadas en «Not known yet» de la página de tu vehículo | [Comparte tu coche](contribute.md) |

## 7. Compartir {#7-share}

| Paso | Hecho cuando | Página |
|---|---|---|
| Página del vehículo | `vehicles/<make>-<model>-<year>/README.md` con un estado en cada fila | [Comparte tu coche](contribute.md) |
| Comprobación de datos privados (desde la carpeta del repositorio) | `python -I tools/scan_private.py .` con 0 errores | [Comparte tu coche](contribute.md) |
| Pull request o issue | abierto con la plantilla «New vehicle» | [Comparte tu coche](contribute.md) |

Una página del vehículo sola, sin perfil de firmware, también es una aportación útil.

Siguiente: [Comparte tu coche](contribute.md).
