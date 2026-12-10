/**
  ******************************************************************************
  * @file    app_servidor.c
  * @brief   Servidor TCP (LwIP Raw API) en el puerto 5000: valida cada trama
  *          de 6 bytes, responde ACCEPTED/BAD_REQUEST, hace destellar LD1 y
 *          alterna por CAN1 el LED del LM3S2110 en cada petición aceptada.
  ******************************************************************************
  */
#include <string.h>
#include "app.h"
#include "app_tcp.h"
#include "can_led.h"
#include "lwip/sys.h"

volatile uint32_t server_accepted, server_rejected;
volatile serverState_t server_state = st_SRV_NO_LISTENER;
volatile uint32_t server_can_queued, server_can_ok, server_can_failed;
volatile uint32_t server_can_dropped, server_can_led_on;

static serverState_t fcn_SRV_NO_LISTENER(void);
static serverState_t fcn_SRV_LISTENING(void);
static serverState_t fcn_SRV_CONNECTED(void);
static serverState_t fcn_SRV_PANIC(void);
static void Run_StateMachine(void);

/* One connection, one retained pbuf chain and one frame being parsed or sent. */
static struct tcp_pcb *listener, *connection;
static struct pbuf *pending, *segment;
static u16_t offset;
static uint32_t now, activity, listen_attempt, led_since;
static bool link_up, attempted, peer_closed, output_pending, led_active;
static uint8_t frame[APP_FRAME_SIZE], filled;
static uint32_t can_pending, can_mailbox, can_started;
static uint8_t can_value;
static bool can_in_flight;

/* One frame in flight; it counts as sent only with this mailbox's RQCP and TXOK. */
static void update_can(uint32_t time)
{
  if (can_in_flight) {
    uint32_t tsr = board_can_tsr();
    if (tsr & can_tx_rqcp_mask(can_mailbox)) {
      board_can_finish(can_mailbox, false);
      if (can_tx_completion_ok(can_mailbox, tsr)) {
        server_can_led_on = can_value;
        ++server_can_ok;
      } else {
        ++server_can_failed;
      }
    } else if (time - can_started >= CAN_LED_TX_TIMEOUT_MS) {
      board_can_finish(can_mailbox, true);
      ++server_can_failed;
    } else {
      return;
    }
    can_in_flight = false;
  }
  if (can_pending) {
    --can_pending;
    can_value = server_can_led_on ? CAN_LED_OFF : CAN_LED_ON;
    if (board_can_submit(can_value, &can_mailbox)) {
      can_started = time;
      can_in_flight = true;
      ++server_can_queued;
    } else {
      ++server_can_failed;
    }
  }
}

static void release(void)
{
  if (pending) pbuf_free(pending);
  pending = segment = NULL;
  connection = NULL;
  offset = filled = 0;
  peer_closed = output_pending = false;
  server_state = st_SRV_LISTENING;
}

static err_t stop(struct tcp_pcb *pcb)
{
  app_tcp_disarm(pcb);
  release();
  tcp_abort(pcb);
  return ERR_ABRT;
}

static void failed(void *arg, err_t error)
{
  (void)arg;
  (void)error;
  release();  /* The PCB is already gone. The retained pbuf is still ours. */
}

static err_t receive(void *arg, struct tcp_pcb *pcb, struct pbuf *packet, err_t error)
{
  (void)arg;
  if (pcb != connection || error != ERR_OK) {
    if (packet) pbuf_free(packet);
    return pcb == connection ? stop(pcb) : ERR_OK;
  }
  if (!packet) {
    peer_closed = true;
  } else {
    if (pending) return ERR_MEM;  /* lwIP retains and retries this packet. */
    pending = segment = packet;
    activity = sys_now();
  }
  return ERR_OK;
}

static void arm(struct tcp_pcb *pcb)
{
  tcp_recv(pcb, receive);
  tcp_err(pcb, failed);
}

static err_t accept(void *arg, struct tcp_pcb *pcb, err_t error)
{
  (void)arg;
  if (error != ERR_OK) return error;
  if (connection) return ERR_MEM;
  connection = pcb;
  activity = sys_now();
  arm(pcb);
  server_state = st_SRV_CONNECTED;
  return ERR_OK;
}

