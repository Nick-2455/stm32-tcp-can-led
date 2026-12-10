# Entrega del proyecto: botón → TCP → CAN → LED

Documento para explicar el proyecto y repartir trabajo. Cada sección distingue
**Implementado**, **Pendiente** y **Propuesta** (diseño aún no acordado).

Base de comunicación TCP: rama `feat/tcp-client-server`, commit `e192f97` (2026-12-10). El destello local de LD1 se añadió en `feat/server-led`.

## 1. Arquitectura

```mermaid
flowchart LR
    BTN["Botón USER (PA0)"] --> C
    subgraph C["Placa cliente · STM32F769I-DISCO<br/>192.168.77.1"]
    end
    R["Cliente de Richie (propuesta)<br/>192.168.77.3"]
    C -- "TCP :5000 · petición 6 B" --> S
    S -- "respuesta 6 B" --> C
    R -. "TCP :5000 (pendiente)" .-> S
    subgraph S["Placa servidor · STM32F769I-DISCO<br/>192.168.77.2"]
        LD1["LD1 rojo · destello de 200 ms al aceptar"]
    end
    S -. "CAN1 250 kbit/s · ID 0x700 (prueba física pendiente)" .-> N["Nodo LM3S2110<br/>LED remoto"]
```

Versión visual en español: `design/stm32-tcp-flow/01-flow.html` (fuera de este repo).

