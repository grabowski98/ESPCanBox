# Primer arranque

> [!NOTE]
> **Traducción automática, todavía sin revisar**
>
> Esta página se ha traducido de forma automática; en caso de duda, prevalece la página en inglés.
> Para avisar de un error: [Traducciones](../../en/contributing/translations.md#send-your-work).

Esta página explica cómo leer la contraseña del dispositivo y abrir el panel web en tu móvil o en tu
portátil.

Se refiere a las compilaciones con red (`listen_wifi`, `decoder_wifi`, `decoder_tx_wifi`,
`listen_generic_wifi`), que crean su propia red Wi-Fi con un panel web. Las compilaciones sin red
(`listen`, `decoder`) no llevan nada de código Wi-Fi; con ellas solo tienes la consola USB.

¿Todavía no tienes placa? Pasa directamente a [Prueba el panel sin placa](#try-the-panel-without-a-board).

## 1. Flashea una compilación con red {#1-flash-a-build-with-network}

Si ya flasheaste `listen_wifi` como se explica en [Flashear el firmware](flash.md) (con una imagen
lista o compilándolo tú), pasa al paso 2.
Si no, en el terminal abierto en la carpeta `firmware` (como en esa página), ejecuta:

```text
uvx platformio run -e listen_wifi -t upload
uvx platformio device monitor
```

Deja la placa conectada al ordenador. Mientras haya un ordenador conectado al USB, el dispositivo
mantiene el Wi-Fi encendido, aunque no haya tráfico CAN.

## 2. Lee la contraseña en la consola USB {#2-read-the-password-from-the-usb-console}

En el primer arranque, el dispositivo genera una contraseña aleatoria de 12 caracteres y la guarda.
La consola muestra:

```text
[wifi] device password generated; the command wifi showpass shows it
```

Puede que no llegues a ver esta línea: sale durante el arranque, muchas veces antes de que se
conecte el monitor. No pasa nada. En el monitor (lo que tecleas no aparece en pantalla; pulsa Intro
después de cada comando):

1. Escribe `wifi`. Apunta el nombre de la red que aparece en la respuesta.
2. Escribe `wifi showpass`. La contraseña está en la línea `[wifi] password: <12 caracteres>`.

La contraseña es a la vez la **clave Wi-Fi** de la red del dispositivo y la **contraseña del
panel**. Solo se muestra en la consola USB, nunca en el panel. Si la olvidas, `wifi showpass` por
USB te la vuelve a mostrar siempre.

> [!WARNING]
> **Que la contraseña no acabe en registros que compartas**
>
> La línea que muestra `wifi showpass` contiene la contraseña. No la pegues en un informe de
> error, en un mensaje de un foro ni en una grabación que vayas a compartir.

Comandos opcionales:

| Comando | Qué muestra o hace |
|---|---|
| `wifi` | estado de la red: su nombre, la dirección `http://10.50.8.1`, el nombre `.local`, los dispositivos conectados y la red doméstica |
| `wifi showpass` | la contraseña del dispositivo |
| `wifi pass <new password>` | establece una contraseña propia: de 10 a 63 caracteres imprimibles, sin espacios |
| `wifi newpass` | genera una contraseña aleatoria nueva; la anterior deja de funcionar en todos los dispositivos |

Todos los comandos `wifi` funcionan solo desde la consola USB; el panel los rechaza.

## 3. Conéctate a la red del dispositivo {#3-connect-to-the-device-network}

1. En el móvil o el portátil, abre la lista de redes Wi-Fi. La red se llama como el proyecto,
   seguido de un `-` y cuatro dígitos hexadecimales de la dirección MAC del chip
   (`<project name>-XXXX`). El comando `wifi` muestra el nombre exacto.
2. Conéctate con la contraseña del paso 2. Es una red WPA2.
3. Si el móvil te pregunta si quieres seguir conectado a una red sin acceso a internet, responde
   que sí.

Pueden conectarse como máximo cuatro dispositivos a la vez (por ejemplo, la radio, tu móvil y un
portátil).

> [!NOTE]
> **VPN y datos móviles**
>
> Una VPN en el portátil o en el móvil puede desviar la dirección `10.50.8.1` fuera de la red
> Wi-Fi. Desactiva la VPN mientras uses el panel. Si el panel no se abre en un móvil, desactiva
> también un momento los datos móviles.

## 4. Abre el panel {#4-open-the-panel}

1. Abre `http://10.50.8.1` en el navegador. En los sistemas compatibles con mDNS también funciona
   el nombre `.local` que muestra `wifi`.
2. Inicia sesión con la contraseña del dispositivo. Marca **Recordar en este dispositivo** solo en
   tu propio móvil o portátil: así, al abrir una pestaña nueva, el panel no vuelve a pedirte la
   contraseña.

El panel usa `http://` normal, no `https://`; si el navegador cambia por su cuenta a `https://`,
escribe la dirección con `http://` delante.

Resultado esperado: el panel muestra cinco pestañas: **Resumen**, **CAN**, **Radio**, **Consola**
y **Sistema**.

[![Resumen del panel web (simulador del dispositivo, tema oscuro)](../../assets/screenshots/panel-dashboard.png)](../../assets/screenshots/panel-dashboard.png)

[![Pantalla de inicio de sesión con el selector de idioma](../../assets/screenshots/panel-login.png)](../../assets/screenshots/panel-login.png)

## 5. Elige el idioma {#5-choose-the-language}

El selector de idioma está en la pantalla de inicio de sesión y en la pestaña **Sistema**. El panel
arranca en inglés. Tu elección se guarda en el dispositivo, así que otro móvil abre el panel en el
mismo idioma, incluida la pantalla de inicio de sesión. La página del panel solo trae el inglés;
cualquier otro idioma se descarga del dispositivo cuando lo eliges y, mientras tanto, el panel se
muestra en inglés.

Idiomas disponibles: inglés, polaco, alemán, español, ruso y ucraniano. El alemán, el español, el
ruso y el ucraniano son traducciones automáticas; la pestaña Sistema lo indica mientras siguen
pendientes de revisión. Las líneas de la consola, los identificadores de trama y el formato
`can0 ID#DATA` no se traducen nunca.

## Cuándo está encendido el Wi-Fi {#when-wi-fi-is-on}

En la mesa, deja la placa conectada a un ordenador: así el Wi-Fi se mantiene encendido todo el
tiempo. Si la alimentas con un cargador USB o una batería externa, el Wi-Fi se apaga 60 s después
del arranque si no hay tráfico CAN y no estás usando el panel.

En el coche, el dispositivo va conectado a 12 V permanentes, así que no mantiene el Wi-Fi encendido
todo el tiempo. El Wi-Fi está encendido:

- mientras haya tráfico en el bus CAN o la radio tenga ACC;
- mientras haya un ordenador conectado al USB;
- durante un rato después de que el bus se quede en silencio, si se está usando el panel: hasta
  60 s después de la última petición de un cliente con la sesión iniciada y 10 minutos como máximo
  en total, y solo si la tensión de alimentación es suficiente (cuando la placa la mide);
- durante los primeros 60 s tras un arranque con el bus en silencio, para que te dé tiempo a
  conectarte.

`wifi off` apaga la red y la mantiene apagada aunque se reinicie el dispositivo; `wifi on` la
vuelve a encender.

[![Sin conexión con el dispositivo](../../assets/screenshots/panel-offline.png)](../../assets/screenshots/panel-offline.png)

## Opcional: tu red doméstica {#optional-your-home-network}

El dispositivo también puede conectarse al Wi-Fi de tu casa, para que abras el panel desde tu red
doméstica:

```text
wifi sta <network name>|<password>
```

La primera `|` separa el nombre de la contraseña; la contraseña es obligatoria (de 8 a 63
caracteres, o 64 dígitos hexadecimales como clave WPA2 ya calculada). `wifi sta off` olvida la red.
El dispositivo intenta conectarse cada 30 s (cada 5 minutos mientras haya alguien conectado a su
propia red), y nunca con el motor en marcha.

Desde la red doméstica, el panel es de **solo lectura** por defecto. `wifi lan on` permite hacer
cambios también desde la red doméstica; `wifi lan off` los vuelve a bloquear. Armar la compilación
con transmisión CAN no está permitido nunca desde la red doméstica: solo desde la red propia del
dispositivo o por USB.

## Prueba el panel sin placa {#try-the-panel-without-a-board}

`firmware/tools/mock_device.py` es un simulador del dispositivo: reproduce una grabación CAN y
responde a las mismas peticiones HTTP que el firmware, con la misma página del panel. Solo necesita
Python 3.

En el terminal abierto en la carpeta `firmware`, ejecuta (en Linux y macOS escribe `python3` en
lugar de `python`):

```text
python -I tools/mock_device.py test_data/captures/can_20261111_191045.log
```

Muestra la dirección y una contraseña aleatoria del simulador:

```text
Device mock: http://127.0.0.1:8080/  (frames in the capture: ..., VIN masked)
mock password: ...
```

1. Abre `http://127.0.0.1:8080/`. Resultado esperado: la pantalla de inicio de sesión.
2. Inicia sesión con la contraseña del simulador. Resultado esperado: el Resumen, con el tráfico de
   la grabación.
3. No cierres la ventana del terminal mientras uses el panel. Para detener el simulador, Ctrl+C.

Usa una grabación que tenga tráfico desde el principio, como `can_20261111_191045.log`; si la
grabación empieza con el bus en silencio, durante ese tiempo no verás tráfico.

Opciones útiles:

| Opción | Efecto |
|---|---|
| `--password <text>` | una contraseña propia para el simulador (de 10 a 63 caracteres) |
| `--port 8081` | otro puerto |
| `--mode decoder` | se comporta como una compilación de decodificador |
| `--lan` | se comporta como si estuvieras en la red doméstica (solo lectura, bloqueo del inicio de sesión) |
| `--lan --lan-admin` | como después de `wifi lan on` |
| `--speed 2` | reproduce al doble de velocidad |
| `--no-loop` | no repite la grabación |

El simulador simplifica algunas cosas (por ejemplo, el zumbador y la decodificación de los
botones); la lista completa está al principio del script.

## Siguiente paso {#next}

[Prueba en banco](bench-test.md): comprueba la placa antes de llevarla al coche.
