#ifndef TCP_BOARD_APP_H
#define TCP_BOARD_APP_H

#include <stdbool.h>
#include <stdint.h>

#define APP_PORT 5000U
#define APP_FRAME_SIZE 6U
#define APP_MAGIC 0x54U
#define APP_REQUEST 0x01U
#define APP_ACCEPTED 0x81U
#define APP_BAD_REQUEST 0x82U
#define APP_DEBOUNCE_MS 50U
#define APP_CONNECT_MS 3000U
#define APP_RESPONSE_MS 2000U
#define APP_SERVER_IDLE_MS 5000U

/* The baseline exposes these results over SWD, without using application LEDs. */
enum client_status {
    CLIENT_IDLE, CLIENT_CONNECTING, CLIENT_WAITING, CLIENT_ACCEPTED,
    CLIENT_REJECTED, CLIENT_PROTOCOL_ERROR, CLIENT_NO_LINK, CLIENT_TIMEOUT,
    CLIENT_TCP_ERROR
};
extern volatile enum client_status client_result;
extern volatile uint32_t client_sequence;
extern volatile uint32_t server_accepted, server_rejected;

void client_init(bool pressed);
void client_update(bool link, bool pressed);
void server_update(bool link);

#endif
