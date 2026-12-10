# placa-servidor

Proyecto STM32CubeIDE de la placa servidor (STM32F769I-DISCO, `192.168.77.2`). La lógica está en
`Core/Src/app_servidor.c`; `main.c` llama a `MX_LWIP_Process()` y `server_update()` en el `while (1)`.

El servidor escucha en el puerto TCP 5000 cuando hay enlace Ethernet y atiende una conexión a la vez.
Responde a cada trama completa de seis bytes y guarda como máximo una cadena de pbuf recibida y una
trama de aplicación. Cierra la conexión tras 5 s sin recibir datos o si se pierde el enlace, y vuelve
a admitir conexiones cuando se recupera.

LD1 (PJ13, `LED1` del BSP) arranca apagado. Cada petición válida lo enciende 200 ms sin bloquear; otra
petición válida reinicia el plazo. `BAD_REQUEST` no lo enciende ni prolonga el destello.

Por UART1 (115200 8N1) se imprimen el arranque, los cambios de enlace y los contadores
`server_accepted` / `server_rejected`, que cuentan tramas completas válidas e inválidas. No confirman
la transmisión de la respuesta ni una acción en el nodo CAN, que queda pendiente.

Se puede probar sola desde un PC con Hercules (*TCP Client* a `192.168.77.2:5000`): ver
`docs/classroom-tests.md`.
