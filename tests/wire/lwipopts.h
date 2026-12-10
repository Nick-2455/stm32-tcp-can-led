/* Host ABI adapter only: firmware keeps its original 32-bit alignment. */
#ifndef TEST_WIRE_LWIPOPTS_H
#define TEST_WIRE_LWIPOPTS_H
#include <stdint.h>
#include "../../placa-cliente/LWIP/Target/lwipopts.h" // IWYU pragma: export
#if UINTPTR_MAX > UINT32_MAX
#undef MEM_ALIGNMENT
#define MEM_ALIGNMENT 8
#endif
#endif
