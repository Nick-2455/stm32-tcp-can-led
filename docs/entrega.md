# Entrega del proyecto: botón → TCP → CAN → LED

Documento para explicar el proyecto y repartir trabajo. Cada sección distingue **Implementado**, **Pendiente** y **Propuesta**.

## 1. Arquitectura

```mermaid
flowchart LR
    BTN["Botón USER (PA0) / HC-SR04"] --> C
    subgraph C["Placa cliente · STM32F769I-DISCO<br/>192.168.77.1"]
    end
    R["Cliente de Richie (propuesta)<br/>192.168.77.3"]
    C -- "TCP :5000 · petición 6 B" --> S
    S -- "respuesta 6 B" --> C
    R -. "TCP :5000 (pendiente)" .-> S
    subgraph S["Placa servidor · STM32F769I-DISCO<br/>192.168.77.2"]
        LD1["LD1 rojo · destello de 200 ms al aceptar"]
    end
    S -- "CAN1 250 kbit/s · ID 0x700" --> N["Nodo LM3S2110<br/>LED remoto"]
```

| Etapa | Estado |
| --- | --- |
| Botón → cliente → TCP → servidor valida → respuesta | **Implementado** en los proyectos CubeMX. Compila sin avisos; falta repetir la prueba en placa con el nuevo driver de Ethernet (HAL 1.17). |
| Servidor → LD1 rojo local | **Implementado** con `BSP_LED_On/Off(LED1)`. Falta probarlo en placa. |
| Servidor → CAN → LED en LM3S2110 | **Implementado.** La versión anterior (`legacy/`) se probó en placa el 2026-12-10 (8 de 8 tramas con ACK); la versión CubeMX, con el nuevo bit timing, falta probarla. |
| Segundo cliente (Richie) | **Pendiente.** Contrato en `docs/cliente-adicional.md`. |

## 2. Estructura según las reglas de la asignatura

- Un `.ioc` por placa (`placa-servidor/placa-servidor.ioc`, `placa-cliente/placa-cliente.ioc`), generado con STM32CubeMX 6.18.1 y FW_F7 V1.17.4.
- Toda la lógica dentro de los bloques `USER CODE` de `Core/Src/main.c`. Solo hay código de usuario adicional en `stm32f7xx_hal_msp.c` (pull-up de RX en Loopback) y en `main.h` (`CAN_LOOPBACK`).
- `MX_LWIP_Process()` se llama en el `while (1)`.
- `printf` por USART1 (115200 8N1); no se usa SWO ni ITM.
- Máquinas de estados con el patrón de `3_C_M7` (`stateMachine_t`, `st_PANIC`, `fcn_*`, `last_st`, `Run_StateMachine`).
- LED y pulsador con el BSP; CAN y TCP solo con las funciones HAL y lwIP de las presentaciones, salvo las excepciones de la sección 6.

## 3. Contrato de mensajes (implementado)

Una conexión TCP por evento, puerto **5000**, trama fija de **6 bytes**.

| Byte | Campo | Valor |
| --- | --- | --- |
| 0 | magic | `0x54` |
| 1 | tipo | petición `0x01` · respuesta `0x81` ACCEPTED · `0x82` BAD_REQUEST |
| 2–5 | secuencia | entero de 32 bits big-endian, elegido por el cliente |

Ejemplo: petición `54 01 00 00 00 11` → respuesta `54 81 00 00 00 11`.

Servidor:

- Valida solo los bytes 0–1. Si son válidos, cambia el byte 1 a `0x81`; si no, responde `54 82`. En ambos casos devuelve los bytes 2–5 tal como llegaron.
- Al aceptar, enciende LD1 durante 200 ms y encola una orden CAN. `BAD_REQUEST` no hace ninguna de las dos cosas.
- Atiende una conexión a la vez y aborta una conexión que pasa 5 s sin datos.

Cliente:

- Antirrebote de 50 ms. Cada pulsación válida abre una conexión y envía una trama con la secuencia incrementada.
- Tiempos límite: 3000 ms para conectar y 2000 ms para recibir la respuesta.
- Comprueba magic, tipo y secuencia.
- Resultados: `IDLE 0`, `CONNECTING 1`, `WAITING 2`, `ACCEPTED 3`, `REJECTED 4`, `PROTOCOL_ERROR 5`, `TIMEOUT 6`, `TCP_ERROR 7`.

## 4. Conexiones

| Enlace | Detalle |
| --- | --- |
| Ethernet | RJ45 de cada placa → cable directo o switch aislado. IP estática /24, sin gateway ni DHCP. |
| Direcciones | cliente `192.168.77.1`, MAC `02:00:00:00:77:01` · servidor `192.168.77.2`, MAC `02:00:00:00:77:02` |
| PHY | LAN8742A en RMII (PA1/PA2/PA7, PC1/PC4/PC5, PG11/PG13/PG14) |
| Botón | PA0, botón azul USER del cliente |
| HC-SR04 (opcional) | Trig PC6 (D1), Echo PJ1 (D2) con divisor 1k/2k |
| LED local del servidor | LD1 rojo, PJ13 |
| UART de depuración | USART1 PA9/PA10 → COM virtual del ST-LINK |
| CAN | servidor CAN1: PB8 RX / PB9 TX (AF9) → transceptor del shield → bus con terminación → LM3S2110 |

## 5. Etapa CAN/LED

CAN1 funciona en modo Normal a **250 kbit/s** con APB1 = **54 MHz** (HSE 25 MHz): Prescaler **12**, BS1 **15**, BS2 **2**, SJW **1** (18 tq, muestreo 88,9 %), como en `6_CAN_CM7`. Si CAN no arranca, el servidor sigue atendiendo TCP.

Cada petición aceptada encola un cambio de estado (máximo cuatro pendientes). Se envían tramas de datos estándar con ID `0x700`, DLC 1 y dato `01` (encender) o `00` (apagar) cuando `HAL_CAN_GetTxMailboxesFreeLevel() > 0`. Si en 100 ms no hay buzón libre, la orden se descarta. El estado ordenado cambia al entregar la trama al buzón; no confirma que el LM3S2110 la ejecutara.

Para probar sin bus, `#define CAN_LOOPBACK 1` en `placa-servidor/Core/Inc/main.h`: Prescaler 27, BS1 6, BS2 1, pull-up en RX y recepción de las propias tramas por polling.

**Respuesta TCP sin cambios:** `0x81` significa únicamente que la trama era válida.

**Si CAN no responde** con el shield conectado: desconecta y vuelve a conectar el micro USB de la placa servidor. En la prueba de 2026-12-10 solo eso lo resolvió; la causa exacta no está demostrada.

## 6. Excepciones al material del curso

- **HC-SR04** en el cliente: usa TIM2 con `HAL_TIM_Base_Start()` y `__HAL_TIM_SET/GET_COUNTER()`, y una espera activa acotada (~11 ms sin sensor). Se mantiene por decisión del equipo.
- **`HAL_GetTick()`** para temporizar el LED, el antirrebote y los tiempos límite.
- **BSP del pulsador:** en FW_F7 V1.17.4 `PB_SET` vale `0`, así que comparar `BSP_PB_GetState(BUTTON_USER) == PB_SET` invertiría la lógica; el código compara con `GPIO_PIN_SET`.
- **Sección `.eth_desc` en el linker** para los descriptores de Ethernet que declara el `ethernetif.c` generado.

## 7. Pendiente, en orden

1. Probar en placa la versión CubeMX (`docs/classroom-tests.md`), incluida la etapa CAN real.
2. Integrar el segundo cliente (`docs/cliente-adicional.md`).
