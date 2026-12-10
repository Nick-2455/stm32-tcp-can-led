# STM32 TCP → CAN → LED

Dos STM32F769I-DISCO intercambian una petición y una respuesta correlada por Ethernet/TCP. Al
pulsar el botón azul USER (PA0) del cliente, el servidor valida la petición, responde `ACCEPTED` o
`BAD_REQUEST` y hace destellar su LD1 rojo. **`ACCEPTED` solo significa que la petición era
válida.** La etapa CAN hacia el nodo LM3S2110 está pendiente (`docs/entrega.md`, sección 5).

## Estructura

Cada carpeta de placa es un proyecto STM32CubeIDE completo, con la estructura que genera
STM32CubeMX 6.18.1 para el paquete **STM32Cube FW_F7 V1.17.4**:

```text
placa-cliente/ y placa-servidor/
├── placa-*.ioc                  configuración CubeMX (RCC HSE, ETH RMII, LWIP, USART1, I2C4, MPU)
├── .project, .cproject          proyecto STM32CubeIDE (Debug y Release)
├── STM32F769NIHX_FLASH.ld       linker (ver «Desviaciones»)
├── Core/Inc, Core/Src           main.c, stm32f7xx_it.c, stm32f7xx_hal_msp.c, app_*.c
├── LWIP/App, LWIP/Target        lwip.c (MX_LWIP_Init/MX_LWIP_Process), ethernetif.c, lwipopts.h
├── Drivers/                     HAL F7, CMSIS, BSP STM32F769I-Discovery, componente lan8742
└── Middlewares/Third_Party/LwIP LwIP 2.1.2
```

El código propio está dentro de los bloques `/* USER CODE BEGIN … */` o en módulos propios:
`Core/Src/app_cliente.c` / `app_servidor.c` y `Core/Inc/app.h` / `app_tcp.h`. Las dos cabeceras y
`lwipopts.h` deben ser idénticas en ambos proyectos; `make test` lo comprueba.

## Compilar y probar

- **STM32CubeIDE:** *File → Import → Existing Projects into Workspace* y elige la raíz del repositorio;
  aparecen `placa-cliente` y `placa-servidor`. *Build* genera `Debug/<proyecto>.elf`.
- **Línea de comandos** (mismo compilador y opciones que la configuración Debug de CubeIDE):

```sh
make test       # Pruebas en PC: lógica TCP con dobles de la Raw API y con la pila lwIP 2.1.2 real
make firmware   # Compila ambas placas (tools/cubeide.mk) y comprueba el mapa de memoria
```

`GCC_PATH` apunta por defecto a la toolchain GNU Arm 14.3 de STM32CubeIDE; cámbiala con
`make firmware GCC_PATH=/ruta/bin`. Las pruebas en laboratorio están en `docs/classroom-tests.md`.

## Estado de verificación

- Ambos proyectos compilan **sin errores ni avisos** en STM32CubeIDE (importación y *build*
  *headless*, Debug y Release) y con `make firmware`. El mapa de memoria pasa `tests/check_map.py`.
- `make test` pasa: los 10 escenarios TCP y las 3 pruebas independientes de la base anterior (ahora
  contra las máquinas de estados nuevas), y la prueba con lwIP 2.1.2 real para cliente y servidor
  (ARP, *handshake*, checksums y rechazo de una carga útil a ceros con checksum viejo).
- **Sin probar en placa.** El driver ETH cambió (HAL 1.17); el `TIMEOUT` del issue #1 se observó
  con el driver anterior y hay que repetir la prueba (`docs/depuracion.md`).
- Los `.ioc` están escritos a mano con el formato de los `.ioc` reales de la asignatura, porque en
  este equipo no hay STM32CubeMX (STM32CubeIDE 2.x ya no lo integra). **No se han abierto en
  CubeMX.**

## Regenerar con CubeMX

Abre `placa-*.ioc` con STM32CubeMX 6.18.1 y, antes de pulsar *Generate Code*, haz una copia o un
commit. CubeMX conserva los bloques `USER CODE`, pero en este proyecto hay cambios que CubeMX podría
sobrescribir. Después de regenerar, revisa con `git diff`:

1. `LWIP/Target/ethernetif.c`: los bloques `USER CODE` `low_level_output`,
   `ETH link state filter` y `ETH link code for User BSP`. Además, que siga habiendo
   `static uint8_t MACAddr[6]`, `TxConfig.ChecksumCtrl = ETH_CHECKSUM_DISABLE` y la comprobación
   de `LAN8742_Init()`.
