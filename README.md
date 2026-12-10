# STM32 Ethernet button baseline

Two STM32F769I-DISCO boards exchange a request and a correlated reply over Ethernet/TCP. Press the client’s blue user button (PA0) once after link-up. The server validates the request and replies `ACCEPTED` or `BAD_REQUEST`. **`ACCEPTED` means request validation only.** On acceptance the server pulses its local LD1 and queues a CAN command to toggle the external LM3S2110 LED. CAN does not delay or change the TCP reply, and the LM3S2110 is not required for TCP.

## Offline build and test

From the repository root:

```sh
make test                # Host C compiler and Python 3; no sockets or boards
make cache-test          # Run just the startup cache policy tests
make link-test           # Real driver link poll with host HAL/MDIO stubs
make wire-test           # Real client/server + lwIP + driver copies; modeled hardware/peer
make -j6 firmware        # Build both images and validate both linker maps
make -C placa-cliente    # Build just the client
make -C placa-servidor   # Build just the server
```

Firmware produces `<board>/build/<board>.{elf,hex,bin,map}`. It requires GNU Arm Embedded tools and Python 3. The default `GCC_PATH` in [`common/firmware.mk`](common/firmware.mk) is the classroom-approved STM32CubeIDE GNU Arm 14.3 toolchain. Override it with `make firmware GCC_PATH=/path/to/toolchain/bin`, or use `make firmware GCC_PATH=` if `arm-none-eabi-gcc`, `objcopy` and `size` (all prefixed `arm-none-eabi-`) are already on `PATH`. Build scripts do not access the network, flash boards, or require any sibling project. The shared linker script places Ethernet DMA, stack and data in SRAM1. Startup keeps both Cortex-M7 caches disabled for the legacy Ethernet DMA path: it skips cache maintenance for a cache already off and uses the CMSIS disable routine for each cache that is on (I-cache before D-cache when both are on).

## Verification status

Independent offline verification **passed** on the isolated firmware snapshot `a3bbe91`: both ARM firmware builds, both SRAM1 map checks, and three extra TCP probes (`retry-fin`, `blocked-expiry`, and `wrap-invalid`). `make test` runs those probes alongside eleven TCP host scenarios (including CAN queue and completion handling) and LAN8742A PHY tests. The firmware builds report legacy HAL unused-parameter warnings and newlib `nosys` warnings for unimplemented file I/O system calls; they are not warning-free. Historical test-first RED evidence for the original TCP baseline is unavailable.

The original application host tests use raw TCP API fakes, not the real lwIP stack. In particular, the mocked `tcp_close()` branches returning `ERR_MEM` exercise defensive handling only; the vendored `tcp.c` defers the close when sending FIN returns `ERR_MEM` and returns `ERR_OK` to the caller. These checks are not real-stack integration or physical-board proof. The baseline client faulted during startup cache maintenance on one Rev A board. The startup cache tests use a fake `SCB->CCR` and fake CMSIS routines to verify which routines are called and in what order; they cannot reproduce the Cortex-M7 fault or prove the correction on hardware. The startup correction was subsequently flashed and physically checked: ticks advanced on both boards with caches off and no HardFault. However, the actual TCP/button exchange still timed out; no physical TCP success has been established. CAN is implemented and verified offline; the physical CAN bus and external LED remain unverified.

The current offline correction distinguishes an unreadable PHY status from a confirmed link loss. An MDIO read error no longer calls `HAL_ETH_Stop()` or clears the interface flags; a successful read showing link loss still stops the MAC. `make link-test` compiles the production driver poll with real lwIP declarations and test-only HAL/MDIO stubs; it does not run the real MAC, DMA or lwIP stack. This corrects a reproduced software defect, **not a confirmed root cause of the physical timeout**. The previously failed TX-only DSB experiment remains explicitly unvalidated. Fresh ARM builds and both SRAM1 map checks passed for the current correction. [Two-board checks](docs/classroom-tests.md), including capture of payload bytes before DMA ownership is returned, remain pending. The independent all-mode error/recovery probe is preserved in `tests/link_extra.c` and runs with `make link-test`.

### Real-stack payload diagnosis

`make wire-test` runs each production role in a fresh host process against a deterministic raw Ethernet peer. It links the vendored lwIP implementation and includes production Ethernet copy code, replacing only HAL/peripheral access. It checks ARP, TCP handshakes, exact request `54 01 00 00 00 11` and reply `54 81 00 00 00 11`, independent IP/TCP checksums, and a real two-pbuf TX chain. An injected six-byte payload replaced with zeros while retaining its original checksum is dropped by real lwIP: no client acceptance or server counter change; a valid retransmission then succeeds.

The host adapter uses 8-byte pool alignment on 64-bit hosts to satisfy native pointers; **firmware retains 4-byte alignment** for the STM32 ABI. This is a software-path integration test, not the same ARM binary, actual vendor HAL execution, simultaneous two-board testing, DMA/cache/barrier validation or a wire capture. Passing narrows the modeled software path but does not establish the physical timeout's cause.

## Ethernet

| Board | IPv4 / mask | Locally administered MAC | TCP |
| --- | --- | --- | --- |
| [Client](placa-cliente/) | `192.168.77.1/24` | `02:00:00:00:77:01` | Dials `192.168.77.2:5000` |
| [Server](placa-servidor/) | `192.168.77.2/24` | `02:00:00:00:77:02` | Listens on port `5000` |

Use an isolated switch with both boards on the same VLAN, or connect the RJ45 ports directly. If direct wiring will not negotiate a link, use the switch; direct copper wiring depends on PHY auto-MDI/MDI-X and may otherwise need a crossover cable. No gateway, DHCP, host IP change, or Internet access is required. Do not attach these static addresses or the legacy classroom stack to a shared or untrusted network. Avoid running duplicate boards with the same image on the same LAN.

## Wire protocol

TCP is a byte stream. Each frame is exactly six bytes; there is no delimiter or padding.

| Offset | Size | Value |
| --- | --- | --- |
| 0 | 1 | Magic/version `0x54` |
| 1 | 1 | `0x01` request; `0x81` ACCEPTED; `0x82` BAD_REQUEST |
| 2 | 4 | Request sequence, unsigned big-endian; echoed unchanged in replies |

Example: `54 01 00 00 00 01` → `54 81 00 00 00 01`. A complete frame with the wrong magic or request opcode returns `BAD_REQUEST` with the same four sequence bytes, e.g. `53 01 00 00 00 02` → `54 82 00 00 00 02`. The server retains partial frames between reads, consumes coalesced frames in order, and discards an incomplete final frame on EOF without sending an acknowledgment. There is no attempt to resynchronize a misaligned stream. The client writes one frame per connection and requires one matching reply, then closes. A wrong sequence, magic or reply opcode cannot produce `ACCEPTED`.

## Server CAN output

CAN1 uses PB8 (RX) and PB9 (TX), AF9, at 250 kbit/s. The server sends standard data frames with ID `0x700`, DLC 1, and byte `01` or `00`. A successful bus acknowledgment advances the commanded state so the next accepted request asks for the opposite state. It does not confirm that the remote LED changed. Invalid requests do not queue CAN work. See the [server README](placa-servidor/README.md) for the queue limits, failure behavior, and SWD diagnostics.

Spanish delivery docs: [architecture, protocol and wiring](docs/entrega.md), [timeout debugging guide](docs/depuracion.md) and [additional client guide](docs/cliente-adicional.md).

See [classroom checks](docs/classroom-tests.md) for hardware validation and [vendor provenance](docs/vendor-provenance.md) for dependency and license locations.
