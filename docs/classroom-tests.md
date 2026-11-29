# Classroom test checklist

All checks below are pending. This repository currently contains documentation only.

## Bring

- Two STM32F769I-DISCO boards and appropriate power/debug cables.
- Ethernet cabling and a compatible network arrangement for both boards.
- The classroom CAN shield, LM3S2110 node and required CAN wiring/termination.
- A computer with the project toolchain and debugger.

Confirm the actual component ratings and connections before powering the CAN setup.

## Test in stages

| Stage | Action | Expected evidence |
| --- | --- | --- |
| Build | Build each standalone project | Build command and exit status for each board |
| TCP | Send a test request from client to server | Server receives the complete request; client receives a complete reply |
| Button | Press the client button once | One logical request after debounce |
| CAN only | Send ON, then OFF from the server | Observe the external LED and record CAN transmission result separately |
| End to end | Request LED action from client | LED action observed; client receives the correctly described transmission result |
| Failure | Test disconnected links with power-safe handling | Bounded failure/timeout; no false success claim |

Do not disconnect or rewire powered hardware to create a failure test. Agree on a safe test arrangement first.

## Record each session

```text
Date:
Commit:
Boards and external node:
Network/IP settings:
Build results:
Tests attempted and observed outcomes:
Failures or untested items:
Next step:
```
