BOARD := placa-cliente
# Last IP octet and MAC byte; give every client on the switch a different one.
CLIENT_OCTET ?= 1
EXTRA_FLAGS := -DAPP_CLIENT_OCTET=$(CLIENT_OCTET)
include ../common/firmware.mk
