# STM32 TCP-to-CAN LED

Two STM32F769I-DISCO boards communicate over Ethernet/TCP. The client requests an action; the server forwards an LED command over CAN to an external LM3S2110 node and returns a result.

**Status: repository scaffold only. No firmware, build configuration, IP addresses or hardware validation yet.**

```text
Client STM32 (button) -- Ethernet/TCP --> Server STM32 -- CAN --> LM3S2110 LED
                     <-- TCP result ---
```

## Layout

- `placa-cliente/`: button input, TCP request and result handling.
- `placa-servidor/`: TCP server, CAN forwarding and result handling.
- `docs/classroom-tests.md`: staged classroom test checklist.

## Proposed behavior

1. Press the client board button.
2. Client requests LED ON or OFF over TCP.
3. Server transmits the corresponding CAN frame.
4. Server reports CAN transmission success or failure to the client.

The existing class CAN exercise uses standard ID `0x700`, DLC 1, payload `0x01` (ON) or `0x00` (OFF), at 250 kbit/s. Reconfirm these settings against the available classroom hardware before implementation.

**CAN transmission success is not confirmation that the external application's LED changed.** An executed-action acknowledgement requires a response protocol from the external node; that is not established by the existing exercise. TCP message framing and exact response strings remain to be defined.

## Development order

1. Establish TCP request/response between the two boards.
2. Trigger a request from the client button.
3. Integrate the existing CAN LED exercise on the server.
4. Return a truthful transmission result and test failure paths.

No car, Bluetooth, additional sensors or mobile app is required for this baseline.

## Version control

Commit only a reviewed work unit and record what was tested. A software build does not establish physical hardware success. Never commit credentials, local IDE state or generated build outputs.

## Next step

Prepare independently buildable client and server projects, reusing the class TCP exercise without modifying the original class projects. See [classroom tests](docs/classroom-tests.md).
