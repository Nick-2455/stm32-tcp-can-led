# Implementación anterior (referencia)

Versión del proyecto anterior a la migración a STM32CubeMX: firmware bare-metal con Makefile, HAL V1.2.5, lwIP 2.0.3 y drivers de Ethernet y PHY propios, más las pruebas de host (`make test`). No cumple las reglas de la asignatura (no tiene `.ioc` ni bloques `USER CODE`, usa HSI y otro bit timing de CAN) y su driver de Ethernet tenía abierto el fallo de `TIMEOUT` del issue #1.

Sigue compilando desde esta carpeta (`make test`, `make -j6 firmware`) porque conserva sus rutas relativas, pero el firmware vigente es el de [`placa-servidor/`](../placa-servidor/) y [`placa-cliente/`](../placa-cliente/).
