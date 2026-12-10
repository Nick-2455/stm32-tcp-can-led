/**
  ******************************************************************************
  * @file    app.h
  * @brief   Protocolo TCP compartido por placa-cliente y placa-servidor.
  *          Este archivo debe ser idéntico en ambos proyectos.
  ******************************************************************************
  */
#ifndef APP_H
#define APP_H

#include <stdbool.h>
#include <stdint.h>

#define APP_PORT            5000U
#define APP_FRAME_SIZE      6U
#define APP_MAGIC           0x54U
#define APP_REQUEST         0x01U
#define APP_ACCEPTED        0x81U
#define APP_BAD_REQUEST     0x82U
#define APP_DEBOUNCE_MS     50U
#define APP_CONNECT_MS      3000U
#define APP_RESPONSE_MS     2000U
#define APP_SERVER_IDLE_MS  5000U
#define APP_LISTEN_RETRY_MS 1000U
#define APP_LED_PULSE_MS    200U

/* Último resultado del cliente; main.c lo imprime por UART1 cuando cambia. */
typedef enum
{
  CLIENT_IDLE = 0, CLIENT_CONNECTING, CLIENT_WAITING, CLIENT_ACCEPTED,
  CLIENT_REJECTED, CLIENT_PROTOCOL_ERROR, CLIENT_NO_LINK, CLIENT_TIMEOUT,
  CLIENT_TCP_ERROR
} clientResult_t;

typedef enum
{
  st_PANIC = 0, st_IDLE, st_CONNECTING, st_SENDING, st_WAITING, st_CLOSING
} clientState_t;

typedef enum
{
  st_SRV_PANIC = 0, st_SRV_NO_LISTENER, st_SRV_LISTENING, st_SRV_CONNECTED
} serverState_t;

extern volatile clientResult_t client_result;
extern volatile clientState_t client_state;
extern volatile uint32_t client_sequence;
extern volatile serverState_t server_state;
extern volatile uint32_t server_accepted, server_rejected;

void client_init(bool pressed);
void client_update(bool link, bool pressed);
void server_update(bool link);

/* Implementada en main.c del servidor con BSP_LED_On/BSP_LED_Off(LED1). */
void board_led_set(bool on);

#endif /* APP_H */
