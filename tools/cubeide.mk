# Command-line build of one STM32CubeIDE project with the same compiler,
# flags, include paths and linker script as its .cproject Debug configuration.
# Usage: make -f tools/cubeide.mk PROJECT=placa-cliente
PROJECT ?= placa-cliente
GCC_PATH ?= /Applications/STM32CubeIDE.app/Contents/Eclipse/plugins/com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32.14.3.rel1.macosaarch64_1.0.0.202602081740/tools/bin
PREFIX := $(if $(strip $(GCC_PATH)),$(GCC_PATH)/)arm-none-eabi-
CC := $(PREFIX)gcc
OBJCOPY := $(PREFIX)objcopy
SIZE := $(PREFIX)size

OUT := $(PROJECT)/Debug
LWIP := Middlewares/Third_Party/LwIP
INCLUDES := Core/Inc LWIP/App LWIP/Target $(LWIP)/src/include $(LWIP)/system \
  Drivers/STM32F7xx_HAL_Driver/Inc Drivers/STM32F7xx_HAL_Driver/Inc/Legacy \
  Drivers/BSP/Components/lan8742 Drivers/BSP/STM32F769I-Discovery \
  $(LWIP)/src/include/netif/ppp Drivers/CMSIS/Device/ST/STM32F7xx/Include \
  $(LWIP)/src/include/lwip $(LWIP)/src/include/lwip/apps $(LWIP)/src/include/lwip/priv \
  $(LWIP)/src/include/lwip/prot $(LWIP)/src/include/netif \
  $(LWIP)/src/include/compat/posix $(LWIP)/src/include/compat/posix/arpa \
  $(LWIP)/src/include/compat/posix/net $(LWIP)/src/include/compat/posix/sys \
  $(LWIP)/src/include/compat/stdc $(LWIP)/system/arch Drivers/CMSIS/Include
MCU := -mcpu=cortex-m7 -mfpu=fpv5-d16 -mfloat-abi=hard -mthumb
CFLAGS := $(MCU) -std=gnu11 -g3 -DDEBUG -DUSE_HAL_DRIVER -DSTM32F769xx -O0 \
  -ffunction-sections -fdata-sections -Wall -fstack-usage --specs=nano.specs \
  $(addprefix -I$(PROJECT)/,$(INCLUDES)) -MMD -MP
LDFLAGS := $(MCU) -T$(PROJECT)/STM32F769NIHX_FLASH.ld --specs=nosys.specs \
  -Wl,-Map=$(OUT)/$(PROJECT).map -Wl,--gc-sections -static --specs=nano.specs \
  -Wl,--start-group -lc -lm -Wl,--end-group

SOURCES := $(shell find $(PROJECT)/Core $(PROJECT)/Drivers $(PROJECT)/LWIP $(PROJECT)/Middlewares -name '*.c')
STARTUP := $(wildcard $(PROJECT)/Core/Startup/*.s)
OBJECTS := $(patsubst $(PROJECT)/%,$(OUT)/%,$(SOURCES:.c=.o) $(STARTUP:.s=.o))

.PHONY: all
all: $(OUT)/$(PROJECT).elf $(OUT)/$(PROJECT).hex $(OUT)/$(PROJECT).bin

$(OUT)/%.o: $(PROJECT)/%.c tools/cubeide.mk
	@mkdir -p $(@D)
	@"$(CC)" $(CFLAGS) -c $< -o $@

$(OUT)/%.o: $(PROJECT)/%.s tools/cubeide.mk
	@mkdir -p $(@D)
	@"$(CC)" $(MCU) -g3 -DDEBUG -c -x assembler-with-cpp $< -o $@

$(OUT)/$(PROJECT).elf: $(OBJECTS) $(PROJECT)/STM32F769NIHX_FLASH.ld
	@"$(CC)" -o $@ $(OBJECTS) $(LDFLAGS)
	@"$(SIZE)" $@

$(OUT)/$(PROJECT).hex: $(OUT)/$(PROJECT).elf
	@"$(OBJCOPY)" -O ihex $< $@

$(OUT)/$(PROJECT).bin: $(OUT)/$(PROJECT).elf
	@"$(OBJCOPY)" -O binary $< $@

-include $(OBJECTS:.o=.d)
