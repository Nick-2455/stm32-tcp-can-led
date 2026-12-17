#ifndef TCP_BOARD_H
#define TCP_BOARD_H

#include <stdbool.h>
#include <stdint.h>

_Noreturn void board_run(uint8_t host, void (*init)(void), void (*step)(bool));

#endif
