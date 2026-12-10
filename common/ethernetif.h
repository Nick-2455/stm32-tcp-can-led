#ifndef TCP_BOARD_ETHERNETIF_H
#define TCP_BOARD_ETHERNETIF_H

#include "lwip/netif.h"

err_t ethernetif_init(struct netif *netif);
void ethernetif_input(struct netif *netif);
void ethernetif_poll_link(struct netif *netif);

#endif
