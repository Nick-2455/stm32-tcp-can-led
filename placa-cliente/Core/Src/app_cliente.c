/**
  ******************************************************************************
  * @file    app_cliente.c
  * @brief   Cliente TCP (LwIP Raw API): el pulsador USER envía una petición
  *          de 6 bytes a 192.168.77.2:5000 y espera la respuesta correlada.
  ******************************************************************************
  */
#include "app.h"
#include "app_tcp.h"
#include "lwip/sys.h"

volatile clientResult_t client_result = CLIENT_IDLE;
volatile clientState_t client_state = st_IDLE;
volatile uint32_t client_sequence;

static clientState_t fcn_IDLE(void);
static clientState_t fcn_CONNECTING(void);
static clientState_t fcn_SENDING(void);
static clientState_t fcn_WAITING(void);
static clientState_t fcn_CLOSING(void);
static clientState_t fcn_PANIC(void);
static void Run_StateMachine(void);

static clientState_t last_st = st_IDLE;
static struct tcp_pcb *connection;
static uint32_t phase_since, candidate_since, now;
static bool link_up, press_event, stable, candidate, output_pending;
static uint8_t request[APP_FRAME_SIZE], reply[APP_FRAME_SIZE], reply_size;

static err_t stop(struct tcp_pcb *pcb, clientResult_t status)
{
  app_tcp_disarm(pcb);
  connection = NULL;
  client_result = status;
  client_state = st_IDLE;
  tcp_abort(pcb);
  return ERR_ABRT;
}

static void failed(void *arg, err_t error)
{
  (void)arg;
  (void)error;
  /* lwIP has already released the PCB; there is nothing to close. */
  connection = NULL;
  if (client_state != st_CLOSING) client_result = CLIENT_TCP_ERROR;
  client_state = st_IDLE;
}

static err_t receive(void *arg, struct tcp_pcb *pcb, struct pbuf *packet, err_t error)
{
  (void)arg;
  if (pcb != connection) {
    if (packet) pbuf_free(packet);
    return ERR_OK;
  }
  bool closing = client_state == st_CLOSING;
  if (error != ERR_OK || !packet) {
    if (packet) pbuf_free(packet);
    if (error == ERR_OK && closing) return ERR_OK;
    return stop(pcb, closing ? client_result : CLIENT_TCP_ERROR);
  }
  u16_t size = packet->tot_len;
  if (client_state != st_WAITING || size > APP_FRAME_SIZE - reply_size) {
    pbuf_free(packet);
    return stop(pcb, CLIENT_PROTOCOL_ERROR);
  }
  for (struct pbuf *part = packet; part; part = part->next) {
    const uint8_t *bytes = part->payload;
    for (u16_t i = 0; i < part->len; ++i) reply[reply_size++] = bytes[i];
  }
  tcp_recved(pcb, size);
  pbuf_free(packet);
  if (reply_size < APP_FRAME_SIZE) return ERR_OK;
  if (reply[0] != APP_MAGIC || (reply[1] != APP_ACCEPTED && reply[1] != APP_BAD_REQUEST))
    return stop(pcb, CLIENT_PROTOCOL_ERROR);
  for (unsigned i = 2; i < APP_FRAME_SIZE; ++i) {
    if (request[i] != reply[i]) return stop(pcb, CLIENT_PROTOCOL_ERROR);
  }
  client_result = reply[1] == APP_ACCEPTED ? CLIENT_ACCEPTED : CLIENT_REJECTED;
  client_state = st_CLOSING;
  phase_since = sys_now();
  return ERR_OK;
}

static void arm(struct tcp_pcb *pcb)
{
  tcp_recv(pcb, receive);
  tcp_err(pcb, failed);
}

static err_t connected(void *arg, struct tcp_pcb *pcb, err_t error)
{
  (void)arg;
  if (pcb != connection) return ERR_OK;
  if (error != ERR_OK) return stop(pcb, CLIENT_TCP_ERROR);
  phase_since = sys_now();
  client_result = CLIENT_WAITING;
  client_state = st_SENDING;
  return ERR_OK;
}

/* Link loss and the per-phase deadline end every state that owns a PCB. */
static bool connection_lost(void)
{
  bool closing = client_state == st_CLOSING;
  if (!link_up) {
    (void)stop(connection, closing ? client_result : CLIENT_NO_LINK);
    return true;
  }
  uint32_t limit = client_state == st_CONNECTING ? APP_CONNECT_MS : APP_RESPONSE_MS;
  if (now - phase_since >= limit) {
    (void)stop(connection, closing ? client_result : CLIENT_TIMEOUT);
    return true;
  }
  return false;
}

static clientState_t flush(void)
{
  clientState_t returnValue = st_WAITING;
  if (output_pending) {
    err_t error = tcp_output(connection);
    if (error == ERR_OK) output_pending = false;
    else if (error != ERR_MEM) {
      (void)stop(connection, CLIENT_TCP_ERROR);
      returnValue = st_IDLE;
    }
  }
  return returnValue;
}

