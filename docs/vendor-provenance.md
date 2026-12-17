# Procedencia de dependencias y licencias

Los dos proyectos (`placa-servidor/`, `placa-cliente/`) se generan con **STM32CubeMX 6.18.1** desde sus `.ioc`, usando el paquete **STM32Cube FW_F7 V1.17.4** del repositorio local de STM32Cube. CubeMX copia en cada proyecto solo los archivos necesarios:

- `Drivers/STM32F7xx_HAL_Driver/`: HAL de STM32F7 V1.17.
- `Drivers/CMSIS/`: CMSIS Core y cabeceras de dispositivo STM32F769.
- `Drivers/BSP/Components/lan8742/`: driver del PHY LAN8742, seleccionado en *LWIP → Platform Settings*.
- `Middlewares/Third_Party/LwIP/`: lwIP 2.1.2.

Se copió a mano, sin modificar, el BSP de la placa (regla 6.1): `Drivers/BSP/STM32F769I-Discovery/stm32f769i_discovery.c`, `stm32f769i_discovery.h` y `LICENSE.txt` de `STM32Cube_FW_F7_V1.17.4/Drivers/BSP/STM32F769I-Discovery/`.

Todos los archivos conservan sus avisos de copyright de ST, ARM y lwIP. Consérvalos junto con cualquier binario que distribuyas.

La implementación anterior en [`legacy/`](../legacy/) usaba el HAL V1.2.5 y lwIP 2.0.3 del paquete de clase `TCP-IP-LwIP/LwIP_TCP_HTTP - ALUM/`, más `stm32f7xx_hal_can.c/.h` V1.3.3 de `Practicas/Drivers`; su lista de archivos está en [`vendor-files.txt`](vendor-files.txt).
