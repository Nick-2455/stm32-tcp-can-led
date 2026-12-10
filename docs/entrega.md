# Entrega del proyecto: botón → TCP → (CAN → LED)

Documento para explicar el proyecto y repartir trabajo. Cada sección distingue
**Implementado**, **Pendiente** y **Propuesta** (diseño aún no acordado).

Base actual: rama `feat/cubeide-migration`. Cada placa es un proyecto STM32CubeIDE con su `.ioc`
(STM32CubeMX 6.18.1, paquete STM32Cube FW_F7 V1.17.4, HAL ETH nueva y LwIP 2.1.2).

## 1. Arquitectura

```mermaid
flowchart LR
    BTN["Botón USER (PA0)"] --> C
    subgraph C["placa-cliente · STM32F769I-DISCO<br/>192.168.77.1"]
    end
    R["Cliente de Richie (propuesta)<br/>192.168.77.3"]
    C -- "TCP :5000 · petición 6 B" --> S
    S -- "respuesta 6 B" --> C
    R -. "TCP :5000 (pendiente)" .-> S
    subgraph S["placa-servidor · STM32F769I-DISCO<br/>192.168.77.2"]
        LD1["LD1 rojo · destello de 200 ms al aceptar"]
    end
    S -- "CAN1 250 kbit/s · ID 0x700 · alterna" --> N["Nodo LM3S2110<br/>LED remoto"]
```

