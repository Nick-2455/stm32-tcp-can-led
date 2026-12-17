# Placa servidor

Proyecto STM32CubeIDE generado desde [`placa-servidor.ioc`](placa-servidor.ioc). La aplicación está en los bloques `USER CODE` de [`Core/Src/main.c`](Core/Src/main.c); el pull-up de Loopback está en `USER CODE CAN1_MspInit 1` de [`Core/Src/stm32f7xx_hal_msp.c`](Core/Src/stm32f7xx_hal_msp.c) y el interruptor `CAN_LOOPBACK` en `USER CODE EC` de [`Core/Inc/main.h`](Core/Inc/main.h).

## Configuración del `.ioc`

| Bloque | Valor |
| --- | --- |
| Reloj | HSE 25 MHz (cristal), PLLM 25, PLLN 432, PLLP 2, PLLQ 9 → SYSCLK 216 MHz, APB1 54 MHz, APB2 108 MHz |
| ETH | RMII, MAC `02:00:00:00:77:02` |
| LwIP | Sin RTOS, DHCP desactivado, IP `192.168.77.2/24`, PHY LAN8742 (`BSP_COMPONENT_DRIVER`), ICMP/UDP/TCP activos, `TCP_MSS` 536, `TCP_WND` 2144, `TCP_SND_BUF` 1072, `MEM_SIZE` 1600 |
| CAN1 | PB8/PB9, Normal, Prescaler 12, BS1 15, BS2 2, SJW 1 (250 kbit/s, muestreo 88,9 %), Automatic Bus-Off y retransmisión automática |
| USART1 | PA9/PA10, 115200 8N1 (`printf`) |
| I2C4 | PD12/PB7; lo necesita el driver BSP `stm32f769i_discovery.c` |
| SYS | Serial Wire (PA13/PA14) |

Cambios hechos a mano fuera de los bloques `USER CODE`, que se conservan al regenerar:

- Ruta de inclusión `../Drivers/BSP/STM32F769I-Discovery` en `.cproject` (Debug y Release), con `stm32f769i_discovery.c/.h` copiados de FW_F7 V1.17.4.
- Sección `.eth_desc` en `STM32F769NIHX_FLASH.ld` y `STM32F769NIHX_RAM.ld` para los descriptores DMA que `LWIP/Target/ethernetif.c` declara en `.RxDescripSection` y `.TxDescripSection`. Las cachés del Cortex-M7 están desactivadas, así que no hace falta región MPU para el DMA.

## Comportamiento

- Escucha en TCP 5000 y atiende una conexión a la vez; una segunda se rechaza.
- Antes de responder comprueba `tcp_sndbuf()`. Si no hay espacio, devuelve `ERR_MEM` y lwIP reintenta el mismo `pbuf`.
- Cada trama recibida se copia recorriendo la cadena de `pbuf`, y después se llama a `tcp_recved(tpcb, p->tot_len)` y `pbuf_free(p)`.
- Aborta la conexión tras 5 s sin datos (`tcp_poll` cada segundo).
- LD1 (rojo, `BSP_LED_On(LED1)`) se enciende 200 ms con cada petición válida.
- Cada petición válida encola una orden CAN (máximo cuatro pendientes). La máquina de estados `st_CAN_ESPERA` / `st_CAN_ENVIO` / `st_PANIC` envía cuando `HAL_CAN_GetTxMailboxesFreeLevel() > 0`; si en 100 ms no hay buzón libre, descarta la orden. El estado ordenado cambia al entregar la trama al buzón, no cuando el LM3S2110 la ejecuta.
- Si `HAL_CAN_Start()` falla (sin shield o sin bus), el servidor sigue atendiendo TCP.
- Recepción CAN por polling con filtro de 11 bits desplazado `<< 5`: ID `0x34` (botones del LM3S2110) en modo Normal, `0x700` (eco propio) en Loopback.

## Diagnóstico

Por UART (115200) y también por SWD:

| Símbolo | Significado |
| --- | --- |
| `server_accepted`, `server_rejected` | Peticiones válidas e inválidas |
| `can_ready` | `1` si CAN arrancó |
| `server_can_queued` | Tramas entregadas a un buzón |
| `server_can_dropped` | Órdenes descartadas (cola llena o sin buzón libre) |
| `server_can_led_on` | Último estado ordenado (`0` al arrancar) |
| `server_can_rx` | Tramas CAN recibidas |
