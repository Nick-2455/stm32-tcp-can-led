#ifndef TCP_BOARD_APP_TCP_H
#define TCP_BOARD_APP_TCP_H

#include "lwip/tcp.h"

#define APP_ADDRESS(last) IPADDR4_INIT_BYTES(192, 168, 77, last)
/* Each client on the same switch needs its own octet: it sets both the IP
 * (192.168.77.N) and the last MAC byte. Build with `make CLIENT_OCTET=N`. */
#ifndef APP_CLIENT_OCTET
#define APP_CLIENT_OCTET 1
#endif
#define APP_SERVER_OCTET 2

#if APP_CLIENT_OCTET < 1 || APP_CLIENT_OCTET > 254 || APP_CLIENT_OCTET == APP_SERVER_OCTET
#error "APP_CLIENT_OCTET must be 1-254 and differ from APP_SERVER_OCTET"
#endif

/* After a successful close, lwIP owns the PCB and may still be sending FIN. */
static inline void app_tcp_disarm(struct tcp_pcb *pcb)
{
    tcp_arg(pcb, NULL);
    tcp_recv(pcb, NULL);
    tcp_err(pcb, NULL);
}

#endif