| Etapa | Estado |
| --- | --- |
| Botón → cliente → TCP → servidor valida → respuesta | **Implementado.** Pasa las pruebas en PC (`make test`, incluida la pila lwIP 2.1.2 real) y compila en STM32CubeIDE sin avisos. **Sin probar en placa** desde la migración a HAL 1.17 (ver issue #1). |
| Servidor → LD1 rojo local | **Implementado** con `BSP_LED_On/Off(LED1)`. Sin probar en placa. |
| Trazas por UART1 | **Implementado.** `printf` por USART1 (PA9/PA10, 115200 8N1, puerto COM virtual del ST-LINK). |
| Segundo cliente (Richie) | **Pendiente.** Contrato propuesto en `docs/cliente-adicional.md`. |
| Servidor → CAN → LED en LM3S2110 | **Implementado** (sección 5). Probado en placa con la base anterior y BS1 13 / BS2 4; con la base CubeIDE y los segmentos del curso (BS1 15 / BS2 2), **sin probar en placa**. |

## 2. Contrato de mensajes (implementado)

Definido en `Core/Inc/app.h` (idéntico en ambos proyectos; `make test` lo comprueba). Una conexión TCP
por evento, puerto **5000**, trama fija de **6 bytes**.

| Byte | Campo | Valor |
| --- | --- | --- |
| 0 | magic | `0x54` |
| 1 | tipo | petición `0x01` · respuesta `0x81` ACCEPTED · `0x82` BAD_REQUEST |
| 2–5 | secuencia | entero de 32 bits big-endian, elegido por el cliente |

Ejemplo: petición `54 01 00 00 00 11` → respuesta `54 81 00 00 00 11`.

Reglas del servidor (`placa-servidor/Core/Src/app_servidor.c`):
- Máquina de estados `serverState_t`: `st_SRV_NO_LISTENER` (reintenta `tcp_listen` cada 1000 ms),
  `st_SRV_LISTENING`, `st_SRV_CONNECTED` y `st_SRV_PANIC`.
- Valida solo los bytes 0–1. Si son válidos, cambia el byte 1 a `0x81`; si no, responde `54 82` en los bytes 0–1. En ambos casos devuelve los bytes 2–5 tal como llegaron.
- Al aceptar una petición, enciende LD1 durante 200 ms sin bloquear. Otra aceptación reinicia ese plazo; `BAD_REQUEST` no enciende el LED ni prolonga el destello.
- Cada aceptación encola un cambio del LED remoto por CAN (sección 5); `BAD_REQUEST` no envía nada.
- Atiende **una conexión a la vez**: si llega otra mientras hay una abierta, la rechaza (`ERR_MEM`).
- Comprueba `tcp_sndbuf()` antes de cada `tcp_write()`.
- Cierra una conexión inactiva a los 5000 ms y lleva los contadores `server_accepted` y `server_rejected`, que imprime por UART1.

Reglas del cliente (`placa-cliente/Core/Src/app_cliente.c`):
- Máquina de estados `clientState_t`: `st_IDLE`, `st_CONNECTING`, `st_SENDING`, `st_WAITING`, `st_CLOSING` y `st_PANIC` (con `last_st` para la recuperación).
- El botón se lee con `BSP_PB_GetState(BUTTON_USER)` y tiene antirrebote de 50 ms. Cada pulsación válida abre una conexión y envía una trama con la secuencia incrementada.
- Tiempos límite: 3000 ms para conectar y 2000 ms para recibir la respuesta.
- Comprueba magic, tipo y que la secuencia de la respuesta coincida con la enviada.
- Resultados (`clientResult_t`): `IDLE 0`, `CONNECTING 1`, `WAITING 2`, `ACCEPTED 3`, `REJECTED 4`, `PROTOCOL_ERROR 5`, `NO_LINK 6`, `TIMEOUT 7`, `TCP_ERROR 8`. Cada cambio se imprime por UART1.

**Significado de `0x81`:** la petición tenía el formato correcto. El servidor inicia el destello local al validarla; `0x81` no confirma el estado físico de LD1 ni la ejecución en el nodo CAN (sección 5).

## 3. Conexiones

| Enlace | Detalle |
| --- | --- |
| Ethernet | RJ45 de cada placa → cable directo o switch aislado. IP estática /24, sin gateway ni DHCP. |
| Direcciones | cliente `192.168.77.1`, MAC `02:00:00:00:77:01` · servidor `192.168.77.2`, MAC `02:00:00:00:77:02` |
| PHY | LAN8742A en RMII (PA1/PA2/PA7, PC1/PC4/PC5, PG11/PG13/PG14, AF11), driver BSP `lan8742` |
| Reloj | HSE 25 MHz (cristal) → PLL (M=25, N=432, P=2, Q=9) → SYSCLK 216 MHz, APB1 54 MHz, APB2 108 MHz |
| Botón | PA0, botón azul USER del cliente, activo en alto |
| LED local del servidor | LD1 rojo, PJ13 (`LED1` del BSP) |
| Trazas | USART1 PA9 TX / PA10 RX, 115200 8N1, por el USB del ST-LINK |
| Programación | ST-LINK por USB de cada placa (`docs/classroom-tests.md`) |
| CAN | servidor CAN1: PB8 RX / PB9 TX (AF9) → transceptor del shield → bus con terminación → LM3S2110 |

## 4. Qué hace cada placa

**Cliente.** Detecta la pulsación, abre la conexión TCP, envía la petición, espera la respuesta y guarda el resultado. No usa LEDs.

**Servidor.** Escucha en el puerto 5000, valida la trama, responde y lleva contadores. LD1 arranca apagado y destella al aceptar una petición. La orden para alternar el LED remoto se procesa por CAN en paralelo a TCP.

**Común a ambas.** Proyecto STM32CubeIDE sin RTOS. LwIP 2.1.2 en modo Raw API (`NO_SYS = 1`) con
`MX_LWIP_Process()` en el `while (1)`. Opciones LwIP del curso (`TCP_MSS 536`, `TCP_WND 2144`,
`TCP_SND_BUF 1072`, `MEM_SIZE 1600`, ICMP/UDP/TCP habilitados, DHCP deshabilitado). Datos, pila y
*heap* en SRAM1; descriptores DMA de Ethernet en SRAM2 (`0x2007C000`), marcados como memoria
*device* por la región 1 de la MPU. Las cachés L1 no se activan.

**LM3S2110.** Nodo CAN esclavo existente del laboratorio CanLed. Enciende o apaga su LED con ID `0x700`, DLC 1, datos `01`/`00`. Sus botones UP/DOWN generan el ID `0x34`, que **no** indica el estado del LED.

## 5. Etapa CAN/LED (implementada)

CAN1 en modo normal a **250 kbit/s** con el reloj del proyecto (**APB1 = 54 MHz**, SYSCLK 216 MHz desde HSE):

| Modo | Prescaler | Tq | BS1 | BS2 | SJW | Bit | Muestreo |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Normal (bus con LM3S2110, en uso) | 12 | 222,22 ns | 15 | 2 | 1 | 18 tq = 4 µs | 88,9 % |
| Loopback (prueba sin bus) | 27 | 500 ns | 6 | 1 | 1 | 8 tq = 4 µs | 87,5 % |

`can_led.h` comprueba en compilación que prescaler y segmentos dan 250 kbit/s exactos, y `main.c` mide
PCLK1 al arrancar. Si el reloj no coincide o falla `HAL_CAN_Start()`, el servidor sigue atendiendo TCP
(`can_ready = 0`). Un fallo de `HAL_CAN_Init()` dentro de `MX_CAN1_Init()` sí llama a `Error_Handler()`,
como genera CubeMX.

Cada petición aceptada intenta encolar un cambio de estado. Se envían tramas de datos estándar
(`CAN_TxHeaderTypeDef TxCAN`: `CAN_ID_STD`, `CAN_RTR_DATA`, ID `0x700`, DLC 1) con el byte `01`
(encender) o `00` (apagar), tras comprobar `HAL_CAN_GetTxMailboxesFreeLevel() > 0` y con
`HAL_CAN_AddTxMessage()`. Hay una trama en curso y hasta cuatro cambios pendientes; si la cola está
llena, se descarta la nueva orden sin cambiar la respuesta TCP. El servidor consulta el buzón sin
bloquear; si no termina en 100 ms, solicita su cancelación (`HAL_CAN_AbortTxRequest`). Solo confirma
el nuevo estado ordenado al leer `RQCP` y `TXOK` del mismo buzón. Eso indica un ACK en el bus, no que
el LM3S2110 haya ejecutado la orden.

**Respuesta TCP sin cambios:** `0x81` significa únicamente que la trama era válida. No se implementan
`0x83` (`CAN_SENT`), `0x84` (`EXECUTED`) ni `0x85` (`CAN_ERROR`). El cliente no recibe diagnósticos CAN.

| Diagnóstico (SWD y UART1) | Significado |
| --- | --- |
| `can_pclk_hz`, `can_ready` | PCLK1 medido en Hz y disponibilidad de CAN tras el arranque (`0` o `1`). |
| `server_can_queued` | Tramas entregadas a un buzón de transmisión. |
| `server_can_ok` | Tramas reconocidas por el bus. |
| `server_can_failed` | Órdenes no enviadas al buzón, completadas sin `TXOK` o canceladas por superar el plazo. |
| `server_can_dropped` | Órdenes descartadas al llenarse la cola. |
| `server_can_led_on` | Último estado ordenado con ACK (`0` al arrancar); no es una lectura del LED. |

**Prueba en placa (2026-12-10, base anterior, BS1 13 / BS2 4):** 8 pulsaciones del cliente →
`server_accepted` 8, `server_can_ok` 8, `server_can_failed` 0, `ESR` 0. Con la base CubeIDE se usan los
segmentos del curso (BS1 15 / BS2 2): hay que repetir la prueba. Si el LM3S2110 no respondiera con
ellos, volver a `CAN_BS1_13TQ` / `CAN_BS2_4TQ` en `MX_CAN1_Init()` y en `can_led.h`.

**Si CAN no responde** (`server_can_ok` no sube, `server_can_failed` sí, `ESR` con `LEC = 101` *bit
dominant error* y RX siempre recesivo): desconectar y volver a conectar el micro USB de la placa
servidor. En la prueba ocurrió tras varias reprogramaciones, falló igual con el firmware de `CanLed` y
se resolvió solo con ese ciclo de alimentación. La causa exacta no está demostrada.

Otras notas:
- Prueba independiente del servidor sin bus: modo Loopback con los parámetros de la tabla, con
  `CAN1_RX = PA11` (`GPIO_PULLUP`, `GPIO_AF9_CAN1` en `HAL_CAN_MspInit`) y `CAN1_TX = PA12` (`GPIO_NOPULL`).
- Si se añade recepción: filtro `CAN_FILTERMODE_IDMASK` / `CAN_FILTERSCALE_32BIT` con
  `FilterIdHigh = 0x34 << 5` y `FilterMaskIdHigh = 0x07FF << 5`, `HAL_CAN_ActivateNotification(CAN_IT_RX_FIFO0_MSG_PENDING)`
  y `HAL_CAN_RxFifo0MsgPendingCallback()`, con variables compartidas `volatile`.
- El BSP de la Discovery usa PB8/PB9 como I2C1 externo (`DISCOVERY_EXT_I2Cx`). El servidor no debe
  llamar a funciones BSP que lo inicialicen (EEPROM, cámara).

## 6. Pendiente, en orden

1. Probar en las dos placas la base migrada (driver ETH de HAL 1.17 y CAN con BS1 15 / BS2 2) y comprobar si el `TIMEOUT` del issue #1 persiste (`docs/depuracion.md`).
2. Abrir cada `.ioc` en STM32CubeMX 6.18.1 y confirmar que lo acepta sin cambios (ver `README.md`, «Regenerar con CubeMX»).
3. Integrar el segundo cliente (`docs/cliente-adicional.md`).
