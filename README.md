# STM32F769I-DISCO: botón → TCP → CAN → LED
> [Entrega final: montaje, ejecución y funcionamiento de las tres placas](docs/entrega-final.md)

Dos placas STM32F769I-DISCO intercambian una petición y una respuesta por Ethernet/TCP. Al pulsar el botón azul USER del cliente (o acercar un objeto al sensor HC-SR04), el cliente envía una trama al servidor. El servidor la valida, responde `ACCEPTED` o `BAD_REQUEST`, enciende su LD1 rojo 200 ms y envía por CAN1 una orden para alternar el LED del nodo LM3S2110. **`ACCEPTED` solo significa que la trama era válida**: CAN no retrasa ni cambia la respuesta TCP.

Ambos firmwares son proyectos **STM32CubeIDE generados con STM32CubeMX 6.18.1** sobre **STM32Cube FW_F7 V1.17.4** (HAL 1.17, lwIP 2.1.2, BSP STM32F769I-Discovery), siguiendo las reglas de la asignatura. Toda la lógica está dentro de los bloques `/* USER CODE BEGIN ... */` de `Core/Src/main.c`.

| Carpeta | Contenido |
| --- | --- |
| [`placa-servidor/`](placa-servidor/) | `placa-servidor.ioc` y proyecto CubeIDE del servidor (TCP :5000, LD1, CAN1) |
| [`placa-cliente/`](placa-cliente/) | `placa-cliente.ioc` y proyecto CubeIDE del cliente (botón USER, HC-SR04, TCP) |
| [`legacy/`](legacy/) | Implementación anterior con Makefile, HAL V1.2.5 y lwIP 2.0.3, conservada como referencia |
| [`docs/`](docs/) | Entrega, pruebas en clase y guía para un cliente adicional |

## Compilar y programar

Para repetir la prueba con las tres placas, carga `placa-servidor` en el
servidor (`192.168.77.2`), `placa-cliente` en el cliente del botón
(`192.168.77.1`) y [`cliente-sensor-migracion`](cliente-sensor-migracion/)
en el cliente del HC-SR04 (`192.168.77.3`, MAC `02:00:00:00:77:03`).
Conecta los tres puertos Ethernet al mismo switch. Prueba primero el botón
USER y después acerca un objeto a 10 cm del sensor: en ambos casos debe
destellar el LED rojo del servidor.

1. En STM32CubeIDE: *File → Open Projects from File System…* y selecciona `placa-servidor/` o `placa-cliente/`.
2. *Project → Build Project*. El ejecutable queda en `Debug/<placa>.elf`.
3. *Run → Debug As → STM32 C/C++ Application* con el ST-LINK de cada placa.

Para volver a generar el código, abre el `.ioc` en STM32CubeMX y pulsa *Generate Code*. El código de usuario, la ruta del BSP y las secciones del linker se conservan. Si regeneras desde línea de comandos:

```sh
/Applications/STMicroelectronics/STM32CubeMX.app/Contents/MacOs/STM32CubeMX -q script.txt
# script.txt:
#   config load <ruta>/placa-servidor/placa-servidor.ioc
#   project generate
#   exit
```

Si el repositorio está en una carpeta sincronizada con iCloud (`~/Documents`), al regenerar pueden aparecer copias `archivo 2.c` que rompen el enlazado por definiciones duplicadas. Bórralas o mueve el repositorio fuera de iCloud.

## Depuración por UART

`printf` sale por **USART1 (PA9/PA10, 115200 8N1)**, el puerto COM virtual del ST-LINK. La placa no tiene SWO disponible (PB3 está conectado a la microSD). Abre un terminal serie a 115200 baudios para ver conexiones, peticiones, tramas CAN y resultados.

## Red

| Placa | IPv4 / máscara | MAC | TCP |
| --- | --- | --- | --- |
| Cliente | `192.168.77.1/24` | `02:00:00:00:77:01` | Se conecta a `192.168.77.2:5000` |
| Servidor | `192.168.77.2/24` | `02:00:00:00:77:02` | Escucha en el puerto `5000` |

IP estática sin DHCP ni gateway, configurada en el `.ioc` (*LWIP → General Settings*). Conecta las placas con un switch aislado o un cable directo.

## Protocolo

Cada trama TCP tiene exactamente seis bytes:

| Byte | Valor |
| --- | --- |
| 0 | Magic `0x54` |
| 1 | `0x01` petición · `0x81` ACCEPTED · `0x82` BAD_REQUEST |
| 2–5 | Secuencia de 32 bits big-endian, devuelta sin cambios |

Ejemplo: `54 01 00 00 00 01` → `54 81 00 00 00 01`. Una trama completa con magic o tipo incorrectos recibe `54 82` con la misma secuencia. El servidor conserva tramas parciales entre lecturas, procesa en orden varias tramas recibidas juntas y descarta una trama incompleta al cerrarse la conexión. El cliente abre una conexión por pulsación, envía una trama, espera una respuesta y cierra.

Para probar el servidor sin la placa cliente, usa Hercules (*TCP Client*, `192.168.77.2:5000`, envío en HEX `54 01 00 00 00 01`) desde un PC con IP `192.168.77.3/24`.

## CAN

CAN1 en PB8 (RX) / PB9 (TX) con el CAN Shield, 250 kbit/s con APB1 = 54 MHz (Prescaler 12, BS1 15, BS2 2, SJW 1). Tramas de datos estándar ID `0x700`, DLC 1, dato `01`/`00`, alternando el estado ordenado. Para probar sin bus, pon `#define CAN_LOOPBACK 1` en `placa-servidor/Core/Inc/main.h`: el servidor usa Prescaler 27, BS1 6, BS2 1, activa el pull-up de RX y muestra por UART sus propias tramas recibidas. Detalles en el [README del servidor](placa-servidor/README.md).
