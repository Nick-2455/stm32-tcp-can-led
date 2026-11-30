# Server board

Build the STM32F769I-DISCO server with `make -C placa-servidor` from the repository root. The debugger image is `placa-servidor/build/placa-servidor.elf`.

The server listens on TCP port 5000 when Ethernet is up and handles one active connection at a time. It replies to each complete six-byte frame, buffering at most one received pbuf chain and one application frame. An inactive connection is dropped after 5 s without accepted TCP data; link loss discards the active session. The listener remains available after link recovery.

Inspect `server_accepted` and `server_rejected` over SWD. They count complete validated or invalid requests respectively, not successful transmission or external execution. `board_fault` reports boot/init errors (1 HAL, 2 clocks, 3 Ethernet). CAN and any external LED acknowledgment remain separate work.
