HOST_CC ?= cc
LWIP := vendor/Middlewares/Third_Party/LwIP
APP := placa-cliente/app.c placa-servidor/app.c
APP_HEADERS := $(wildcard common/*.h) placa-servidor/led.h placa-servidor/can_led.h
.PHONY: all test focused proximity-test cache-test link-test wire-test firmware client server
all: test firmware

tests/build/test_tcp: tests/test_tcp.c $(APP) $(APP_HEADERS) $(shell find $(LWIP)/src/include $(LWIP)/system -type f)
	mkdir -p "$(@D)"
	"$(HOST_CC)" -std=c11 -Wall -Wextra -Werror -Icommon -I"$(LWIP)/src/include" -I"$(LWIP)/system" tests/test_tcp.c placa-cliente/app.c placa-servidor/app.c -o "$@"

focused: tests/build/test_tcp tests/run_tcp.py
	python3 -B tests/run_tcp.py "$<"

tests/build/test_phy: tests/test_phy.c common/lan8742.h common/stm32f7xx_hal_conf.h
	mkdir -p "$(@D)"
	"$(HOST_CC)" -std=c11 -Wall -Wextra -Werror tests/test_phy.c -o "$@"

tests/build/independent: tests/independent.c tests/test_tcp.c $(APP) $(APP_HEADERS) $(shell find $(LWIP)/src/include $(LWIP)/system -type f)
	mkdir -p "$(@D)"
	"$(HOST_CC)" -std=c11 -Wall -Wextra -Werror -Icommon -I"$(LWIP)/src/include" -I"$(LWIP)/system" "$<" $(APP) -o "$@"

tests/build/test_proximity: tests/test_proximity.c placa-cliente/proximity.h common/app.h
	mkdir -p "$(@D)"
	"$(HOST_CC)" -std=c11 -Wall -Wextra -Werror -Icommon -Iplaca-cliente "$<" -o "$@"

proximity-test: tests/build/test_proximity
	./tests/build/test_proximity

tests/build/test_cache: tests/test_cache.c common/cache.h
	mkdir -p "$(@D)"
	"$(HOST_CC)" -std=c11 -Wall -Wextra -Werror "$<" -o "$@"

cache-test: tests/build/test_cache
	./tests/build/test_cache

tests/build/cache_repeat: tests/cache_repeat.c common/cache.h
	mkdir -p "$(@D)"
	"$(HOST_CC)" -std=c11 -Wall -Wextra -Werror -Icommon "$<" -o "$@"

tests/build/test_link: tests/test_link.c tests/link_stubs/stm32f7xx_hal.h common/ethernetif.c common/ethernetif.h common/lan8742.h common/stm32f7xx_hal_conf.h
	mkdir -p "$(@D)"
	"$(HOST_CC)" -std=c11 -Wall -Wextra -Werror '-D__DSB()=((void)0)' -Itests/link_stubs -Icommon -I"$(LWIP)/src/include" -I"$(LWIP)/system" "$<" -o "$@"

tests/build/link_extra: tests/link_extra.c tests/test_link.c tests/link_stubs/stm32f7xx_hal.h common/ethernetif.c common/ethernetif.h common/lan8742.h common/stm32f7xx_hal_conf.h
	mkdir -p "$(@D)"
	"$(HOST_CC)" -std=c11 -Wall -Wextra -Werror '-D__DSB()=((void)0)' -Itests/link_stubs -Icommon -I"$(LWIP)/src/include" -I"$(LWIP)/system" "$<" -o "$@"

link-test: tests/build/test_link tests/build/link_extra
	./tests/build/test_link
	./tests/build/link_extra

LWIP_HOST_SRC := $(sort $(wildcard $(LWIP)/src/core/*.c $(LWIP)/src/core/ipv4/*.c $(LWIP)/src/netif/*.c))

tests/build/test_lwip_wire: tests/wire/test_lwip_wire.c tests/wire/lwipopts.h $(APP) common/ethernetif.c tests/link_stubs/stm32f7xx_hal.h $(APP_HEADERS) $(LWIP_HOST_SRC) $(shell find $(LWIP)/src/include $(LWIP)/system -type f)
	mkdir -p "$(@D)"
	"$(HOST_CC)" -std=c11 -Wall -Wextra -Werror '-D__DSB()=((void)0)' -Itests/wire -Itests/link_stubs -Icommon -I"$(LWIP)/src/include" -I"$(LWIP)/system" tests/wire/test_lwip_wire.c $(APP) $(LWIP_HOST_SRC) -o "$@"

wire-test: tests/build/test_lwip_wire
	./tests/build/test_lwip_wire client
	./tests/build/test_lwip_wire server

test: focused proximity-test cache-test link-test wire-test tests/build/test_phy tests/build/independent tests/build/cache_repeat
	./tests/build/cache_repeat
	./tests/build/test_phy
	./tests/build/independent retry-fin
	./tests/build/independent blocked-expiry
	./tests/build/independent wrap-invalid

firmware: client server
client:
	$(MAKE) -C placa-cliente firmware
server:
	$(MAKE) -C placa-servidor firmware
