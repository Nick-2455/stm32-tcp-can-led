/**
  ******************************************************************************
  * @file    app_tcp.h
  * @brief   Direcciones y utilidades LwIP Raw API compartidas por ambas placas.
  *          Este archivo debe ser idéntico en ambos proyectos.
  ******************************************************************************
  */
#ifndef APP_TCP_H
#define APP_TCP_H

#include "lwip/tcp.h"

#define APP_CLIENT_OCTET 1U
#define APP_SERVER_OCTET 2U

/* After a successful close, lwIP owns the PCB and may still be sending FIN. */
static inline void app_tcp_disarm(struct tcp_pcb *pcb)
{
  tcp_recv(pcb, NULL);
  tcp_err(pcb, NULL);
}

#endif /* APP_TCP_H */
