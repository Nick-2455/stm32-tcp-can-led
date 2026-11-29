# Server board

Target: STM32F769I-DISCO with the classroom CAN shield. External node: LM3S2110. Firmware is not implemented yet.

## Responsibilities

- Accept and validate TCP requests from the client.
- Send LED commands through CAN.
- Return transmission success or an explicit failure to the client.
- Bound waits so an absent CAN node does not block indefinitely.

## Existing class reference

The `CanLed` class exercise uses CAN1, PB8/PB9 AF9, 250 kbit/s, standard data-frame ID `0x700` and one payload byte: `0x01` ON or `0x00` OFF. Reconfirm the actual shield wiring and electrical requirements before connecting hardware.

Its TXOK result confirms successful CAN transmission, not the physical LED state. The received ID `0x34` is not an LED execution acknowledgement.

## Before the first hardware test

- [ ] Add a standalone project and documented build/flash commands.
- [ ] Define TCP configuration and protocol with the client.
- [ ] Verify CAN wiring, termination and compatible node firmware.
- [ ] Test the server-to-node LED action independently of TCP.
