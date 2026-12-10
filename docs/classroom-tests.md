# Pruebas en el laboratorio

Las pruebas en PC y la compilación no verifican el hardware. Lleva dos STM32F769I-DISCO, sus cables
USB (ST-LINK) y un cable RJ45 directo o un switch aislado. El shield CAN en el servidor y el nodo
LM3S2110 solo hacen falta en el paso CAN. Sigue los procedimientos de alimentación y depuración del
laboratorio; no desconectes cables en caliente como prueba de fallo.

## Preparación

1. `make test` y `make firmware` en la raíz del repositorio (o *Build* de cada proyecto en STM32CubeIDE).
2. En STM32CubeIDE: *File → Import → Existing Projects into Workspace*, selecciona `placa-cliente` y
   `placa-servidor`. Programa cada placa con su `Debug/<proyecto>.elf` (*Run* o *Debug*).
3. Abre un terminal serie en el puerto COM virtual del ST-LINK de cada placa: **115200 8N1**.
   Tras el reset debe aparecer `placa-cliente 192.168.77.1 -> 192.168.77.2:5000 (REV_ID 0x....)` o
   `placa-servidor 192.168.77.2:5000 (REV_ID 0x....)`. Anota el `REV_ID` (`0x1000` = Rev A).

## Prueba independiente de cada placa (sin la otra placa)

Configura el PC con IP estática `192.168.77.3/24`, sin gateway, conectado directamente a la placa.

| Placa | Herramienta | Acción | Resultado esperado |
| --- | --- | --- | --- |
| Servidor | Hercules → pestaña *TCP Client*, `192.168.77.2:5000` | Enviar en HEX `54 01 00 00 00 01` | Recibe `54 81 00 00 00 01`; LD1 destella 200 ms; UART: `Servidor: ACCEPTED=1 BAD_REQUEST=0` |
| Servidor | Igual | Enviar `53 01 00 00 00 02` | Recibe `54 82 00 00 00 02`; LD1 no se enciende; `BAD_REQUEST=1` |
| Servidor | `ping 192.168.77.2` | — | Responde (ICMP habilitado) |
| Cliente | Cambia la IP del PC a `192.168.77.2/24`; Hercules → *TCP Server*, puerto 5000 | Pulsar USER en el cliente | Hercules recibe `54 01 00 00 00 01`; responde `54 81 00 00 00 01` antes de 2 s → UART del cliente: `ACCEPTED` |
| Cliente | Igual, sin responder | Pulsar USER | Tras 2 s, UART: `TIMEOUT` |

## Prueba conjunta

| Etapa | Acción | Evidencia esperada |
| --- | --- | --- |
| Enlace | Conecta ambas placas | UART de ambas: `Enlace Ethernet: ARRIBA`; LEDs del RJ45 encendidos. Si el cable directo no negocia, usa el switch |
| Botón | Pulsa USER del cliente una vez | Cliente: `CONNECTING → WAITING → ACCEPTED`; servidor: `ACCEPTED=1`; LD1 destella |
| Repetición | Suelta al menos 50 ms y vuelve a pulsar | Nueva secuencia y nueva validación |
| CAN | Shield CAN en el servidor y LM3S2110 en el bus; pulsa USER varias veces | Al arrancar, UART del servidor: `CAN1 250 kbit/s: listo`. Por pulsación: `CAN 0x700: ok=N fallidas=0` y el LED del LM3S2110 alterna. Si `fallidas` sube, desconecta y reconecta el micro USB del servidor (`docs/entrega.md`, sección 5) |
| Sin enlace | Arranca el cliente sin cable y pulsa | `NO_LINK`; ninguna aceptación falsa ni petición en cola |
| Sin servidor | Switch aislado, cliente con enlace pero servidor apagado | `TIMEOUT` (o `TCP_ERROR`) dentro del plazo de conexión |
| Recuperación | Restablece la conexión y repite | Una nueva pulsación conecta y recibe la respuesta, sin reset |

Si el cliente termina en `TIMEOUT` con el servidor encendido, sigue `docs/depuracion.md`. Anota la
imagen/commit, qué placa es cada una (y su `REV_ID`), cable directo o switch, la salida de UART y qué
etapas fallaron o no se probaron. La transmisión CAN y el estado físico del LED remoto requieren
pruebas propias y no se deducen de un `ACCEPTED` TCP.
