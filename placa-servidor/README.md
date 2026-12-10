# Placa servidor

Compila el firmware para la STM32F769I-DISCO con `make -C placa-servidor` desde la raíz del repositorio. La imagen para el depurador es `placa-servidor/build/placa-servidor.elf`.

El servidor escucha en el puerto TCP 5000 cuando hay enlace Ethernet y atiende una conexión a la vez. Responde a cada trama completa de seis bytes y guarda como máximo una cadena de pbuf recibida y una trama de aplicación. Cierra la conexión tras 5 s sin recibir datos TCP o si se pierde el enlace. El servidor vuelve a admitir conexiones cuando se recupera el enlace.

El LED rojo LD1 (PJ13, activo en alto) arranca apagado. Cada petición válida (`ACCEPTED`) lo enciende durante 200 ms sin bloquear el servidor. Si llega otra petición válida antes de que se apague, el plazo vuelve a contar desde esa aceptación. Una petición inválida (`BAD_REQUEST`) no lo enciende ni prolonga el destello.

Consulta por SWD `server_accepted` y `server_rejected`: cuentan peticiones completas válidas e inválidas, respectivamente. No confirman la transmisión de la respuesta ni una acción en el nodo CAN. `board_fault` indica errores de arranque (1 HAL, 2 reloj, 3 Ethernet). La etapa CAN y el LED remoto quedan pendientes.
