# placa-servidor

Proyecto STM32CubeIDE de la placa servidor (STM32F769I-DISCO, `192.168.77.2`). La lógica está en
`Core/Src/app_servidor.c`; `main.c` llama a `MX_LWIP_Process()` y `server_update()` en el `while (1)`.

El servidor escucha en el puerto TCP 5000 cuando hay enlace Ethernet y atiende una conexión a la vez.
Responde a cada trama completa de seis bytes y guarda como máximo una cadena de pbuf recibida y una
trama de aplicación. Cierra la conexión tras 5 s sin recibir datos o si se pierde el enlace, y vuelve
a admitir conexiones cuando se recupera.

LD1 (PJ13, `LED1` del BSP) arranca apagado. Cada petición válida lo enciende 200 ms sin bloquear; otra
petición válida reinicia el plazo. `BAD_REQUEST` no lo enciende ni prolonga el destello.

## LED remoto por CAN1

Cada petición aceptada encola un cambio del LED del LM3S2110 (una trama en curso y hasta cuatro
pendientes). CAN1 usa PB8 (RX) y PB9 (TX), AF9, a 250 kbit/s (APB1 54 MHz, prescaler 12, BS1 15,
BS2 2, SJW 1). Las tramas son de datos estándar, ID `0x700`, DLC 1, con `01` (encender) o `00`
(apagar). El estado ordenado empieza apagado y solo cambia cuando el buzón usado informa a la vez de
fin de transmisión y ACK del bus (`RQCP` + `TXOK`); eso no prueba que el LM3S2110 cambiara su LED.
Una trama que no termina en 100 ms se cancela. La respuesta TCP sigue siendo `0x81` aunque CAN no
esté disponible o la cola esté llena. Si CAN deja de responder, ver `docs/entrega.md`, sección 5.

## Diagnóstico

Por UART1 (115200 8N1) se imprimen el arranque (incluido si CAN1 quedó listo), los cambios de enlace,
los contadores `server_accepted` / `server_rejected` y los de CAN (`ok`, `fallidas`, `descartadas` y
el último estado ordenado). Por SWD se pueden leer además `can_ready`, `can_pclk_hz`,
`server_can_queued`, `server_can_ok`, `server_can_failed`, `server_can_dropped` y `server_can_led_on`.
Los contadores TCP cuentan tramas completas válidas e inválidas; no confirman que la respuesta llegara.

Se puede probar sola desde un PC con Hercules (*TCP Client* a `192.168.77.2:5000`): ver
`docs/classroom-tests.md`.
