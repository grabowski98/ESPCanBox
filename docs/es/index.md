# Presentación

![Logotipo del proyecto: una pantalla de matriz de puntos](../assets/brand/logo-animated.svg)

> [!NOTE]
> **Traducción automática, todavía sin revisar**
>
> Esta página se ha traducido de forma automática; en caso de duda, prevalece la página en inglés.
> Para avisar de un error: [Traducciones](../en/contributing/translations.md#send-your-work).

Este proyecto es un dispositivo abierto basado en ESP32-S3 que se conecta entre el bus CAN del
coche y una radio Android. Puede sustituir a la caja CAN de posventa («la caja», la interfaz CAN)
que viene con la radio.

> [!CAUTION]
> **Proyecto de aficionado, tal cual**
>
> Lo usas bajo tu propia responsabilidad y en tu propio coche. De serie el dispositivo
> **solo escucha** el bus del coche. Para transmitir hace falta una compilación aparte y armarla a
> mano. No lo uses para nada que afecte a la seguridad. Lee [Seguridad](getting-started/safety.md)
> antes de conectar nada.

> [!NOTE]
> **Sin relación con las marcas**
>
> Este proyecto no tiene relación con Peugeot, Stellantis, Simple Soft, Raise, Junsun ni FYT, ni
> cuenta con su respaldo. Sus nombres se citan solo para indicar qué se ha probado.

## Qué hace el dispositivo {#what-the-device-does}

- **Escucha el bus CAN del coche** en modo de solo escucha, con el transceptor silenciado. Ningún
  entorno de compilación, salvo `decoder_tx_wifi`, contiene código de transmisión.
- **Emite los pitidos de los sensores de aparcamiento** por su propio altavoz, a partir de la
  trama `0E1`.
- **Se comunica con la radio** en modo decodificador, por UART, con el protocolo «XP» de la caja
  Simple Soft: botones, pantalla de los sensores de aparcamiento, ordenador de a bordo,
  temperatura exterior, estado del climatizador, puertas y ajustes del vehículo.
- **Controla tres salidas de 12 V** en modo decodificador: ACC (alimentación de la radio),
  iluminación y marcha atrás.
- **Panel web** a través de su propia red Wi-Fi: estado, tramas CAN en directo, consola, grabación
  y actualización del firmware.
- **Consola USB** con un formato de línea fijo (`can0 ID#DATA`, comentarios que empiezan por `#`).

Cómo encajan las piezas: [Cómo funciona](../en/getting-started/how-it-works.md).

[![Resumen del panel web (simulador del dispositivo, tema oscuro)](../assets/screenshots/panel-dashboard.png)](../assets/screenshots/panel-dashboard.png)

## Qué se ha probado {#what-is-tested}

El firmware y la placa se desarrollaron y midieron en **un solo** coche con **una sola** radio:

| Coche | Perfil | Estado |
|---|---|---|
| Peugeot 508 SW, 2015 (PSA AEE2010) | `psa_aee2010` | medido en un coche |
| cualquier coche | `generic` | solo escucha: graba tramas, no envía nada a la radio, salidas de 12 V apagadas |

En el coche de referencia, el bus que llega a la radio va a 125 kbit/s (medido: se recibe sin
errores). Por sus tensiones parece un CAN de baja velocidad tolerante a fallos (low-speed
fault-tolerant); para confirmarlo hace falta un osciloscopio. Detalles:
[Peugeot 508 SW](../en/reference/vehicles/peugeot-508.md).

El árbol de firmware de este repositorio es una reorganización de la versión que funcionaba antes
en el coche de referencia. La versión 2.0.0 compila, pasa las pruebas en el ordenador, se probó en
banco en una placa ESP32-S3-WROOM-1-N16R8 y se probó en un coche el 20-11-2026.

## Por dónde empezar {#where-to-start}

Sigue las páginas en este orden:

1. [Seguridad](getting-started/safety.md): qué puede salir mal y las reglas del proyecto.
2. [Qué necesitas](../en/getting-started/requirements.md): placa, componentes y herramientas.
3. [Inicio rápido](quick-start/flash.md): compila, flashea y abre el panel en tu mesa, sin coche.
4. Después, uno de estos dos caminos:
    - **Tu coche no es el de referencia:** [Adáptalo a tu coche](make-it-yours/porting-checklist.md)
      explica cómo localizar el bus, grabarlo, decodificar las tramas y escribir un perfil.
    - **Tienes el coche y la radio de referencia:** [Instalación en el coche](../en/install-in-car/checklist.md).
5. [Comparte](make-it-yours/contribute.md) tus grabaciones o la descripción de tu coche.

¿Todavía no tienes placa? El simulador del dispositivo ejecuta el panel web en tu ordenador con
una grabación del coche; consulta [Primer arranque](quick-start/first-boot.md).

## Licencias {#licences}

Código Apache-2.0, documentación CC BY 4.0, hardware CERN-OHL-S-2.0. Qué licencia cubre cada
archivo y qué partes de otros proyectos llevan las imágenes de firmware: `README.md` y `NOTICE`
en el repositorio. Autor: grabowski98.
