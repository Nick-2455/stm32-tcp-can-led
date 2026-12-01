# STM32 Ethernet button baseline

Two STM32F769I-DISCO boards exchange a request and a correlated reply over Ethernet/TCP. Press the client’s blue user button (PA0) once after link-up. The server validates the request and replies `ACCEPTED` or `BAD_REQUEST`. **`ACCEPTED` means request validation only.** Neither board drives an application LED or sends CAN frames. The external LM3S2110 node is not needed for this baseline.

## Offline build and test

From the repository root:

```sh
make test                # Host C compiler and Python 3; no sockets or boards
make cache-test          # Run just the startup cache policy tests
make -j6 firmware        # Build both images and validate both linker maps
make -C placa-cliente    # Build just the client
make -C placa-servidor   # Build just the server
```

Firmware produces `<board>/build/<board>.{elf,hex,bin,map}`. It requires GNU Arm Embedded tools and Python 3. The default `GCC_PATH` in [`common/firmware.mk`](common/firmware.mk) is the classroom-approved STM32CubeIDE GNU Arm 14.3 toolchain. Override it with `make firmware GCC_PATH=/path/to/toolchain/bin`, or use `make firmware GCC_PATH=` if `arm-none-eabi-gcc`, `objcopy` and `size` (all prefixed `arm-none-eabi-`) are already on `PATH`. Build scripts do not access the network, flash boards, or require any sibling project. The shared linker script places Ethernet DMA, stack and data in SRAM1. Startup keeps both Cortex-M7 caches disabled for the legacy Ethernet DMA path: it skips cache maintenance for a cache already off and uses the CMSIS disable routine for each cache that is on (I-cache before D-cache when both are on).

## Verification status

Independent offline verification **passed** on the isolated firmware snapshot `a3bbe91`: both ARM firmware builds, both SRAM1 map checks, and three extra TCP probes (`retry-fin`, `blocked-expiry`, and `wrap-invalid`). `make test` now runs those probes alongside the original ten TCP host scenarios and LAN8742A PHY tests. The firmware builds report legacy HAL unused-parameter warnings and newlib `nosys` warnings for unimplemented file I/O system calls; they are not warning-free. Historical test-first RED evidence for the original TCP baseline is unavailable.

The host tests use raw TCP API fakes, not the real lwIP stack. In particular, the mocked `tcp_close()` branches returning `ERR_MEM` exercise defensive handling only; the vendored `tcp.c` defers the close when sending FIN returns `ERR_MEM` and returns `ERR_OK` to the caller. These checks are not real-stack integration or physical-board proof. The baseline client faulted during startup cache maintenance on one Rev A board. The startup cache tests use a fake `SCB->CCR` and fake CMSIS routines to verify which routines are called and in what order; they cannot reproduce the Cortex-M7 fault or prove the correction on hardware. Reflash and [hardware checks](docs/classroom-tests.md) for the corrected images are pending. CAN and the external LED remain deferred.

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

See [classroom checks](docs/classroom-tests.md) for hardware validation and [vendor provenance](docs/vendor-provenance.md) for dependency and license locations.