static void read_frame(struct tcp_pcb *pcb)
{
  while (segment && filled < APP_FRAME_SIZE) {
    u16_t count = (u16_t)(segment->len - offset);
    if (count > APP_FRAME_SIZE - filled) count = (u16_t)(APP_FRAME_SIZE - filled);
    if (count) {
      memcpy(frame + filled, (const uint8_t *)segment->payload + offset, count);
      tcp_recved(pcb, count);
      filled += (uint8_t)count;
      offset += count;
    }
    if (offset == segment->len) {
      segment = segment->next;
      offset = 0;
    }
  }
  if (filled == APP_FRAME_SIZE) {
    if (frame[0] == APP_MAGIC && frame[1] == APP_REQUEST) {
      frame[1] = APP_ACCEPTED;
      ++server_accepted;
      led_since = sys_now();
      led_active = true;
      board_led_set(true);
      if (can_pending < CAN_LED_QUEUE_MAX) ++can_pending;
      else ++server_can_dropped;
    } else {
      frame[0] = APP_MAGIC;
      frame[1] = APP_BAD_REQUEST;
      ++server_rejected;
    }
  }
}

static err_t service(struct tcp_pcb *pcb)
{
  for (;;) {
    if (filled == APP_FRAME_SIZE) {
      if (tcp_sndbuf(pcb) < APP_FRAME_SIZE) return ERR_MEM;
      err_t error = tcp_write(pcb, frame, APP_FRAME_SIZE, TCP_WRITE_FLAG_COPY);
      if (error != ERR_OK) return error;
      filled = 0;
      output_pending = true;
    }
    if (output_pending) {
      err_t error = tcp_output(pcb);
      if (error != ERR_OK) return error;
      output_pending = false;
    }
    if (!segment) break;
    read_frame(pcb);
  }
  if (pending) {
    pbuf_free(pending);
    pending = NULL;
  }
  if (peer_closed) {
    app_tcp_disarm(pcb);
    err_t error = tcp_close(pcb);
    if (error == ERR_OK) release();
    else arm(pcb);
    return error;
  }
  return ERR_OK;
}

static serverState_t fcn_SRV_NO_LISTENER(void)
{
  serverState_t returnValue = st_SRV_PANIC; //just in case
  returnValue = st_SRV_NO_LISTENER;
  if (!link_up || (attempted && now - listen_attempt < APP_LISTEN_RETRY_MS)) return returnValue;
  attempted = true;
  listen_attempt = now;
  struct tcp_pcb *pcb = tcp_new();
  if (!pcb) return returnValue;
  if (tcp_bind(pcb, IP_ADDR_ANY, APP_PORT) == ERR_OK) listener = tcp_listen(pcb);
  if (!listener) {
    if (tcp_close(pcb) != ERR_OK) tcp_abort(pcb);
    return returnValue;
  }
  tcp_accept(listener, accept);
  returnValue = st_SRV_LISTENING;
  return returnValue;
}

static serverState_t fcn_SRV_LISTENING(void)
{
  serverState_t returnValue = st_SRV_PANIC; //just in case
  if (!listener) return returnValue;
  /* accept() moves the machine to st_SRV_CONNECTED. */
  returnValue = st_SRV_LISTENING;
  return returnValue;
}

static serverState_t fcn_SRV_CONNECTED(void)
{
  serverState_t returnValue = st_SRV_PANIC; //just in case
  struct tcp_pcb *pcb = connection;
  if (!pcb) return returnValue;
  if (!link_up || now - activity >= APP_SERVER_IDLE_MS) {
    (void)stop(pcb);
    return st_SRV_LISTENING;
  }
  err_t error = service(pcb);
  if (error != ERR_OK && error != ERR_MEM) (void)stop(pcb);
  returnValue = connection ? st_SRV_CONNECTED : st_SRV_LISTENING;
  return returnValue;
}

static serverState_t fcn_SRV_PANIC(void)
{
  /* Drop the connection (if any) and fall back to what the listener allows. */
  if (connection) (void)stop(connection);
  return listener ? st_SRV_LISTENING : st_SRV_NO_LISTENER;
}

static void Run_StateMachine(void)
{
  serverState_t next;
  switch (server_state) {
  case st_SRV_NO_LISTENER: next = fcn_SRV_NO_LISTENER(); break;
  case st_SRV_LISTENING:   next = fcn_SRV_LISTENING();   break;
  case st_SRV_CONNECTED:   next = fcn_SRV_CONNECTED();   break;
  default:                 next = fcn_SRV_PANIC();       break;
  }
  server_state = next;
}

void server_update(bool link)
{
  now = sys_now();
  link_up = link;
  if (led_active && now - led_since >= APP_LED_PULSE_MS) {
    led_active = false;
    board_led_set(false);
  }
  Run_StateMachine();
  /* Submit new work in this update, and advance old work even without TCP. */
  update_can(sys_now());
}
