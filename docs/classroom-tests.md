# Classroom hardware checklist

Offline tests and builds do not verify hardware. Bring two STM32F769I-DISCO boards, power/debug cables, and a direct RJ45 cable or isolated switch. No CAN shield or external LED node is required for these stages. Follow classroom power and debugger procedures before handling equipment; do not use live rewiring as a failure test.

| Stage | Action | Expected evidence |
| --- | --- | --- |
| Build | Run `make test` and `make -j6 firmware` | Both maps pass the SRAM1 check; both image sets are present |
| Startup | Flash and verify each corrected image on its assigned board, reset, and check both boards before testing Ethernet | `uwTick` advances on each board, the `IC` and `DC` bits in `SCB->CCR` are clear, and neither board enters HardFault |
| Link | With the correct image on each board, verify link LEDs on the isolated connection | Both PHYs negotiate; if direct does not work, try the isolated switch |
| Button | Start both boards, wait for link, then press and hold PA0 once | `client_sequence` and `server_accepted` each increment once; `client_result` is `CLIENT_ACCEPTED` |
| Repeat | Release for at least 50 ms and press again | One new sequence and one new server validation |
| Link absent | Boot the client with no Ethernet link and press PA0 | `CLIENT_NO_LINK`; no false acceptance and no queued request |
| Peer absent | Use an isolated switch with client link up but no server endpoint | Attempt fails or reports `CLIENT_TIMEOUT` within the connect budget |
| Recovery | Restore the agreed connection and repeat after link negotiation | A fresh press connects and receives a matching reply without a reset |

## Current checkpoint

The cache startup correction has passed physical tick/cache/fault-register checks on both boards, but the last button exchange still ended in `CLIENT_TIMEOUT` with `server_accepted == 0`. The PHY read-error correction passed fresh builds of both ARM images and both SRAM1 maps, but has not been tested on boards. A failed MDIO read now preserves the current link state rather than treating an unreadable status as a confirmed cable loss; `make link-test` verifies this with host peripheral stubs, not hardware.

`make wire-test` additionally passes each real application role with vendored lwIP and production Ethernet copy code against a modeled raw peer. The six request/reply bytes survive this host software path. Zeroed payload with a stale checksum is rejected without changing server counters or accepting on the client. Actual DMA/HAL/wire behavior is still untested by this check.

For the remaining timeout, capture the six application bytes in the lwIP pbuf and copied TX buffer **before TX OWN**, then the corresponding RX frame **before RX OWN is returned**. Record IP/TCP lengths/checksums, descriptor lengths/status and DMAOMR.ST at the same time. This avoids inferring wire corruption from an RX buffer already available for DMA reuse. If TX stops again, identify the DMAOMR writer/call path; do not assume PHY errors, automatic padding, barriers or periodic poll-demand are the established cause. The prior DSB-only and poll-demand experiments both failed to establish TCP.

The baseline client entered HardFault in the legacy D-cache disable routine before the first tick. Host cache tests check the software policy only; they do not execute the Cortex-M7 maintenance instructions and cannot rule out a repeat of that fault. If startup fails, record the tick, cache bits and fault status registers before calling any TCP test a pass.

Record image/commit, board roles, direct or switch wiring, debug values observed, and any failed or untested stages. CAN transmission and physical LED state require independent future tests and must not be inferred from TCP `ACCEPTED`.