static clientState_t fcn_IDLE(void)
{
  clientState_t returnValue = st_PANIC; //just in case
  returnValue = st_IDLE;
  if (!press_event) return returnValue;
  if (!link_up) {
    client_result = CLIENT_NO_LINK;
    return returnValue;
  }
  struct tcp_pcb *pcb = tcp_new();
  if (!pcb) {
    client_result = CLIENT_TCP_ERROR;
    return returnValue;
  }
  static ip_addr_t server;
  IP4_ADDR(&server, 192, 168, 77, APP_SERVER_OCTET);
  connection = pcb;
  output_pending = false;
  reply_size = 0;
  phase_since = now;
  uint32_t sequence = ++client_sequence;
  request[0] = APP_MAGIC;
  request[1] = APP_REQUEST;
  for (unsigned i = APP_FRAME_SIZE; i-- > 2;) {
    request[i] = (uint8_t)sequence;
    sequence >>= 8;
  }
  client_result = CLIENT_CONNECTING;
  arm(pcb);
  if (tcp_connect(pcb, &server, APP_PORT, connected) != ERR_OK) {
    (void)stop(pcb, CLIENT_TCP_ERROR);
    return returnValue;
  }
  returnValue = st_CONNECTING;
  return returnValue;
}

static clientState_t fcn_CONNECTING(void)
{
  clientState_t returnValue = st_PANIC; //just in case
  if (!connection) return returnValue;
  /* connected() moves the machine to st_SENDING. */
  returnValue = connection_lost() ? st_IDLE : st_CONNECTING;
  return returnValue;
}

static clientState_t fcn_SENDING(void)
{
  clientState_t returnValue = st_PANIC; //just in case
  if (!connection) return returnValue;
  if (connection_lost()) return st_IDLE;
  returnValue = st_SENDING;
  if (tcp_sndbuf(connection) < APP_FRAME_SIZE) return returnValue;
  err_t error = tcp_write(connection, request, APP_FRAME_SIZE, TCP_WRITE_FLAG_COPY);
  if (error == ERR_MEM) return returnValue;
  if (error != ERR_OK) {
    (void)stop(connection, CLIENT_TCP_ERROR);
    return st_IDLE;
  }
  output_pending = true;
  returnValue = flush();
  return returnValue;
}

static clientState_t fcn_WAITING(void)
{
  clientState_t returnValue = st_PANIC; //just in case
  if (!connection) return returnValue;
  /* receive() moves the machine to st_CLOSING once a valid reply arrives. */
  returnValue = connection_lost() ? st_IDLE : flush();
  return returnValue;
}

static clientState_t fcn_CLOSING(void)
{
  clientState_t returnValue = st_PANIC; //just in case
  if (!connection) return returnValue;
  if (connection_lost()) return st_IDLE;
  app_tcp_disarm(connection);
  err_t error = tcp_close(connection);
  if (error == ERR_OK) {
    connection = NULL;
    returnValue = st_IDLE;
  } else if (error == ERR_MEM) {
    arm(connection);
    returnValue = st_CLOSING;
  } else {
    (void)stop(connection, client_result);
    returnValue = st_IDLE;
  }
  return returnValue;
}

static clientState_t fcn_PANIC(void)
{
  clientState_t returnValue = st_IDLE;
  /* A reply validated before the fault keeps its result; anything else failed. */
  clientResult_t status = last_st == st_CLOSING ? client_result : CLIENT_TCP_ERROR;
  if (connection) (void)stop(connection, status);
  else client_result = status;
  return returnValue;
}

static void Run_StateMachine(void)
{
  clientState_t current = client_state, next;
  switch (current) {
  case st_IDLE:       next = fcn_IDLE();       break;
  case st_CONNECTING: next = fcn_CONNECTING(); break;
  case st_SENDING:    next = fcn_SENDING();    break;
  case st_WAITING:    next = fcn_WAITING();    break;
  case st_CLOSING:    next = fcn_CLOSING();    break;
  default:            next = fcn_PANIC();      break;
  }
  if (next != current) last_st = current;
  client_state = next;
}

void client_init(bool pressed)
{
  stable = candidate = pressed;
  candidate_since = sys_now();
}

void client_update(bool link, bool pressed)
{
  now = sys_now();
  link_up = link;
  if (client_state != st_IDLE) Run_StateMachine();
  if (pressed != candidate) {
    candidate = pressed;
    candidate_since = now;
  }
  press_event = false;
  if (stable != candidate && now - candidate_since >= APP_DEBOUNCE_MS) {
    stable = candidate;
    press_event = stable;
  }
  /* A press while a request is in flight is ignored, not queued. */
  if (client_state == st_IDLE) Run_StateMachine();
  press_event = false;
}
