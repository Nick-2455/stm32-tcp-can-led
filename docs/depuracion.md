# Guía de depuración del TIMEOUT (issue #1)

Objetivo: reproducir exactamente el fallo y razonar con documentación de ST antes de cambiar
código. **No** añadas barreras, *polling* ni aumentes tiempos límite a ciegas.

## 1. Contexto

El `TIMEOUT` se observó con la base anterior (HAL F7 1.2.5 con el driver ETH *legacy* y lwIP 2.0.3):
la petición llegaba al servidor, pero la respuesta (o la propia petición, con la carga útil a ceros)
no se recibía bien. Un `__DSB` en TX y un *poll demand* periódico no lo resolvieron.

La base actual usa el driver ETH de **HAL 1.17** (`HAL_ETH_Transmit`, `HAL_ETH_ReadData`,
recepción *zero-copy*) y **LwIP 2.1.2**, como genera CubeMX. Ese camino es distinto, así que el fallo
puede haber desaparecido o cambiado. **Lo primero es repetir la prueba conjunta** de
`docs/classroom-tests.md` con la base nueva.

## 2. Silicio Rev A

La placa cliente original es **Rev A**. El ejemplo oficial de ST para esta misma placa
(`Projects/STM32F769I-Discovery/Applications/LwIP/LwIP_HTTP_Server_Netconn_RTOS`, `RMII_Thread`)
reinicia la selección RMII mientras no llega ninguna trama unicast buena y se acumulan errores de
CRC. `ethernet_link_check_state()` hace lo mismo cada 100 ms solo si `HAL_GetREVID() == 0x1000`
(bloque `USER CODE BEGIN ETH link code for User BSP`). El arranque imprime el `REV_ID` por UART1.

Esto **no está probado** como causa del issue #1; es la mitigación que ST aplica a esa revisión.

## 3. Qué capturar si vuelve a fallar

Con el depurador (SWD; nunca SWO/ITM, que no está disponible en esta placa), justo después de un
`TIMEOUT`:

| Dato | Dónde |
| --- | --- |
| `REV_ID` y salida de UART1 de ambas placas | terminal serie |
| `client_state`, `client_result`, `client_sequence` | *Expressions* (cliente) |
| `server_state`, `server_accepted`, `server_rejected` | *Expressions* (servidor) |
| `ETH->DMASR`, `ETH->DMAOMR` | *SFRs* |
| `ETH->MMCRGUFCR` (unicast buenas), `ETH->MMCRFCECR` (errores CRC) | *SFRs* |
| `heth.ErrorCode`, `heth.TxDescList.BuffersInUse` | *Expressions* |
| `DMATxDscrTab[i].DESC0` y `DMARxDscrTab[i].DESC0` (bit 31 = OWN) | *Memory*, `0x2007C000` |

Decodifica `DMASR` con la tabla del RM0410 antes de sacar conclusiones (TPS bits 22:20, RPS bits
19:17, TBUS bit 2, RBUS bit 7).

## 4. Documentación de ST que hay que revisar

| Documento | Qué buscar |
| --- | --- |
| **RM0410** (STM32F76xxx/77xxx), capítulo Ethernet | Estados del DMA TX/RX, `ETH_DMATPDR`, contadores MMC |
| **ES0334** (errata STM32F76x/77x) | Erratas de Ethernet y RMII en Rev A |
| HAL `stm32f7xx_hal_eth.c` de STM32Cube FW_F7 V1.17.4 | `HAL_ETH_Transmit`, `HAL_ETH_ReleaseTxPacket`, `HAL_ETH_ReadData` |
| **AN4667** (arquitectura de STM32F7) | Accesos CPU/DMA a SRAM1 y SRAM2 |

## 5. Criterio para aceptar un cambio

1. Una cita del manual o de la errata que explique el mecanismo.
2. Una captura **sin depurador** que muestre el estado antes y después del cambio.
3. Al menos 10 pulsaciones seguidas con `ACCEPTED` sin depurador. Además, `make test` debe pasar.

Registra cada intento, también los fallidos, como comentario en el issue #1.
