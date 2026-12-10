# Client board

Build the STM32F769I-DISCO client with `make -C placa-cliente` from the repository root. The debugger image is `placa-cliente/build/placa-cliente.elf`.

The active-high PA0 user button must remain stable for 50 ms on both press and release. A held button at boot, bounce, or a continued hold does not repeat a request. The client starts at most one TCP attempt per debounced rising edge, with no queue or automatic retry. Presses while busy are ignored. A press without link reports `CLIENT_NO_LINK`; after link returns, release and press again. Connect and send/response phases are bounded at 3 s and 2 s respectively. Close retry, if needed, gets a separate 2 s cleanup budget and does not erase a validated result.

Inspect these SWD symbols without expecting serial output: `client_sequence` counts allocated attempts (including synchronous connection failures, wrapping at 32 bits); `client_result` reports the latest state. The enum values in [`common/app.h`](../common/app.h) include `CLIENT_ACCEPTED` (validation only), `CLIENT_REJECTED`, `CLIENT_PROTOCOL_ERROR`, `CLIENT_NO_LINK`, `CLIENT_TIMEOUT`, and `CLIENT_TCP_ERROR`. `board_fault` reports boot/init errors (1 HAL, 2 clocks, 3 Ethernet).
