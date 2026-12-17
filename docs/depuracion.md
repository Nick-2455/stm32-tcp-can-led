# Guía de depuración del TIMEOUT (issue #1)

> **Histórico.** Esta guía describe el fallo del driver de Ethernet del HAL V1.2.5 usado en
> [`legacy/`](../legacy/). Los proyectos actuales usan el driver de Ethernet de HAL 1.17
> generado por CubeMX, que siempre reactiva el DMA de transmisión. Si el `TIMEOUT` se repite con
> la versión CubeMX, abre un issue nuevo con la salida de la UART de ambas placas.

Objetivo: reproducir exactamente el fallo y razonar con documentación de ST antes de cambiar
código. **No** añadir barreras, *polling* ni aumentar tiempos límite a ciegas. Eso ya se probó:
un `__DSB` en TX y un *poll* periódico no lo resolvieron.

## 1. Reproducir el commit exacto

```sh
git fetch origin
git switch feat/tcp-client-server   # firmware e192f97 o posterior sin cambios en common/ ni placa-*/
git status --short                  # debe estar limpio; no programes imágenes de un árbol sucio
make test && make -j6 firmware
```

Programa cada placa con su `placa-*/build/*.elf` (procedimiento en `docs/classroom-tests.md`) e
identifica los roles cada vez: el número de serie del ST-LINK no es fijo entre sesiones.

## 2. Síntoma observado

| Observación | Valor |
| --- | --- |
| Cliente tras pulsar | `client_result = 7` (TIMEOUT), sin bytes de respuesta nuevos |
| Servidor | `server_accepted` aumenta: la petición llega y se valida |
| Descriptor TX del servidor con la respuesta | `0xB0100000` (OWN = 1), 60 bytes, pendiente indefinidamente |
| `ETH->DMASR` servidor | `0x00660444` |
| `ETH->DMAOMR` servidor | `0x02202006` (ST = 1, TX arrancado) |
| Con *breakpoints* en la transmisión del HAL | funcionó una vez (secuencia 3). Es sensible a la temporización, **no** prueba un arreglo. |

## 3. Lectura de los registros (verificar contra RM0410)

Decodificación de `DMASR = 0x00660444` con la tabla de bits del manual de referencia. Confírmala
en el documento antes de basar cualquier decisión en ella:

- bit 2 `TBUS` = 1: el DMA encontró un descriptor TX que no le pertenecía.
- bits 22:20 `TPS` = `110`: proceso de transmisión **suspendido**.
- bits 19:17 `RPS` = `011`: recepción activa, esperando paquetes.

Hipótesis a demostrar, no a aplicar: el DMA lee el descriptor antes de ver `OWN = 1` y se
suspende. El HAL solo escribe `DMATPDR` (*poll demand*) si en ese instante ya ve `TBUS`. Si la
suspensión ocurre justo después de esa comprobación, nadie vuelve a despertar al DMA. Revisar
`HAL_ETH_TransmitFrame` en `vendor/Drivers/STM32F7xx_HAL_Driver/Src/stm32f7xx_hal_eth.c`
(alrededor de las líneas 671–764).

## 4. Documentación de ST que hay que revisar

| Documento | Qué buscar |
| --- | --- |
| **RM0410** (manual de referencia STM32F76xxx/77xxx), capítulo Ethernet | Diagrama de estados del DMA TX, condición de suspensión, `ETH_DMATPDR`, bits `TBUS`/`TPS` de `DMASR`, orden de escritura de `TDES0.OWN` |
| **ES0334** (errata de STM32F76x/77x) | Erratas de Ethernet DMA y TX *poll demand* |
| HAL `stm32f7xx_hal_eth.c` de **STM32Cube_FW_F7 V1.17.x** (driver nuevo) | Si escribe `DMATPDR` de forma incondicional tras ceder el descriptor, y con qué barrera |
| **AN4667** (arquitectura y rendimiento de STM32F7) | Orden de accesos a SRAM1 entre CPU y DMA, *write buffer* |

## 5. Criterio para aceptar un cambio

1. Una cita del manual o de la errata que explique el mecanismo.
2. Una captura **sin depurador** que muestre el estado antes y después del cambio (registros
   anteriores y `TPS`).
3. Al menos 10 pulsaciones seguidas con `ACCEPTED` sin depurador. Además, `make test` debe pasar.

Registra cada intento, también los fallidos, como comentario en el issue #1.
