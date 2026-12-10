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
    S -. "CAN1 250 kbit/s · ID 0x700 (pendiente)" .-> N["Nodo LM3S2110<br/>LED remoto"]
```

| Etapa | Estado |
| --- | --- |
| Botón → cliente → TCP → servidor valida → respuesta | **Implementado.** Pasa las pruebas en PC (`make test`, incluida la pila lwIP 2.1.2 real) y compila en STM32CubeIDE sin avisos. **Sin probar en placa** desde la migración a HAL 1.17 (ver issue #1). |
| Servidor → LD1 rojo local | **Implementado** con `BSP_LED_On/Off(LED1)`. Sin probar en placa. |
| Trazas por UART1 | **Implementado.** `printf` por USART1 (PA9/PA10, 115200 8N1, puerto COM virtual del ST-LINK). |
| Segundo cliente (Richie) | **Pendiente.** Contrato propuesto en `docs/cliente-adicional.md`. |
| Servidor → CAN → LED en LM3S2110 | **Pendiente.** Diseño propuesto en la sección 5. |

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
| CAN (pendiente) | servidor CAN1: PB8 RX / PB9 TX (AF9) → transceptor del shield → bus con terminación → LM3S2110 |

## 4. Qué hace cada placa

**Cliente.** Detecta la pulsación, abre la conexión TCP, envía la petición, espera la respuesta y guarda el resultado. No usa LEDs.

**Servidor.** Escucha en el puerto 5000, valida la trama, responde y lleva contadores. LD1 arranca apagado y destella al aceptar una petición.

**Común a ambas.** Proyecto STM32CubeIDE sin RTOS. LwIP 2.1.2 en modo Raw API (`NO_SYS = 1`) con
`MX_LWIP_Process()` en el `while (1)`. Opciones LwIP del curso (`TCP_MSS 536`, `TCP_WND 2144`,
`TCP_SND_BUF 1072`, `MEM_SIZE 1600`, ICMP/UDP/TCP habilitados, DHCP deshabilitado). Datos, pila y
*heap* en SRAM1; descriptores DMA de Ethernet en SRAM2 (`0x2007C000`), marcados como memoria
*device* por la región 1 de la MPU. Las cachés L1 no se activan.

**LM3S2110 (pendiente).** Nodo CAN esclavo existente del laboratorio CanLed. Enciende o apaga su LED con ID `0x700`, DLC 1, datos `01`/`00`. Sus botones UP/DOWN generan el ID `0x34`, que **no** indica el estado del LED.

## 5. Diseño de la etapa CAN/LED (propuesta)

CAN1 a 250 kbit/s con el reloj real del proyecto (**APB1 = 54 MHz**, SYSCLK 216 MHz desde HSE):

| Modo | Prescaler | Tq | BS1 | BS2 | SJW | Bit | Muestreo |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Normal (bus con LM3S2110) | 12 | 222,22 ns | 15 | 2 | 1 | 18 tq = 4 µs | 88,9 % |
| Loopback (prueba sin bus) | 27 | 500 ns | 6 | 1 | 1 | 8 tq = 4 µs | 87,5 % |

La propuesta anterior (prescaler 10, BS1 13, BS2 4) suponía PCLK1 = 45 MHz. Con los 54 MHz reales
daría 54 MHz / 10 / 18 = **300 kbit/s** y el LM3S2110 no la entendería.

Implementación prevista con las funciones HAL del curso:
- Transmisión: `CAN_TxHeaderTypeDef TxCAN` (`IDE = CAN_ID_STD`, `RTR = CAN_RTR_DATA`, `StdId = 0x700`, `DLC = 1`, `TransmitGlobalTime = DISABLE`), `HAL_CAN_Start()`, `HAL_CAN_GetTxMailboxesFreeLevel() > 0` y `HAL_CAN_AddTxMessage()`.
- Recepción: filtro `CAN_FILTERMODE_IDMASK` / `CAN_FILTERSCALE_32BIT` con `FilterIdHigh = 0x34 << 5` y `FilterMaskIdHigh = 0x07FF << 5`; `HAL_CAN_ActivateNotification(CAN_IT_RX_FIFO0_MSG_PENDING)` y `HAL_CAN_RxFifo0MsgPendingCallback()`. Las variables compartidas con el *callback* deben ser `volatile`.
- Prueba independiente del servidor: modo Loopback. Sin shield, con `CAN1_RX = PA11` (`GPIO_PULLUP`, `GPIO_AF9_CAN1` en `HAL_CAN_MspInit`) y `CAN1_TX = PA12` (`GPIO_NOPULL`).
- Ojo: el BSP de la Discovery usa PB8/PB9 como I2C1 externo (`DISCOVERY_EXT_I2Cx`). El servidor no debe llamar a funciones BSP que lo inicialicen (EEPROM, cámara) cuando PB8/PB9 sean CAN.

**Distinguir recepción TCP de ejecución real.** Ampliar las respuestas sin cambiar el tamaño de la trama:

| Código | Significado | Evidencia que lo justifica |
| --- | --- | --- |
| `0x81` ACCEPTED | trama válida (comportamiento actual) | validación |
| `0x83` CAN_SENT | trama CAN reconocida por el bus | `TXOK` de CAN1. Solo prueba que algún nodo hizo ACK. |
| `0x84` EXECUTED | el nodo confirmó el cambio del LED | trama de estado del LM3S2110, p. ej. ID `0x701` (hay que confirmarlo) |
| `0x85` CAN_ERROR | error, bus-off o timeout de CAN | registros de error de CAN1 |

`EXECUTED` solo es posible si el LM3S2110 envía una confirmación. Su firmware actual no documenta ninguna. Si no se puede reprogramar, lo honesto es responder `0x83` y no prometer más.

**Preguntas abiertas (requieren hardware o al profesor):**
1. ¿El shield CAN va montado en la placa servidor? ¿Qué transceptor tiene (p. ej. SN65HVD230, MCP2551)? ¿Lo alimenta a 3.3 V o a 5 V?
2. ¿Se puede reprogramar el LM3S2110 para que envíe una trama de estado?
3. ¿Dónde están las resistencias de terminación de 120 Ω del bus?
4. ¿Qué acción concreta dispara cada pulsación: alternar el LED, o un cliente enciende y otro apaga?

## 6. Pendiente, en orden

1. Probar en las dos placas la base migrada (driver ETH de HAL 1.17) y comprobar si el `TIMEOUT` del issue #1 persiste (`docs/depuracion.md`).
2. Abrir cada `.ioc` en STM32CubeMX 6.18.1 y confirmar que lo acepta sin cambios (ver `README.md`, «Regenerar con CubeMX»).
3. Integrar el segundo cliente (`docs/cliente-adicional.md`).
4. Implementar la etapa CAN con respuestas veraces (sección 5).
