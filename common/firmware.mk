GCC_PATH ?= /Applications/STM32CubeIDE.app/Contents/Eclipse/plugins/com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32.14.3.rel1.macosaarch64_1.0.0.202602081740/tools/bin
TOOLCHAIN := $(if $(strip $(GCC_PATH)),$(GCC_PATH)/)arm-none-eabi-
ARM_CC := $(TOOLCHAIN)gcc
OBJCOPY := $(TOOLCHAIN)objcopy
SIZE := $(TOOLCHAIN)size

SHARED := ../common
VENDOR := ../vendor
HAL := $(VENDOR)/Drivers/STM32F7xx_HAL_Driver
CMSIS := $(VENDOR)/Drivers/CMSIS
LWIP := $(VENDOR)/Middlewares/Third_Party/LwIP
LINKER := $(SHARED)/STM32F769I_FLASH.ld
IMAGE := build/$(BOARD)
MAP := $(IMAGE).map
MCU := -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard
INCLUDES := -I$(SHARED) -I$(HAL)/Inc -I$(CMSIS)/Include -I$(CMSIS)/Device/ST/STM32F7xx/Include \
            -I$(LWIP)/src/include -I$(LWIP)/system
FLAGS := $(MCU) -std=c11 -DUSE_HAL_DRIVER -DSTM32F769xx $(INCLUDES) -Og -g -Wall -Wextra \
         -ffunction-sections -fdata-sections -MMD -MP $(EXTRA_FLAGS)

HAL_OBJECTS := $(notdir $(patsubst %.c,%.o,$(wildcard $(HAL)/Src/*.c)))
LWIP_DIRS := $(addprefix $(LWIP)/src/,core core/ipv4 netif)
LWIP_OBJECTS := $(notdir $(patsubst %.c,%.o,$(foreach dir,$(LWIP_DIRS),$(wildcard $(dir)/*.c))))
OBJECTS := $(addprefix build/,main.o app.o board.o ethernetif.o system_stm32f7xx.o startup_stm32f769xx.o $(HAL_OBJECTS) $(LWIP_OBJECTS))
vpath %.c $(SHARED) $(VENDOR)/Src $(HAL)/Src $(LWIP_DIRS)

.PHONY: firmware map-check FORCE
firmware: $(IMAGE).bin $(IMAGE).hex map-check

# Rewritten only when FLAGS change, so `make CLIENT_OCTET=3` rebuilds everything.
build/flags.stamp: FORCE | build
	@echo '$(FLAGS)' | cmp -s - $@ || echo '$(FLAGS)' > $@

build/%.o: %.c $(SHARED)/firmware.mk build/flags.stamp | build
	@"$(ARM_CC)" $(FLAGS) -c "$<" -o "$@"

build/startup_stm32f769xx.o: $(VENDOR)/startup/startup_stm32f769xx.s $(SHARED)/firmware.mk build/flags.stamp | build
	@"$(ARM_CC)" $(MCU) -x assembler-with-cpp -c "$<" -o "$@"

build/%.elf build/%.map: $(OBJECTS) $(LINKER) $(SHARED)/firmware.mk
	"$(ARM_CC)" $(MCU) -specs=nano.specs -T"$(LINKER)" $(OBJECTS) -Wl,-Map="build/$*.map",--gc-sections -lc -lm -lnosys -o "build/$*.elf"
	"$(SIZE)" "build/$*.elf"

$(IMAGE).bin: $(IMAGE).elf
	"$(OBJCOPY)" -O binary "$<" "$@"

$(IMAGE).hex: $(IMAGE).elf
	"$(OBJCOPY)" -O ihex "$<" "$@"

map-check: $(MAP) ../tests/check_map.py
	python3 -B ../tests/check_map.py "$(MAP)"

build:
	mkdir -p "$@"

-include $(OBJECTS:.o=.d)
