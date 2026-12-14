# Asigna la radio

> [!NOTE]
> **Traducción automática, pendiente de revisión**
>
> Esta página es una traducción automática. En caso de duda, la que vale es la versión en inglés.
> Si encuentras un error, mira [cómo enviar una corrección](../../en/contributing/translations.md#send-your-work).

Tu perfil de coche dice **qué bits CAN corresponden a cada botón**. El protocolo de radio dice
**qué código recibe la radio por ese botón**. Entre los dos hay una lista de nombres lógicos de
botón, `KeyId`. En esta página se explican las tres partes y cómo cambiar lo que hace un botón en
la radio, recompilando o sin recompilar.

## Tres tablas {#three-tables}

```text
CAN frame ──► car profile ──► logical button ──► radio protocol ──► key code ──► remapping ──► radio
              keys / knobs      KeyId             keyCode()          e.g. 14       map FROM TO
```

| Parte | Archivo | Depende de |
|---|---|---|
| bits CAN -> `KeyId` | tu perfil, tablas `keys` y `knobs` ([Escribe un perfil de coche](write-a-profile.md)) | el coche |
| `KeyId` -> código de botón | el protocolo de radio, `firmware/lib/radio_xp/protocol_xp.cpp` (`xp::keyCode`) | el protocolo de radio |
| código de botón -> otro código de botón | tabla de reasignación, en tiempo de ejecución, guardada en los ajustes del dispositivo | tus preferencias |

El perfil de coche no sabe nada de códigos de radio, y el protocolo de radio no sabe nada de ID
CAN. Esto lo comprueba `tools/check_layering.py`.

## Protocolos de radio disponibles {#radio-protocols-available}

| Opción de compilación | Protocolo | Qué hace |
|---|---|---|
| `-DRADIO_PROTOCOL=XP` (por defecto) | `xp` | el protocolo de la caja CAN Simple Soft («XP») hacia una radio Android de plataforma FYT, UART 38400 8N1. Solo se usan comandos observados en el cable: [Protocolo XP](../../en/reference/xp-protocol.md) |
| `-DRADIO_PROTOCOL=NONE` | `none` | sin radio: la UART no se inicia, ningún botón tiene código y nunca se envía nada |
| `-DRADIO_PROTOCOL=CUSTOM` | el tuyo | tu propio protocolo en `firmware/lib/radio_<name>`, indicado con `RADIO_PROTOCOL_CUSTOM_HEADER` y `RADIO_PROTOCOL_CUSTOM_OBJECT` (plantilla: `firmware/lib/radio_example`). En el CAN solo escucha: una compilación con transmisión se detiene con un error |

`listen_generic_wifi` usa `none`. Tu propio perfil con el entorno `listen_mycar` usa `xp`, pero en
el modo «junto a la caja» no se envía nada a la radio de todos modos.

> [!NOTE]
> **Un protocolo de radio propio**
>
> Todo lo que es específico de una radio está en una sola estructura `const`, `RadioProtocol`
> (`firmware/lib/core/radio_protocol.h`): la velocidad de la UART, cómo se empaqueta una trama en
> bytes (`encodeFrame`), el analizador de los bytes que llegan de la radio (`rxParser`), el byte de
> confirmación, la pausa entre tramas, las tramas de alimentación, botones, sensores de aparcamiento,
> obstáculo y versión, los codificadores de los datos del coche para la pantalla de la radio, la
> decodificación de las tramas propias de la radio y dos tablas: botones con enclavamiento
> (`latchKeys`) y tramas de estado con límite de frecuencia (`rateLimits`). Si tu radio usa un solo
> número de trama de «datos del coche» con una página o subtipo en `DATA[0]`, pon
> `stateKeyBytes = 1`, para que las páginas no se sobrescriban unas a otras en la sesión. La parte
> común (`firmware/lib/core/radio_session.h`: cola, envío al cambiar, repeticiones, pausa) y el
> decodificador no conocen ningún número de trama de ningún protocolo, así que tu protocolo tiene
> su propio formato de trama en la línea de la radio; la prueba en el PC `radio_example` lo
> comprueba con la plantilla `firmware/lib/radio_example` (una radio inventada, que solo compilan
> las pruebas en el PC). Copia la plantilla a `lib/radio_<name>`, cambia el nombre de los archivos
> y del objeto, sustituye el formato y las tramas por los de tu radio y compila con
> `-DRADIO_PROTOCOL=CUSTOM` (sección de ejemplo en `firmware/platformio_override.sample.ini`).
> Las órdenes que llegan de la radio (`decodeCommand`) solo se muestran: salvo que el protocolo
> active `commandsUseVsetNumbers` (solo lo hace XP), el decodificador no interpreta números de
> ajustes, climatizador ni sonido, y muestra `[radio] command ... not supported`. Un protocolo
> `CUSTOM` no compila con transmisión CAN, porque el cambio de ajustes del vehículo sigue los
> números de ajuste de XP. Las reasignaciones por defecto de un perfil de coche solo se usan con el
> protocolo indicado en su `keyRemapProtocol` (en el perfil de referencia, `xp`). Sigue siendo
> específico de XP, sea cual sea el protocolo: el panel web (nombres de trama y tramas del VIN del
> perfil PSA, la fuente de la radio mostrada con los códigos de fuente de XP, la línea de ajustes
> de la «trama 38»). Un protocolo nuevo debe escribirse a partir de tus propias mediciones del
> enlace con la radio, no de aplicaciones descompiladas ni del firmware de una caja.

## Botones lógicos y códigos XP {#logical-buttons-and-xp-codes}

Los nombres describen el botón del coche de referencia (Peugeot 508 SW 2015). Para tu coche, usa
el nombre de significado más parecido. El código XP es lo que recibe la radio en la trama de botón
`20` (DATA[0] = código, DATA[1] = 1 pulsado, 2 mantenido, 0 soltado). Es una trama UART: sus bytes
de datos se cuentan desde DATA[0], como en la página
[Protocolo de radio XP](../../en/reference/xp-protocol.md). En las demás páginas, los bytes CAN se
cuentan desde el byte 1.

| `KeyId` | Botón en el coche de referencia | Código XP |
|---|---|---|
| `VOLUME_UP` | volumen + en el volante | `14` |
| `VOLUME_DOWN` | volumen - en el volante | `15` |
| `MUTE` | los dos botones de volumen a la vez | `16` |
| `PHONE` | botón de teléfono en el volante | `30` |
| `LIST` | LIST en el volante | `50` |
| `WHEEL_KNOB_PRESS` | pulsación de la rueda del volante | `07` |
| `SOURCE` | SRC | `21` |
| `TRIP` | botón del ordenador de a bordo en la palanca del limpiaparabrisas | `23` |
| `NAV` | panel: NAV | `9E` |
| `MEDIA` | panel: MEDIA | `A0` |
| `SCROLL_LEFT` | panel: búsqueda hacia la izquierda | `97` |
| `ZOOM_IN` | panel: lupa + | `9C` |
| `SCROLL_RIGHT` | panel: búsqueda hacia la derecha | `98` |
| `TEL` | panel: TEL | `9F` |
| `SETUP` | panel: SETUP | `99` |
| `DRIVE` | panel: DRIVE | `9B` |
| `MOON` | panel: apagar pantalla (luna) | `A4` |
| `ZOOM_OUT` | panel: lupa - | `9D` |
| `MIC_MUTE` | panel: silenciar micrófono | `A1` |
| `WEB` | panel: WEB | `A3` |
| `PANEL_EXTRA` | un botón del panel, sin identificar | `22` |
| `PANEL_KNOB_PRESS` | pulsación del mando de encendido del panel | `16` (el mismo código que `MUTE`) |
| `NEXT` / `PREV` | rueda del volante, un clic | `17` / `18` |
| `PANEL_KNOB_UP` / `PANEL_KNOB_DOWN` | mando del panel, un clic a la derecha / izquierda | `81` / `82` |

Estado: **medido** (measured). Los códigos son los que la caja CAN Simple Soft envió a la radio
por cada botón, grabados junto con el bus CAN con un mismo reloj (grabaciones
`can_20261111_190817.log` y `can_20261111_191045.log` en `firmware/test_data/captures/`; el origen
de cada constante está en `radios/xp-simple-soft/provenance.md`). El botón que envía la trama `0A2`
(`SOURCE`) aparece descrito de dos maneras en las notas del coche de referencia («SRC» y «el botón
entre SRC y LIST»); hay que volver a comprobarlo en el coche.

Si tu coche tiene un botón que no encaja con ningún nombre, puedes añadir uno nuevo a
`enum class KeyId` en `firmware/lib/core/vehicle_signals.h`, **siempre al final de la lista**, para
que los números de los nombres existentes no cambien. También necesita un código en el protocolo
de radio; si no, nunca se envía.

## Las reasignaciones por defecto vienen del perfil de coche {#default-remappings-come-from-the-car-profile}

Justo antes de que una trama de botón salga hacia la radio, el firmware aplica una pequeña tabla
de reasignación (`firmware/lib/radio_xp/xp_keys_custom.h`). Sus entradas iniciales salen del
perfil de coche (campos `keyRemapDefaults` y `keyRemapDefaultCount`; mira
[Escribe un perfil de coche](write-a-profile.md)). El perfil de referencia `psa_aee2010` tiene dos,
elegidas para el coche de referencia y su radio:

| De | A | Por qué (medido: prueba del autor en el coche, una radio) |
|---|---|---|
| `9F` (`TEL`) | `9B` | abre la pantalla del teléfono; `9F` no hacía nada sin un teléfono conectado |
| `21` (`SOURCE`) | `1F` | asistente de voz (Siri en CarPlay) |

Son preferencias del propietario, no datos del bus: otro coche puede no tener estos botones. Los
perfiles `generic` y `example` no tienen entradas por defecto, y un perfil copiado de la plantilla
tampoco, así que cada botón llega a la radio con su propio código. La prueba de la plantilla lo
muestra: `[key] code=21 state=1` (SRC se envía como `21`).

Para tener una reasignación por defecto en tu propio perfil, añade una fila a su tabla
`keyRemapDefaults`. Para quitar una con el dispositivo en marcha, usa `map 21 21` en la consola USB
o la sección de reasignación de botones del panel web.

El botón de la luna (`A4`) se trata aparte de la tabla: está en la tabla de enclavamiento del
protocolo XP (`RadioProtocol::latchKeys`), así que la primera pulsación envía solo «pulsado» (la
radio apaga la pantalla), la segunda solo «soltado», y al quitar el contacto un botón enclavado
recibe «soltado». Reasignar `A4` no tiene ningún efecto. Otro protocolo define sus propios botones
con enclavamiento, o ninguno.

## Cambia una asignación sin recompilar {#change-a-mapping-without-rebuilding}

Comandos de la consola USB ([Consola USB](../../en/reference/console.md)):

| Comando | Qué hace |
|---|---|
| `map` | muestra la tabla, por ejemplo `[key] swap 9F -> 9B` |
| `map FROM TO` | el código de botón `FROM` envía `TO` a la radio, los dos en hexadecimal: `map 9B 1F`. `map 9B 9B` lo quita |
| `map reset` | vuelve a las entradas por defecto del perfil de coche (ninguna en `generic`) |
| `keys` | activa o desactiva que se muestre cada evento de botón (`[key] printing=1` / `0`) |

La tabla admite como máximo 16 entradas y se guarda en los ajustes del dispositivo, así que se
conserva al reiniciar. El panel web edita la misma tabla.

`FROM` es el código que el protocolo de radio asigna al botón (la tercera columna de la tabla de
arriba), no un valor CAN.

## Averigua qué hace un código en tu radio {#find-out-what-a-code-does-in-your-radio}

En una compilación de decodificador puedes enviar cualquier código de botón a la radio desde la
consola USB, sin tocar el coche:

| Comando | Qué envía |
|---|---|
| `key 1F` | código `1F` pulsado y después soltado |
| `kd A4` | solo «pulsado» |
| `ku A4` | solo «soltado» |

En una compilación de solo escucha, la consola responde `: not sent (listen mode)` y no sale nada.

Lo que hicieron algunos códigos en la radio del coche de referencia, probados con `key` (medido:
prueba del autor, una radio, perfil CAN «XP Simple Soft -> Peugeot 508 -> Type 2»):

| Código | Reacción |
|---|---|
| `08` | cambio de fuente |
| `1F` | asistente de voz (Siri en CarPlay) |
| `9A` | brillo de la pantalla |
| `9B` | teléfono |
| `A5` | pantalla del climatizador |
| `A6` | atrás |
| `B5` | FM / AM |
| `B9`, `BF` | los dos: baja la sintonía 0.05 MHz (dos códigos con la misma nota; hay que volver a comprobarlo) |
| `B1`, `91` a `96` | ninguna reacción |

Otra radio, u otro perfil CAN en los ajustes de la radio, puede reaccionar de otra manera. Prueba
cada código en tu radio y anota qué hizo.

## Qué más llega a la radio con tu perfil {#what-else-goes-to-the-radio-with-your-profile}

Con el protocolo XP y un perfil que no sea el de referencia, la radio solo recibe estas tramas
(medido: prueba en el PC del perfil de plantilla, `firmware/test_host/expected/example_car.txt`):

| Comando XP | Contenido | Sale de tu perfil |
|---|---|---|
| `EA` | estado de alimentación (ACC) | `decodeBody` (contacto) |
| `20` | botón | `keys`, `knobs` |
| `32` | gráfico de los sensores de aparcamiento | `decodeParking` |
| `3E` | aviso de obstáculo | `decodeParking` |

Los datos del coche para la pantalla de la radio salen de las funciones opcionales de tu perfil:

- `38` puertas y valores de los ajustes: `decodeDoors`, `decodeSettings`;
- `3C` qué filas de ajustes se muestran: `decodeSettings`;
- `33`, `34`, `35` páginas del ordenador de a bordo: `decodeTrip`;
- `36` temperatura exterior: `decodeOutsideTemp`;
- `44` modo económico: `decodeEcoMode`;
- `21` estado del climatizador: `decodeClimate`;
- `29` ángulo del volante: `decodeSteering`.

Una trama cuya función es `nullptr` en tu perfil no se envía nunca. Los codificadores XP están en
`firmware/lib/radio_xp/xp_signals.h`. Cambiar los ajustes del vehículo desde la radio (orden `80`)
solo funciona con el perfil de referencia.

Siguiente: [Lista de adaptación](porting-checklist.md).
