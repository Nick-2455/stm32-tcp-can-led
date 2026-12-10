#include "../common/app.h"
#include "../common/app_tcp.h"
#include "lwip/sys.h"

volatile enum client_status client_result;
volatile uint32_t client_sequence;

static struct tcp_pcb *connection;
static uint32_t phase_since, candidate_since;
static bool stable, candidate, queued, output_pending, finishing;
static uint8_t request[APP_FRAME_SIZE], reply[APP_FRAME_SIZE], reply_size;

static err_t stop(struct tcp_pcb *pcb, enum client_status status)
{
    app_tcp_disarm(pcb);
    connection = NULL;
    client_result = status;
    tcp_abort(pcb);
    return ERR_ABRT;
}

static void failed(void *arg, err_t error)
{
    (void)arg;
    (void)error;
    /* lwIP has already released the PCB; there is nothing to close. */
    connection = NULL;
    if (!finishing) client_result = CLIENT_TCP_ERROR;
}

static err_t receive(void *arg, struct tcp_pcb *pcb, struct pbuf *packet, err_t error)
{
    (void)arg;
    if (pcb != connection) {
        if (packet) pbuf_free(packet);
        return ERR_OK;
    }
    if (error != ERR_OK || !packet) {
        if (packet) pbuf_free(packet);
        if (error == ERR_OK && finishing) return ERR_OK;
        return stop(pcb, finishing ? client_result : CLIENT_TCP_ERROR);
    }
    u16_t size = packet->tot_len;
    if (finishing || !queued || size > APP_FRAME_SIZE - reply_size) {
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
    finishing = true;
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
    return ERR_OK;
}

static void start(uint32_t now)
{
    static const ip_addr_t server = APP_ADDRESS(APP_SERVER_OCTET);
    struct tcp_pcb *pcb = tcp_new();
    if (!pcb) {
        client_result = CLIENT_TCP_ERROR;
        return;
    }
    connection = pcb;
    queued = output_pending = finishing = false;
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
    if (tcp_connect(pcb, &server, APP_PORT, connected) != ERR_OK)
        (void)stop(pcb, CLIENT_TCP_ERROR);
}

void client_init(bool pressed)
{
    stable = candidate = pressed;
    candidate_since = sys_now();
}

static void service(bool link, uint32_t now)
{
    struct tcp_pcb *pcb = connection;
    if (!pcb) return;
    if (!link) {
        (void)stop(pcb, finishing ? client_result : CLIENT_NO_LINK);
        return;
    }
    uint32_t limit = client_result == CLIENT_CONNECTING ? APP_CONNECT_MS : APP_RESPONSE_MS;
    if (now - phase_since >= limit) {
        (void)stop(pcb, finishing ? client_result : CLIENT_TIMEOUT);
        return;
    }
    if (finishing) {
        app_tcp_disarm(pcb);
        err_t error = tcp_close(pcb);
        if (error == ERR_OK) connection = NULL;
        else if (error == ERR_MEM) arm(pcb);
        else (void)stop(pcb, client_result);
        return;
    }
    if (client_result == CLIENT_CONNECTING) return;
    if (!queued) {
        err_t error = tcp_write(pcb, request, APP_FRAME_SIZE, TCP_WRITE_FLAG_COPY);
        if (error == ERR_MEM) return;
        if (error != ERR_OK) {
            (void)stop(pcb, CLIENT_TCP_ERROR);
            return;
        }
        queued = output_pending = true;
    }
    if (output_pending) {
        err_t error = tcp_output(pcb);
        if (error == ERR_OK) output_pending = false;
        else if (error != ERR_MEM) (void)stop(pcb, CLIENT_TCP_ERROR);
    }
}

void client_update(bool link, bool pressed)
{
    uint32_t now = sys_now();
    service(link, now);
    if (pressed != candidate) {
        candidate = pressed;
        candidate_since = now;
    }
    if (stable != candidate && now - candidate_since >= APP_DEBOUNCE_MS) {
        stable = candidate;
        if (stable && !connection) {
            if (link) start(now);
            else client_result = CLIENT_NO_LINK;
        }
    }
}
