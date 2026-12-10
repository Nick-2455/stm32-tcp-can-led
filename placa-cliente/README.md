# placa-cliente

Proyecto STM32CubeIDE de la placa cliente (STM32F769I-DISCO, `192.168.77.1`). La lógica está en
`Core/Src/app_cliente.c`; `main.c` llama a `MX_LWIP_Process()` y `client_update()` en el `while (1)`.

El botón USER (PA0, activo en alto) se lee con `BSP_PB_GetState(BUTTON_USER)` y debe mantenerse
estable 50 ms al pulsar y al soltar. Mantenerlo pulsado al arrancar, los rebotes o seguir pulsando no
repiten la petición. Cada flanco de subida inicia como mucho un intento TCP, sin cola ni reintento
automático; las pulsaciones mientras hay una petición en curso se ignoran. Sin enlace se informa
`NO_LINK`. Las fases de conexión y de envío/respuesta duran como máximo 3 s y 2 s.

Por UART1 (115200 8N1, COM virtual del ST-LINK) se imprimen el arranque, los cambios de enlace y cada
cambio de `client_result`. Por SWD se pueden inspeccionar `client_state`, `client_result` y
`client_sequence`.