2. `LWIP/Target/lwipopts.h`: `CHECKSUM_BY_HARDWARE 0` y los valores del curso.
3. `STM32F769NIHX_FLASH.ld`: CubeMX no lo sobrescribe si ya existe; si se regenerara, vuelve a
   poner las regiones `RAM`/`ETH_DESC` y las secciones `.RxDecripSection`/`.TxDecripSection`.
4. Después, `make test` y `make firmware`.

## Desviaciones respecto a las reglas del curso

| Punto | Qué se hizo y por qué |
| --- | --- |
| `BSP_PB_GetState(BUTTON_USER) == PB_SET` | En el BSP de esta placa `PB_SET` vale `0` y el botón es activo en alto: esa comparación sería verdadera con el botón **suelto**. Se usa `== GPIO_PIN_SET`. |
| I2C4 en el `.ioc` | El BSP base (`stm32f769i_discovery.c`) necesita `HAL_I2C_MODULE_ENABLED`; sin un I2C en el `.ioc`, CubeMX lo quitaría de `stm32f7xx_hal_conf.h` al regenerar. Solo se inicializa (`MX_I2C4_Init`). |
| Linker | Datos, *heap* y pila en SRAM1 (`0x20020000`); descriptores DMA en SRAM2 (`0x2007C000`, región 1 de la MPU como memoria *device*). La DTCM no se usa. |
| Checksums por software | `CHECKSUM_BY_HARDWARE 0`: lwIP calcula y comprueba los checksums, que es lo que verifican las pruebas con lwIP real. |
| `low_level_output` | La HAL 1.17 solo libera un descriptor TX con `HAL_ETH_ReleaseTxPacket()`. La plantilla de ST no lo llama en modo sondeo y el envío quedaría bloqueado (`BUSY`) tras 4 tramas. |
| Error de lectura MDIO | `LAN8742_GetLinkState()` devuelve un valor negativo, que la plantilla trataría como enlace caído y detendría el MAC. Se ignora, igual que en la base anterior. |
| Rev A | Reinicio RMII del ejemplo oficial de ST para esta placa (`docs/depuracion.md`). |
| BSP | Solo se copian `stm32f769i_discovery.c/.h`. LCD, SDRAM, TS y fuentes no se usan; por tanto no aplica comentar `nt35510.h`/`adv7533.h`. |
| `tcp_arg()` | No se usa: no está en la lista de funciones del curso. |

## Ethernet

| Placa | IPv4 / máscara | MAC (administrada localmente) | TCP |
| --- | --- | --- | --- |
| [Cliente](placa-cliente/) | `192.168.77.1/24` | `02:00:00:00:77:01` | Conecta a `192.168.77.2:5000` |
| [Servidor](placa-servidor/) | `192.168.77.2/24` | `02:00:00:00:77:02` | Escucha en el puerto `5000` |

Usa un switch aislado o conecta los RJ45 directamente. Sin gateway, DHCP ni acceso a Internet. No
conectes estas direcciones estáticas a una red compartida.

## Protocolo

TCP es un flujo de bytes. Cada trama mide exactamente seis bytes, sin delimitador ni relleno.

| Offset | Tamaño | Valor |
| --- | --- | --- |
| 0 | 1 | Magic/versión `0x54` |
| 1 | 1 | `0x01` petición; `0x81` ACCEPTED; `0x82` BAD_REQUEST |
| 2 | 4 | Secuencia, entero sin signo big-endian; se devuelve sin cambios |

Ejemplo: `54 01 00 00 00 01` → `54 81 00 00 00 01`. Una trama completa con magic u opcode erróneo
devuelve `BAD_REQUEST` con la misma secuencia: `53 01 00 00 00 02` → `54 82 00 00 00 02`. El
servidor conserva tramas parciales entre lecturas, procesa en orden las tramas que llegan juntas y
descarta una trama final incompleta al cerrarse la conexión, sin responderla. El cliente escribe una
trama por conexión, exige una respuesta coincidente y cierra.

Documentación: [arquitectura, protocolo y CAN](docs/entrega.md), [pruebas en laboratorio](docs/classroom-tests.md),
[depuración del TIMEOUT](docs/depuracion.md) y [cliente adicional](docs/cliente-adicional.md).
