#ifndef TCP_BOARD_LAN8742_H
#define TCP_BOARD_LAN8742_H

#include <stdint.h>
#include "stm32f7xx_hal_conf.h"

#define LAN8742_MODE_UNREADABLE (-1)
#define LAN8742_MODE_READY 1U
#define LAN8742_MODE_10M 2U
#define LAN8742_MODE_FULL 4U

/* BSR link is latched low. A read error is unknown, not a cable loss. */
static inline int lan8742_link_mode(int (*read_register)(uint16_t, uint32_t *))
{
    uint32_t status;
    if (!read_register(PHY_BSR, &status) || !read_register(PHY_BSR, &status))
        return LAN8742_MODE_UNREADABLE;
    if ((status & (PHY_LINKED_STATUS | PHY_AUTONEGO_COMPLETE)) !=
        (PHY_LINKED_STATUS | PHY_AUTONEGO_COMPLETE)) return 0;
    if (!read_register(PHY_SR, &status)) return LAN8742_MODE_UNREADABLE;
    return LAN8742_MODE_READY |
           (status & PHY_SPEED_STATUS ? LAN8742_MODE_10M : 0U) |
           (status & PHY_DUPLEX_STATUS ? LAN8742_MODE_FULL : 0U);
}

#endif
