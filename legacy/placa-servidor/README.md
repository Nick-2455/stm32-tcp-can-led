# Server board

Build the STM32F769I-DISCO firmware with `make -C placa-servidor` from the repository root. The debugger image is `placa-servidor/build/placa-servidor.elf`.

The server listens on TCP port 5000 whenever Ethernet is up and handles one connection at a time. It replies to each complete six-byte frame, holding at most one received pbuf chain and one application frame. It closes the connection after five seconds without receiving TCP data or when Ethernet goes down, then accepts connections again when the link recovers.

The local red LD1 (PJ13, active high) starts off. Each valid request pulses it for 200 ms without blocking and restarts the pulse timer if it is already on. A `BAD_REQUEST` neither changes LD1 nor queues CAN work.

## CAN1 remote LED

The server queues one toggle per accepted request, with room for four waiting toggles and one in flight. CAN1 uses PB8 (RX) and PB9 (TX), AF9, at 250 kbit/s (HSI, PCLK1 54 MHz, prescaler 12, BS1 13, BS2 4, SJW 1). Standard data frames use ID `0x700`, DLC 1, and byte `01` (on) or `00` (off). The commanded state starts off and changes only after the selected mailbox reports both completion and bus acknowledgment. That is not proof the LM3S2110 switched its LED.

The TCP reply stays `0x81` for a valid request, even if CAN is unavailable or the CAN queue is full. A frame that has not completed after 100 ms is aborted. Host tests and firmware builds verify the implementation offline; the transceiver, bus timing, and remote LED still need a physical test.

## SWD diagnostics

| Symbol | Meaning |
| --- | --- |
| `server_accepted`, `server_rejected` | Valid and invalid complete requests, respectively; neither confirms that a reply arrived. |
| `board_fault` | Board startup fault (`1` HAL, `2` clock, `3` Ethernet). |
| `can_pclk_hz`, `can_ready` | Measured PCLK1 in Hz and whether CAN started successfully (`0` or `1`). |
| `server_can_queued` | Frames submitted to a transmit mailbox. |
| `server_can_ok` | Frames acknowledged on the bus. |
| `server_can_failed` | Submit failures, completions without acknowledgment, and timeouts. |
| `server_can_dropped` | New toggle requests discarded because the queue was full. |
| `server_can_led_on` | Last commanded state with a bus acknowledgment, initially `0`. |
