# Encuentra tu bus CAN

> [!NOTE]
> **Traducción automática, pendiente de revisión**
>
> Esta página es una traducción automática. En caso de duda, la que vale es la versión en inglés.
> Si encuentras un error, mira [cómo enviar una corrección](../../en/contributing/translations.md#send-your-work).

Antes de grabar o decodificar nada, necesitas saber tres cosas de tu coche:

1. qué dos cables llevan el bus CAN en la radio,
2. qué tipo de bus CAN es (de alta velocidad o de baja velocidad tolerante a fallos),
3. su velocidad (bit rate, en kbit/s).

En esta página verás cómo averiguarlo con un multímetro y con el dispositivo en modo de solo
escucha. Nada de lo que se hace aquí envía nada al coche.

Todo el proceso, desde medir el bus hasta compartir tu coche, está resumido en una sola página:
la [Lista de adaptación](porting-checklist.md). Tenla abierta y ve marcando las filas.

> [!CAUTION]
> **En esta página, usa solo una compilación de solo escucha**
>
> Para los pasos 1 y 2 basta con un multímetro. A partir del paso 3, usa solo una compilación de
> solo escucha: `listen_generic_wifi` o el sniffer independiente de `extras/sniffer/`. No uses
> nunca un entorno de compilación con transmisión (`decoder_tx_wifi`) en un coche que todavía no
> conoces. En una compilación de solo escucha, el controlador CAN no envía tramas, ni bits de
> reconocimiento (ACK), ni tramas de error, así que el coche no lo ve aunque la velocidad sea
> incorrecta. Antes de empezar, lee [Primero, la seguridad](../getting-started/safety.md).

## Qué estás buscando {#what-you-are-looking-for}

Un coche moderno suele tener varios buses CAN. Cada uno conecta un grupo de módulos y tiene su
propia velocidad. El conector de la radio te da acceso a uno de ellos, y solo a ese. Qué bus es y
qué señales lleva depende del coche: en el tuyo no lo sabrás hasta que lo midas.

En el coche de referencia (Peugeot 508 SW, 2015), el bus de la radio lleva el contacto, la marcha
atrás, las luces, los mandos del volante, las puertas y los sensores de aparcamiento (medido:
grabaciones en `firmware/test_data/captures/`). Otro coche puede llevar alguna de estas señales
por un bus que la radio no ve.

Reúne tus datos en la tabla de la plantilla de vehículo, `vehicles/_template/README.md`, en la
sección «Bus at the radio». Rellena una fila solo cuando la hayas medido.

## Paso 1: encuentra los dos cables {#step-1-find-the-two-wires}

Si tu coche lleva una caja CAN de posventa, su arnés es el camino más fácil: el par CAN va del
conector del coche a la clavija de la caja CAN.
En [Conexión CAN](../../en/install-in-car/can-connection.md) (paso 1) se explica cómo localizarlo
con un comprobador de continuidad, y en [Cableado](../../en/hardware/wiring.md), cómo sacar el
esquema de un arnés completo.

Anota los dos extremos de cada cable y desde qué lado miraste (lado de los cables o lado de los
contactos, donde está el pestillo). Un número de pin sin indicar la vista se lee al revés con
mucha facilidad.

Ejemplo del coche de referencia: Quadlock pin 10 = CANH, pin 13 = CANL (medido: continuidad desde
el transceptor de la caja CAN y, después, recepción sin errores con esta asignación). Los números
de pin de la carcasa Quadlock siguen una numeración propia del autor; la correspondencia con la
numeración del fabricante está sin verificar. Detalles en
`vehicles/peugeot-508-sw-2015/wiring.md`.

### Comprueba la resistencia de terminación de la caja antigua {#check-the-terminator-of-the-old-box}

El bus del coche ya tiene sus resistencias de terminación. Si el dispositivo va a sustituir a una
caja CAN, comprueba que la caja no llevaba ninguna; así sabrás que el dispositivo tampoco debe
llevarla:

1. Desconecta la caja CAN y déjala sin alimentación.
2. Mide con el multímetro la resistencia entre sus pines CANH y CANL.
3. Anota el valor. Decenas de kiloohmios = la caja no lleva terminación. Unos 120 ohmios = la caja
   termina el bus; anótalo y pregunta en un issue antes de seguir.

Ejemplo del coche de referencia: dos cajas de posventa, 48 kOhm y 59 kOhm (medido: óhmetro, sin
alimentación), así que ninguna de las dos termina el bus.

## Paso 2: averigua el tipo de bus {#step-2-tell-the-kind-of-bus}

Con el contacto puesto, multímetro en tensión continua, punta negativa a masa y punta positiva en
cada cable CAN. La tabla de
[Conexión CAN, paso 2](../../en/install-in-car/can-connection.md#step-2-measure-the-voltages) te
dice qué significan las lecturas. En resumen:

- los dos cables, cerca de 2.5 V: probablemente **CAN de alta velocidad**;
- un cable cerca de 0 V y el otro cerca de 5 V: probablemente **CAN de baja velocidad tolerante a
  fallos**; el que está cerca de 0 V es CANH;
- unos 12 V: no es un cable CAN; detente.

El multímetro muestra un valor medio, así que esto es una pista, no una prueba. Un osciloscopio
muestra los niveles reales en reposo y en estado dominante.

Ejemplo del coche de referencia: CANH 0.65 V, CANL 4.5 V respecto a masa, con el contacto puesto,
iguales con el dispositivo conectado y sin él (medido: multímetro). Estos niveles parecen de un CAN
de baja velocidad tolerante a fallos; es una conclusión sacada de las tensiones y falta
confirmarla con un osciloscopio.

> [!NOTE]
> **El dispositivo lleva un transceptor de alta velocidad**
>
> El transceptor del dispositivo es de alta velocidad, a 3.3 V. En el coche de referencia recibió
> el bus sin errores, aunque por las tensiones parece un CAN de baja velocidad tolerante a fallos
> (medido: todas las grabaciones de `firmware/test_data/captures/`). Si recibirá el bus de tu
> coche no lo sabrás hasta que lo pruebes. Qué haría un transmisor de alta velocidad en un bus así
> no se ha medido, y es un motivo más para no salir del modo de solo escucha.

## Paso 3: averigua la velocidad del bus {#step-3-find-the-bit-rate}

### Con un osciloscopio {#with-an-oscilloscope}

Mira el pulso más corto en CANH o CANL mientras pasan tramas. Ese pulso es un bit:

| Pulso más corto | Velocidad |
|---|---|
| 2 µs | 500 kbit/s |
| 4 µs | 250 kbit/s |
| 8 µs | 125 kbit/s |
| 10 µs | 100 kbit/s |
| 20 µs | 50 kbit/s |

### Con el dispositivo, por tanteo {#with-the-device-by-trial}

La velocidad del bus la fija el perfil del coche. Para un coche desconocido se usa el perfil
`generic`: no decodifica nada, nunca transmite y nunca activa las salidas de 12 V. Su velocidad es
un único número en `firmware/lib/car_generic/profile_generic.cpp`:

```cpp
    125000,
```

125 kbit/s es solo el valor por defecto, porque es la velocidad del coche de referencia. No dice
nada de tu coche.

1. Conecta el dispositivo a los dos cables del paso 1
   ([Conexión CAN](../../en/install-in-car/can-connection.md)).
2. Elige una primera velocidad según el resultado del paso 2. Un bus de baja velocidad tolerante a
   fallos va a 125 kbit/s o menos; uno de alta velocidad suele ir a 500 kbit/s, y a veces a
   250 kbit/s (son propiedades generales de los dos estándares, no datos de tu coche). Prueba en
   este orden: baja velocidad `125000`, luego `100000`, `50000`; alta velocidad `500000`, luego
   `250000`, `125000`.
3. Pon la velocidad, en bits por segundo, en `profile_generic.cpp`. El firmware solo admite estos
   valores: `50000`, `100000`, `125000`, `250000`, `500000`, `1000000` (la lista está en
   `firmware/src/can_bus.cpp`). Con cualquier otro valor, el controlador CAN no arranca y el
   dispositivo se queda en su estado seguro.
4. Compila y flashea desde la carpeta `firmware`: `uvx platformio run -e listen_generic_wifi -t upload`.
   Debe salir `[SUCCESS]`. Si la carga no empieza, mira
   [Flashear el firmware](../quick-start/flash.md).
5. Pon el contacto. Abre la consola USB con `uvx platformio device monitor` y escribe `stat`
   varias veces ([Consola](../../en/reference/console.md)).
6. Lee la línea que empieza por `[stat] rx=`:

| Qué ves | Qué significa |
|---|---|
| `rx=` sube cientos por segundo, `errors=` no cambia | velocidad correcta |
| `rx=` se queda en 0, `errors=` sube | velocidad incorrecta, o CANH y CANL cruzados |
| `rx=` se queda en 0, `errors=` se queda en 0 | no hay tráfico: bus dormido, cables equivocados o falta la masa |

Que aparezcan unos pocos errores justo cuando el bus despierta puede ser normal. En una grabación
de referencia, el contador de errores del sniffer pasó de 136 a 192 mientras el bus despertaba y
luego se mantuvo en 192 durante el resto de los 14 minutos (medido: líneas `# stat` de
`can_20261110_190421.log`).

Si la velocidad no es la buena, cambia el número, vuelve a flashear y repite. No pases al
siguiente valor sin haber revisado antes los cables.

El sniffer independiente de `extras/sniffer/` tiene la velocidad fijada en su código fuente:
`CAN_TIMING`, 125 kbit/s (`extras/sniffer/README.md`). El comando `scan` de su variante grabadora
mide las dos líneas UART hacia la radio, no el bus CAN.

## Paso 4: cuándo está despierto el bus {#step-4-when-is-the-bus-awake}

Averigua cuándo se queda en silencio tu bus. Te hace falta para planificar las grabaciones: un
marcador que pongas mientras el bus duerme se queda con la hora del momento en que el bus despierta
([Graba el bus](record.md)).

Ejemplo del coche de referencia: con la llave quitada, el bus está en silencio. Al quitar el
contacto sigue habiendo tráfico completo durante unos 100 s, luego 14 s con una sola trama (`036`)
y después silencio (medido: grabaciones de este coche; `vehicles/peugeot-508-sw-2015/wiring.md`).

## Paso 5: un primer vistazo {#step-5-a-first-look}

Con la velocidad correcta, escribe `dump` en la consola USB. El dispositivo imprime cada trama en
una línea:

```
(140.548) can0 0F6#8E501E33BE5D5D24
(140.569) can0 128#C0B0010200411400
(140.573) can0 0E1#B4003FFCFCFCC200
```

Cada línea tiene el tiempo en segundos, la interfaz, el ID de la trama, `#` y los bytes de datos
en hexadecimal. Vuelve a escribir `dump` para pararlo. Las líneas de arriba salen de
`centralka_can_20261117_184411.log`.

Para hacerte una idea: con el contacto puesto, el coche de referencia envía unas 218 tramas por
segundo con 70 ID distintos (medido: `can_20261110_190421.log`). Tu coche puede enviar más o menos.

Anota lo que has averiguado (conector, pines y vista, tipo de bus, velocidad, cuándo duerme el
bus).

Siguiente: [Graba el bus](record.md).
