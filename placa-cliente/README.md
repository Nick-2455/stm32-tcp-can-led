# placa-cliente

Proyecto STM32CubeIDE de la placa cliente (STM32F769I-DISCO, `192.168.77.1`). La lógica está en
`Core/Src/app_cliente.c`; `main.c` llama a `MX_LWIP_Process()` y `client_update()` en el `while (1)`.

El botón USER (PA0, activo en alto) se lee con `BSP_PB_GetState(BUTTON_USER)` y debe mantenerse
estable 50 ms al pulsar y al soltar. Mantenerlo pulsado al arrancar, los rebotes o seguir pulsando no
repiten la petición. Cada flanco de subida inicia como mucho un intento TCP, sin cola ni reintento
automático; las pulsaciones mientras hay una petición en curso se ignoran. Sin enlace se informa
`NO_LINK`. Las fases de conexión y de envío/respuesta duran como máximo 3 s y 2 s.

Un sensor de proximidad HC-SR04 opcional funciona como un segundo botón. Conexión: Vcc a 5 V, GND a
GND, Trig a D1 (PC6) y Echo a D2 (PJ1) a través de 1 kΩ, con 2 kΩ de D2 a GND para que Echo quede en
3.3 V. El cliente mide cada 65 ms con TIM2 a 1 µs. Un objeto que entra entre 2 y 20 cm produce una
pulsación virtual de 100 ms, que el mismo antirrebote convierte en una petición. El objeto debe
alejarse 300 ms antes de poder disparar de nuevo; mantenerlo cerca no repite. El botón sigue
funcionando, y sin sensor cada medición cuesta unos 10 ms sin generar peticiones. La lógica pura está
en `Core/Inc/proximity.h` y la cubre `make proximity-test`. TIM2 y los pines se configuran en
secciones `USER CODE`, así que regenerar con CubeMX no los borra. Por SWD: `client_proximity_events`
cuenta detecciones (también las ignoradas con una petición en curso) y `client_echo_us` guarda el
último eco (0 = sin eco, 1161 = más de 20 cm); cada detección también se imprime por UART1.

Por UART1 (115200 8N1, COM virtual del ST-LINK) se imprimen el arranque, los cambios de enlace y cada
cambio de `client_result`. Por SWD se pueden inspeccionar `client_state`, `client_result` y
`client_sequence`.