| Etapa | Estado |
| --- | --- |
| Botón → cliente → TCP → servidor valida → respuesta | **Implementado.** Pasa todas las pruebas offline, incluida la pila lwIP real (`make test`). En hardware el servidor recibe y acepta la petición, pero el cliente termina en `TIMEOUT` (issue #1). |
| Servidor → LD1 rojo local | **Implementado.** Cada petición válida activa un destello de 200 ms. Verificado en pruebas offline; falta probarlo en la placa. |
| Segundo cliente (Richie) | **Pendiente.** Contrato propuesto en `docs/cliente-adicional.md`. |
| Servidor → CAN → LED en LM3S2110 | **Implementado y verificado offline.** Falta la prueba física con el shield, el bus y el LM3S2110 (sección 5). |

## 2. Contrato de mensajes (implementado)

Definido en `common/app.h`. Una conexión TCP por evento, puerto **5000**, trama fija de **6 bytes**.

| Byte | Campo | Valor |
| --- | --- | --- |
| 0 | magic | `0x54` |
| 1 | tipo | petición `0x01` · respuesta `0x81` ACCEPTED · `0x82` BAD_REQUEST |
| 2–5 | secuencia | entero de 32 bits big-endian, elegido por el cliente |

Ejemplo: petición `54 01 00 00 00 11` → respuesta `54 81 00 00 00 11`.

Reglas del servidor (`placa-servidor/app.c`):

- Valida solo los bytes 0–1. Si son válidos, cambia el byte 1 a `0x81`; si no, responde `54 82` en los bytes 0–1. En ambos casos devuelve los bytes 2–5 tal como llegaron.
- Al aceptar una petición, enciende su LD1 rojo durante 200 ms y encola una orden CAN sin bloquear. Otra aceptación reinicia el plazo de LD1. `BAD_REQUEST` no enciende el LED, no prolonga el destello ni encola una orden.
- Atiende **una conexión a la vez**: si llega otra mientras hay una abierta, la rechaza (`ERR_MEM`).
- Cierra una conexión inactiva a los 5000 ms y lleva los contadores `server_accepted` y `server_rejected`.

Reglas del cliente (`placa-cliente/app.c`):

- El botón tiene antirrebote de 50 ms. Cada pulsación válida abre una conexión y envía una trama con la secuencia incrementada.
- Tiempos límite: 3000 ms para conectar y 2000 ms para recibir la respuesta.
- Comprueba magic, tipo y que la secuencia de la respuesta coincida con la enviada.
- Resultados: `IDLE 0`, `CONNECTING 1`, `WAITING 2`, `ACCEPTED 3`, `REJECTED 4`, `PROTOCOL_ERROR 5`, `NO_LINK 6`, `TIMEOUT 7`, `TCP_ERROR 8`.

**Significado de `0x81`:** la petición tenía el formato correcto. El servidor inicia el destello local al validarla; `0x81` no confirma el estado físico de LD1 ni la ejecución en el nodo CAN (sección 5).

## 3. Conexiones

| Enlace | Detalle |
| --- | --- |
| Ethernet | RJ45 de cada placa → cable directo o switch aislado. IP estática /24, sin gateway ni DHCP. |
| Direcciones | cliente `192.168.77.1`, MAC `02:00:00:00:77:01` · servidor `192.168.77.2`, MAC `02:00:00:00:77:02` |
| PHY | LAN8742A en RMII (PA1/PA2/PA7, PC1/PC4/PC5, PG11/PG13/PG14, AF11) |
| Botón | PA0, botón azul USER del cliente, activo en alto |
| LED local del servidor | LD1 rojo, PJ13, activo en alto (UM2033) |
| Programación | ST-LINK por USB de cada placa (`STM32_Programmer_CLI`, ver `docs/classroom-tests.md`) |
| CAN (prueba física pendiente) | servidor CAN1: PB8 RX / PB9 TX (AF9) → transceptor del shield → bus con terminación → LM3S2110 |

## 4. Qué hace cada placa

**Cliente.** Detecta la pulsación, abre la conexión TCP, envía la petición, espera la respuesta y guarda el resultado. No tiene LEDs propios.

**Servidor.** Escucha en el puerto 5000, valida la trama, responde y lleva contadores. LD1 arranca apagado y destella al aceptar una petición. La orden para alternar el LED remoto se procesa por CAN en paralelo a TCP.

**Común a ambas.** Firmware bare-metal con lwIP 2.0.3 en modo raw API (`NO_SYS`). Memoria en SRAM1 (`0x20020000`, 368 KB) para que el DMA de Ethernet pueda acceder a ella. Cachés desactivadas. Consulta periódica del enlace del PHY.

**LM3S2110 (prueba física pendiente).** Nodo CAN esclavo existente del laboratorio CanLed. Enciende o apaga su LED con ID `0x700`, DLC 1, datos `01`/`00`. Sus botones UP/DOWN generan el ID `0x34`, que **no** indica el estado del LED.

## 5. Etapa CAN/LED (implementada y probada en placa)

CAN1 conserva el reloj HSI y funciona en modo normal a **250 kbit/s**: PCLK1 **54 MHz**, prescaler **12**, BS1 13, BS2 4 y SJW 1. Se comprueba PCLK1 al arrancar. Si el reloj no coincide o falla la inicialización de CAN, el servidor sigue atendiendo TCP.

Cada petición aceptada intenta encolar un cambio de estado. Se envían tramas de datos estándar con ID `0x700`, DLC 1 y un byte `01` (encender) o `00` (apagar). Hay una trama en curso y hasta cuatro cambios pendientes. Si la cola está llena, se descarta la nueva orden sin cambiar la respuesta TCP. El servidor consulta el buzón sin bloquear; si no termina en 100 ms, solicita su cancelación. Solo confirma el nuevo estado ordenado al leer `RQCP` y `TXOK` del mismo buzón. Eso indica un ACK en el bus, no que el LM3S2110 haya ejecutado la orden.

**Respuesta TCP sin cambios:** `0x81` significa únicamente que la trama era válida. Por decisión del usuario no se implementan `0x83` (`CAN_SENT`), `0x84` (`EXECUTED`) ni `0x85` (`CAN_ERROR`). El cliente no recibe diagnósticos CAN.

| Diagnóstico por SWD | Significado |
| --- | --- |
| `can_pclk_hz`, `can_ready` | PCLK1 medido en Hz y disponibilidad de CAN tras el arranque (`0` o `1`). |
| `server_can_queued` | Tramas entregadas a un buzón de transmisión. |
| `server_can_ok` | Tramas reconocidas por el bus. |
| `server_can_failed` | Órdenes no enviadas al buzón, completadas sin `TXOK` o canceladas por superar el plazo. |
| `server_can_dropped` | Órdenes descartadas al llenarse la cola. |
| `server_can_led_on` | Último estado ordenado con ACK (`0` al arrancar); no es una lectura del LED. |

**Prueba en placa (2026-12-10):** 8 pulsaciones del cliente → `server_accepted` 8, `server_can_ok` 8, `server_can_failed` 0, `ESR` 0. Queda sin probar que TCP siga respondiendo sin shield o sin ACK (está cubierto solo por los tests de host).

**Si CAN no responde** (`server_can_ok` no sube, `server_can_failed` sí, `ESR` con `LEC = 101` *bit dominant error* y RX siempre recesivo): desconectar y volver a conectar el micro USB de la placa servidor. En la prueba ocurrió tras varias reprogramaciones, falló igual con el firmware de `CanLed` y se resolvió solo con ese ciclo de alimentación. La causa exacta no está demostrada.

**Al leer por SWD:** justo después de un reset, `can_ready` y `can_pclk_hz` pueden leerse en `0` porque la inicialización aún no ha terminado; espera unos segundos.

## 6. Pendiente, en orden

1. Resolver el `TIMEOUT` en hardware (issue #1; guía en `docs/depuracion.md`).
2. Integrar el segundo cliente (`docs/cliente-adicional.md`).
