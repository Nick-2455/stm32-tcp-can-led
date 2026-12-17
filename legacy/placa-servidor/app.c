#include <string.h>
#include "../common/app.h"
#include "../common/app_tcp.h"
#include "lwip/sys.h"
#include "led.h"
#include "can_led.h"

#define LED_PULSE_MS 200U

volatile uint32_t server_accepted, server_rejected;
volatile uint32_t server_can_queued, server_can_ok, server_can_failed;
volatile uint32_t server_can_dropped, server_can_led_on;

/* One connection, one retained pbuf chain and one frame being parsed or sent. */
static struct tcp_pcb *connection;
static struct pbuf *pending, *segment;
static u16_t offset;
static uint32_t activity, listen_attempt;
static bool listening, attempted, peer_closed, output_pending;
static uint8_t frame[APP_FRAME_SIZE], filled;
static uint32_t led_since;
static bool led_active;

static uint32_t can_pending, can_mailbox, can_started;
static uint8_t can_value;
static bool can_in_flight;

static void update_can(uint32_t now)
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
        } else if (now - can_started >= CAN_LED_TX_TIMEOUT_MS) {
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
            can_started = now;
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
    return ERR_OK;
}

static void listen(uint32_t now)
{
    if (listening || (attempted && now - listen_attempt < 1000U)) return;
    attempted = true;
    listen_attempt = now;
    struct tcp_pcb *pcb = tcp_new();
    if (!pcb) return;
    struct tcp_pcb *listener = NULL;
    if (tcp_bind(pcb, IP_ADDR_ANY, APP_PORT) == ERR_OK) listener = tcp_listen(pcb);
    if (!listener) {
        if (tcp_close(pcb) != ERR_OK) tcp_abort(pcb);
        return;
    }
    tcp_accept(listener, accept);
    listening = true;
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

void server_update(bool link)
{
    uint32_t now = sys_now();
    if (led_active && now - led_since >= LED_PULSE_MS) {
        led_active = false;
        board_led_set(false);
    }
    if (link) listen(now);
    struct tcp_pcb *pcb = connection;
    if (pcb) {
        if (!link || now - activity >= APP_SERVER_IDLE_MS) {
            (void)stop(pcb);
        } else {
            err_t error = service(pcb);
            if (error != ERR_OK && error != ERR_MEM) (void)stop(pcb);
        }
    }
    /* Submit new work in this update, and advance old work even without TCP. */
    update_can(sys_now());
}
