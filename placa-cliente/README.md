# Client board

Target: STM32F769I-DISCO. Firmware is not implemented yet.

## Responsibilities

- Detect a debounced user-button press.
- Send an LED action request to the server over Ethernet/TCP.
- Receive and display or expose the reported result.
- Distinguish a server failure, timeout and successful CAN transmission.

## Before the first hardware test

- [ ] Add a standalone project and documented build/flash commands.
- [ ] Define client/server IP configuration and TCP port.
- [ ] Define message framing and request/response values with the server.
- [ ] Establish TCP connectivity before enabling button-triggered requests.

Do not label a response as confirmed physical LED execution without an application acknowledgement from the external node.
