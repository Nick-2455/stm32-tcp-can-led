# Client board

Build the STM32F769I-DISCO client with `make -C placa-cliente` from the repository root. The debugger image is `placa-cliente/build/placa-cliente.elf`.

The active-high PA0 user button must remain stable for 50 ms on both press and release. A held button at boot, bounce, or a continued hold does not repeat a request. The client starts at most one TCP attempt per debounced rising edge, with no queue or automatic retry. Presses while busy are ignored. A press without link reports `CLIENT_NO_LINK`; after link returns, release and press again. Connect and send/response phases are bounded at 3 s and 2 s respectively. Close retry, if needed, gets a separate 2 s cleanup budget and does not erase a validated result.

An optional HC-SR04 proximity sensor acts as a second button. Wire Vcc to 5 V, GND to GND, Trig to D1 (PC6), and Echo to D2 (PJ1) through 1 kΩ, with 2 kΩ from D2 to GND so Echo stays at 3.3 V. The client measures every 65 ms with TIM2 at 1 µs. An object entering 2–20 cm produces one 100 ms virtual press, which the same debounce turns into one request. The object must stay away for 300 ms before it can fire again, and holding it close does not repeat. The button keeps working, and a missing sensor costs about 10 ms per measurement without generating requests. The pure logic lives in [`proximity.h`](proximity.h) and is covered by `make proximity-test`. SWD: `client_proximity_events` counts detections (including those ignored while a request is in flight); `client_echo_us` holds the last echo (0 = no echo, 1161 = farther than 20 cm).

Inspect these SWD symbols without expecting serial output: `client_sequence` counts allocated attempts (including synchronous connection failures, wrapping at 32 bits); `client_result` reports the latest state. The enum values in [`common/app.h`](../common/app.h) include `CLIENT_ACCEPTED` (validation only), `CLIENT_REJECTED`, `CLIENT_PROTOCOL_ERROR`, `CLIENT_NO_LINK`, `CLIENT_TIMEOUT`, and `CLIENT_TCP_ERROR`. `board_fault` reports boot/init errors (1 HAL, 2 clocks, 3 Ethernet).

## Dos clientes en el mismo switch

Cada cliente necesita su propia IP y MAC (el octeto define ambas: `192.168.77.N`
y `02:00:00:00:77:0N`). El cliente por defecto es `.1`; compila el segundo así:

```sh
make -C placa-cliente firmware CLIENT_OCTET=3
```

Cambiar `CLIENT_OCTET` recompila todo automáticamente. El valor `2` (servidor)
se rechaza en compilación. El servidor atiende una conexión a la vez, así que
dos peticiones casi simultáneas pueden terminar con una rechazada.
