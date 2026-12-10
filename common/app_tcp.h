#ifndef TCP_BOARD_APP_TCP_H
#define TCP_BOARD_APP_TCP_H

#include "lwip/tcp.h"

#define APP_ADDRESS(last) IPADDR4_INIT_BYTES(192, 168, 77, last)
#define APP_CLIENT_OCTET 1
#define APP_SERVER_OCTET 2

/* After a successful close, lwIP owns the PCB and may still be sending FIN. */
static inline void app_tcp_disarm(struct tcp_pcb *pcb)
{
    tcp_arg(pcb, NULL);
    tcp_recv(pcb, NULL);
    tcp_err(pcb, NULL);
}

#endif
