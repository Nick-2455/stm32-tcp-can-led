# ProximidadLED

Prueba local del HC-SR04 con la STM32F769I-DISCO. El LED verde de usuario
(PJ5) indica si hay un objeto a unos 2–20 cm. No requiere Ethernet.

Con la placa apagada, conecta Vcc a 5 V, GND a GND y Trig a D1 (PC6).
Para Echo, coloca 1 kΩ entre Echo y D2 (PJ1), y 2 kΩ entre D2 y GND.

Importa esta carpeta como proyecto existente en STM32CubeIDE, compila Debug
y programa la placa por ST-LINK. Prueba con un objeto plano a 10 cm
(LED encendido) y después a 30 cm (LED apagado).
