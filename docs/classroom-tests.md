# Pruebas en clase

Material: dos STM32F769I-DISCO con sus cables USB, un cable RJ45 directo o un switch aislado y, para la etapa CAN, el CAN Shield con el bus y el nodo LM3S2110. Abre un terminal serie a **115200 8N1** en el COM virtual del ST-LINK de cada placa.

| Etapa | Acción | Evidencia esperada |
| --- | --- | --- |
| Compilación | *Build Project* en `placa-servidor` y `placa-cliente` | 0 errores y 0 avisos en ambos |
| Arranque | Programa cada placa y reinicia | El servidor imprime `Servidor 192.168.77.2:5000` y `CAN1: listo, Normal 250 kbit/s` (o `NO disponible` sin shield); el cliente imprime su banner |
| Servidor solo | Desde un PC `192.168.77.3/24`, Hercules envía `54 01 00 00 00 01` a `192.168.77.2:5000` | Respuesta `54 81 00 00 00 01`; UART del servidor: `ACCEPTED`; LD1 parpadea |
| Trama inválida | Hercules envía `53 01 00 00 00 02` | Respuesta `54 82 00 00 00 02`; LD1 no cambia |
| CAN Loopback | `CAN_LOOPBACK 1`, recompila el servidor y envía una petición válida | UART: `CAN TX: ID 0x700 dato 01` seguido de `CAN RX: ID 0x700 DLC 1 dato 01` |
| Botón | Con ambas placas enlazadas, pulsa USER en el cliente | UART del cliente: `secuencia N -> ACCEPTED`; servidor: `ACCEPTED` y `CAN TX` |
| Repetición | Suelta al menos 50 ms y vuelve a pulsar | Una secuencia nueva y una validación nueva |
| Sin servidor | Pulsa con el servidor apagado | `TIMEOUT` en el cliente a los 3 s |
| CAN real | `CAN_LOOPBACK 0`, shield y LM3S2110 conectados | El LED remoto alterna con cada petición aceptada |
| Inactividad | Conecta con Hercules y no envíes nada | El servidor aborta la conexión a los 5 s |

Anota la imagen o el commit, el papel de cada placa, el cableado (directo o switch) y las etapas que fallen o no se prueben.

Si CAN no responde (`sin buzon libre` en la UART con el shield conectado), desconecta y vuelve a conectar el micro USB de la placa servidor; en una prueba anterior solo eso lo resolvió.
