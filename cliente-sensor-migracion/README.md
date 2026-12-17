# Placa cliente

Proyecto STM32CubeIDE generado desde [`cliente-sensor-migracion.ioc`](cliente-sensor-migracion.ioc). La aplicación está en los bloques `USER CODE` de [`Core/Src/main.c`](Core/Src/main.c). Usa la misma configuración de reloj, ETH, LwIP, USART1, I2C4 y SYS que el [servidor](../placa-servidor/README.md), con IP `192.168.77.3` y MAC `02:00:00:00:77:03`. Además configura TIM2 (Prescaler 107 → 1 µs por cuenta, Period `0xFFFFFFFF`), TRIG en PC6 (salida) y ECHO en PJ1 (entrada con pull-down).

## Comportamiento

- El botón USER se lee con `BSP_PB_Init(BUTTON_USER, BUTTON_MODE_GPIO)` y `BSP_PB_GetState()`. En este BSP `PB_SET` vale `0` y la función devuelve el nivel del pin (activo en alto), así que el código compara con `GPIO_PIN_SET`.
- Antirrebote de 50 ms. Cada flanco de subida estable, en estado de reposo, inicia una petición; las pulsaciones durante una petición se ignoran.
- Máquina de estados `st_REPOSO` → `st_CONECTANDO` (3 s) → `st_ENVIANDO` → `st_ESPERANDO` (2 s desde la conexión) → `st_CERRANDO` (2 s), con `st_PANIC` para recuperarse.
- La secuencia se codifica big-endian con `lwip_htonl()`. La respuesta debe repetir magic, tipo válido y secuencia.

## Sensor HC-SR04 (opcional)

Vcc a 5 V, GND a GND, Trig a D1 (PC6) y Echo a D2 (PJ1) a través de 1 kΩ, con 2 kΩ de D2 a GND para que Echo quede en 3,3 V. Cada 65 ms se mide el eco con TIM2. Un objeto que entra a 2–20 cm genera una pulsación virtual de 100 ms; tiene que alejarse 300 ms antes de volver a disparar.

El sensor no forma parte del material del curso: usa `HAL_TIM_Base_Start()` y las macros `__HAL_TIM_SET_COUNTER()` / `__HAL_TIM_GET_COUNTER()`, y la medida espera de forma activa hasta ~11 ms si el sensor no está conectado.

## Resultados

Por UART (115200) y en `client_result`:

| Valor | Estado |
| --- | --- |
| 0 | `CLIENT_IDLE` |
| 1 | `CLIENT_CONNECTING` |
| 2 | `CLIENT_WAITING` |
| 3 | `CLIENT_ACCEPTED` |
| 4 | `CLIENT_REJECTED` |
| 5 | `CLIENT_PROTOCOL_ERROR` |
| 6 | `CLIENT_TIMEOUT` |
| 7 | `CLIENT_TCP_ERROR` |

`client_sequence` cuenta las peticiones iniciadas, `client_echo_us` guarda el último eco (0 = sin eco, 1161 = más de 20 cm) y `client_proximity_events` cuenta detecciones.

## Un segundo cliente

Copia `cliente-sensor-migracion/`, cambia en el `.ioc` *LWIP → IP_ADDRESS* a `192.168.77.3` y *ETH → MAC Address* a `02:00:00:00:77:03`, y regenera. El servidor atiende una conexión a la vez, así que dos peticiones casi simultáneas pueden terminar con una rechazada.
