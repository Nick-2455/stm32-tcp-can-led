HOST_CC ?= cc
BOARDS := placa-cliente placa-servidor
LWIP := placa-cliente/Middlewares/Third_Party/LwIP
APP := placa-cliente/Core/Src/app_cliente.c placa-servidor/Core/Src/app_servidor.c
SHARED_HEADERS := Core/Inc/app.h Core/Inc/app_tcp.h LWIP/Target/lwipopts.h
HOST_FLAGS := -std=c11 -Wall -Wextra -Werror -DLWIP_DONT_PROVIDE_BYTEORDER_FUNCTIONS \
              -Iplaca-cliente/Core/Inc -Iplaca-servidor/Core/Inc -Iplaca-cliente/LWIP/Target \
              -I$(LWIP)/src/include -I$(LWIP)/system
LWIP_HOST_SRC := $(sort $(wildcard $(LWIP)/src/core/*.c $(LWIP)/src/core/ipv4/*.c) $(LWIP)/src/netif/ethernet.c)
DEPS := $(APP) $(addprefix placa-cliente/,$(SHARED_HEADERS)) placa-servidor/Core/Inc/can_led.h

.PHONY: all test shared focused independent proximity-test wire-test firmware $(BOARDS)
all: test firmware

shared:
	@for f in $(SHARED_HEADERS); do cmp -s placa-cliente/$$f placa-servidor/$$f || \
	  { echo "FAIL $$f differs between boards"; exit 1; }; done
	@echo "PASS shared protocol headers and lwipopts.h are identical in both projects"

tests/build/test_tcp: tests/test_tcp.c $(DEPS)
	@mkdir -p $(@D)
	"$(HOST_CC)" $(HOST_FLAGS) tests/test_tcp.c $(APP) -o $@

tests/build/independent: tests/independent.c tests/test_tcp.c $(DEPS)
	@mkdir -p $(@D)
	"$(HOST_CC)" $(HOST_FLAGS) tests/independent.c $(APP) -o $@

tests/build/test_lwip_wire: tests/wire/test_lwip_wire.c tests/wire/lwipopts.h $(DEPS) $(LWIP_HOST_SRC)
	@mkdir -p $(@D)
	"$(HOST_CC)" $(subst -Iplaca-cliente/LWIP/Target,-Itests/wire -Iplaca-cliente/LWIP/Target,$(HOST_FLAGS)) \
	  tests/wire/test_lwip_wire.c $(APP) $(LWIP_HOST_SRC) -o $@

tests/build/test_proximity: tests/test_proximity.c placa-cliente/Core/Inc/proximity.h placa-cliente/Core/Inc/app.h
	@mkdir -p $(@D)
	"$(HOST_CC)" -std=c11 -Wall -Wextra -Werror -Iplaca-cliente/Core/Inc $< -o $@

proximity-test: tests/build/test_proximity
	./$<

focused: tests/build/test_tcp tests/run_tcp.py
	python3 -B tests/run_tcp.py $<

independent: tests/build/independent
	./$< retry-fin
	./$< blocked-expiry
	./$< wrap-invalid

wire-test: tests/build/test_lwip_wire
	./$< client
	./$< server

test: shared focused proximity-test independent wire-test

firmware: $(BOARDS)
$(BOARDS):
	$(MAKE) -f tools/cubeide.mk PROJECT=$@
	python3 -B tests/check_map.py $@/Debug/$@.map
