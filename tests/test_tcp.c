/* Real app sources and lwIP declarations; deterministic raw API and clock fakes. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../common/app.h"
#include "../placa-servidor/led.h"
#include "../placa-servidor/can_led.h"
#include "lwip/tcp.h"

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "line %d: %s\n", __LINE__, #test); exit(1); \
} } while (0)

static struct tcp_pcb pool[8], inbound, other;
static struct tcp_pcb *outbound;
static tcp_accept_fn accept_fn;
static tcp_connected_fn connected_fn;
static uint32_t now;
static bool led_on;
static unsigned led_on_writes;
static unsigned allocations, connects, closes, aborts, frees, recved, writes, outputs;
static unsigned written;
static uint8_t wire[64];
static err_t connect_error, write_error, output_error, close_error, bind_error;
static bool no_memory, listen_error;
static uint32_t fake_can_tsr, fake_can_mailbox = 1U;
static bool can_submit_error;
static unsigned can_submits, can_finishes;
static uint8_t can_values[16];
static struct { uint32_t mailbox; bool aborted; } can_finished[16];
const ip_addr_t ip_addr_any = {0};

u32_t sys_now(void) { return now; }
void board_led_set(bool on)
{
    led_on = on;
    if (on) ++led_on_writes;
}
bool board_can_submit(uint8_t value, uint32_t *mailbox)
{
    CHECK(can_submits < sizeof can_values);
    can_values[can_submits++] = value;
    if (can_submit_error) return false;
    fake_can_tsr = 0;
    *mailbox = fake_can_mailbox;
    return true;
}
uint32_t board_can_tsr(void) { return fake_can_tsr; }
void board_can_finish(uint32_t mailbox, bool abort_requested)
{
    CHECK(can_finishes < sizeof can_finished / sizeof *can_finished);
    can_finished[can_finishes].mailbox = mailbox;
    can_finished[can_finishes++].aborted = abort_requested;
}
struct tcp_pcb *tcp_new(void)
{
    if (no_memory) return NULL;
    CHECK(allocations < sizeof pool / sizeof *pool);
    return &pool[allocations++];
}
err_t tcp_bind(struct tcp_pcb *pcb, const ip_addr_t *ip, u16_t port)
{
    CHECK(pcb && ip == IP_ADDR_ANY && port == 5000);
    return bind_error;
}
struct tcp_pcb *tcp_listen_with_backlog(struct tcp_pcb *pcb, u8_t backlog)
{
    CHECK(pcb && backlog != 0);
    return listen_error ? NULL : pcb;
}
void tcp_accept(struct tcp_pcb *pcb, tcp_accept_fn fn) { CHECK(pcb); accept_fn = fn; }
err_t tcp_connect(struct tcp_pcb *pcb, const ip_addr_t *ip, u16_t port, tcp_connected_fn fn)
{
    CHECK(pcb && port == 5000 && ip4_addr1(ip) == 192 && ip4_addr2(ip) == 168 &&
          ip4_addr3(ip) == 77 && ip4_addr4(ip) == 2);
    ++connects;
    outbound = pcb;
    connected_fn = fn;
    return connect_error;
}
void tcp_arg(struct tcp_pcb *pcb, void *arg) { pcb->callback_arg = arg; }
void tcp_recv(struct tcp_pcb *pcb, tcp_recv_fn fn) { pcb->recv = fn; }
void tcp_err(struct tcp_pcb *pcb, tcp_err_fn fn) { pcb->errf = fn; }
void tcp_recved(struct tcp_pcb *pcb, u16_t len) { CHECK(pcb); recved += len; }
u8_t pbuf_free(struct pbuf *p) { CHECK(p); ++frees; return 1; }
err_t tcp_write(struct tcp_pcb *pcb, const void *p, u16_t n, u8_t flags)
{
    CHECK(pcb && flags == TCP_WRITE_FLAG_COPY && n == 6 && written + n <= sizeof wire);
    if (write_error) return write_error;
    ++writes;
    memcpy(wire + written, p, n);
    written += n;
    return ERR_OK;
}
err_t tcp_output(struct tcp_pcb *pcb) { CHECK(pcb); ++outputs; return output_error; }
err_t tcp_close(struct tcp_pcb *pcb)
{
    CHECK(pcb && !pcb->callback_arg && !pcb->recv && !pcb->errf);
    ++closes;
    return close_error;
}
void tcp_abort(struct tcp_pcb *pcb)
{
    CHECK(pcb && !pcb->callback_arg && !pcb->recv && !pcb->errf);
    ++aborts;
}

static struct pbuf packet(void *bytes, u16_t len, struct pbuf *next)
{
    return (struct pbuf){.payload = bytes, .len = len, .next = next,
                         .tot_len = (u16_t)(len + (next ? next->tot_len : 0))};
}
static err_t receive(struct tcp_pcb *pcb, struct pbuf *p)
{
    CHECK(pcb->recv);
    return pcb->recv(pcb->callback_arg, pcb, p, ERR_OK);
}
static void accept_inbound(void)
{
    server_update(true);
    CHECK(accept_fn);
    CHECK(accept_fn(NULL, &inbound, ERR_OK) == ERR_OK);
}
static void sample(bool link, bool held, uint32_t delta)
{
    now += delta;
    client_update(link, held);
}
static void press(bool link)
{
    sample(link, false, 0);
    sample(link, false, 50);
    sample(link, true, 0);
    sample(link, true, 50);
}
static void connected(void)
{
    CHECK(outbound && connected_fn);
    CHECK(connected_fn(outbound->callback_arg, outbound, ERR_OK) == ERR_OK);
    sample(true, true, 0);
}
static void exchange(void)
{
    uint8_t request[] = {0x54, 1, 0, 0, 0, 1};
    uint8_t reply[] = {0x54, 0x81, 0, 0, 0, 1};
    now = UINT32_MAX - 200U; /* The LED timer crosses the tick wrap. */
    client_init(false);
    press(true);
    CHECK(connects == 1 && client_result == CLIENT_CONNECTING && client_sequence == 1);
    connected();
    CHECK(client_result == CLIENT_WAITING && written == 6 && !memcmp(wire, request, 6));
    accept_inbound();
    struct pbuf req = packet(wire, 6, NULL);
    CHECK(receive(&inbound, &req) == ERR_OK);
    CHECK(!led_on && led_on_writes == 0 && server_accepted == 0);
    now += 10;
    server_update(true);
    CHECK(server_accepted == 1 && server_rejected == 0 && written == 12);
    CHECK(!memcmp(wire + 6, reply, 6));
    CHECK(led_on);
    struct pbuf res = packet(wire + 6, 6, NULL);
    CHECK(receive(outbound, &res) == ERR_OK);
    sample(true, true, 0);
    CHECK(client_result == CLIENT_ACCEPTED && closes == 1 && aborts == 0);
    CHECK(receive(&inbound, NULL) == ERR_OK);
    server_update(true);
    CHECK(closes == 2 && frees == 2 && recved == 12);
    now += 199;
    server_update(false);
    CHECK(led_on);
    ++now;
    server_update(false);
    CHECK(!led_on && server_accepted == 1 && server_rejected == 0 && written == 12);
}
static void stream(void)
{
    uint8_t request[] = {0x54, 1, 0xa0, 0xb0, 0xff, 9, 0x54, 1, 1, 2, 3, 4};
    uint8_t reply[] = {0x54, 0x81, 0xa0, 0xb0, 0xff, 9, 0x54, 0x81, 1, 2, 3, 4};
    accept_inbound();
    struct pbuf first = packet(request, 3, NULL);
    CHECK(receive(&inbound, &first) == ERR_OK);
    server_update(true);
    CHECK(written == 0 && server_accepted == 0 && recved == 3 && frees == 1);
    CHECK(!led_on && led_on_writes == 0);
    struct pbuf tail = packet(request + 5, 7, NULL);
    struct pbuf head = packet(request + 3, 2, &tail);
    CHECK(receive(&inbound, &head) == ERR_OK);
    server_update(true);
    CHECK(written == 12 && !memcmp(wire, reply, 12));
    CHECK(server_accepted == 2 && server_rejected == 0 && recved == 12 && frees == 2);
    CHECK(led_on);
    now += 150;
    struct pbuf repeat = packet(request + 6, 6, NULL);
    CHECK(receive(&inbound, &repeat) == ERR_OK);
    server_update(true);
    CHECK(led_on && server_accepted == 3 && server_rejected == 0);
    CHECK(written == 18 && !memcmp(wire + 12, reply + 6, 6));
    now += 50;
    server_update(true);
    CHECK(led_on); /* The original 200 ms deadline has passed. */
    now += 149;
    server_update(true);
    CHECK(led_on);
    now += 2;
    server_update(true);
    CHECK(!led_on && server_accepted == 3 && server_rejected == 0 && written == 18);
    client_init(false);
    press(true);
    connected();
    uint8_t answer[] = {0x54, 0x81, 0, 0, 0, 1};
    struct pbuf one = packet(answer, 1, NULL), rest = packet(answer + 1, 5, NULL);
    CHECK(receive(outbound, &one) == ERR_OK);
    sample(true, true, 0);
    CHECK(client_result == CLIENT_WAITING && closes == 0);
    CHECK(receive(outbound, &rest) == ERR_OK);
    sample(true, true, 0);
    CHECK(client_result == CLIENT_ACCEPTED && recved == 24 && frees == 5);
}
static void malformed(void)
{
    uint8_t bytes[] = {0x53, 1, 1, 2, 3, 4, 0x54, 0x81, 0x12, 0x34, 0, 5};
    uint8_t expected[] = {0x54, 0x82, 1, 2, 3, 4, 0x54, 0x82, 0x12, 0x34, 0, 5};
    accept_inbound();
    struct pbuf invalid = packet(bytes, 12, NULL);
    CHECK(receive(&inbound, &invalid) == ERR_OK);
    server_update(true);
    CHECK(server_accepted == 0 && server_rejected == 2 && written == 12);
    CHECK(!memcmp(wire, expected, 12) && recved == 12 && frees == 1);
    CHECK(!led_on && led_on_writes == 0);
    struct pbuf fragment = packet(bytes, 2, NULL);
    CHECK(receive(&inbound, &fragment) == ERR_OK);
    CHECK(receive(&inbound, NULL) == ERR_OK);
    server_update(true);
    CHECK(written == 12 && server_accepted == 0 && server_rejected == 2 && closes == 1);
    CHECK(!led_on && led_on_writes == 0);
    client_init(false);
    press(true);
    connected();
    uint8_t error_reply[] = {0x54, 0x82, 0, 0, 0, 1};
    struct pbuf rejected = packet(error_reply, 6, NULL);
    CHECK(receive(outbound, &rejected) == ERR_OK);
    sample(true, true, 0);
    CHECK(client_result == CLIENT_REJECTED && recved == 20 && frees == 3);
}
static void sequence(void)
{
    client_init(false);
    press(true);
    connected();
    uint8_t wrong[] = {0x54, 0x81, 0, 0, 0, 2};
    struct pbuf res = packet(wrong, 6, NULL);
    CHECK(receive(outbound, &res) == ERR_ABRT);
    CHECK(client_result == CLIENT_PROTOCOL_ERROR && aborts == 1 && closes == 0 && frees == 1);
    CHECK(client_sequence == 1 && connects == 1 && written == 6);
}
static void debounce(void)
{
    client_init(true);
    sample(true, true, 200);
    CHECK(connects == 0);
    sample(true, false, 0);
    sample(true, false, 50);
    sample(true, true, 0);
    sample(true, false, 20);
    sample(true, true, 10);
    sample(true, true, 49);
    CHECK(connects == 0 && client_sequence == 0 && client_result == CLIENT_IDLE);
    sample(true, true, 1);
    sample(true, true, 1500);
    CHECK(connects == 1 && client_sequence == 1);
    CHECK(client_result == CLIENT_CONNECTING && !written && !frees);
}
static void reconnect(void)
{
    client_init(false);
    press(false);
    CHECK(client_result == CLIENT_NO_LINK && connects == 0 && client_sequence == 0);
    sample(true, true, 500);
    CHECK(connects == 0);
    connect_error = ERR_RTE;
    press(true);
    CHECK(client_result == CLIENT_TCP_ERROR && connects == 1 && aborts == 1);
    connect_error = ERR_OK;
    press(true);
    connected();
    accept_inbound();
    uint8_t req[] = {0x54, 1, 0, 0, 0, 1};
    struct pbuf retained = packet(req, 6, NULL);
    CHECK(receive(&inbound, &retained) == ERR_OK);
    server_update(false);
    sample(false, true, 0);
    CHECK(client_result == CLIENT_NO_LINK && aborts == 3 && frees == 1);
    CHECK(server_accepted == 0 && server_rejected == 0 && recved == 0);
    CHECK(!led_on && led_on_writes == 0);
    sample(true, true, 500);
    CHECK(connects == 2);
    press(true);
    accept_inbound();
    connected();
    CHECK(client_result == CLIENT_WAITING && connects == 3 && client_sequence == 3 && written == 12);
}
static void timeout(void)
{
    now = UINT32_MAX - 155;
    client_init(false);
    press(true);
    sample(true, true, 2999);
    CHECK(client_result == CLIENT_CONNECTING && !aborts);
    sample(true, true, 1);
    CHECK(client_result == CLIENT_TIMEOUT && aborts == 1 && !written);
    press(true);
    connected();
    sample(true, true, 1999);
    CHECK(client_result == CLIENT_WAITING && aborts == 1);
    sample(true, true, 1);
    CHECK(client_result == CLIENT_TIMEOUT && aborts == 2 && connects == 2 && written == 6);
    accept_inbound();
    now += 4999;
    server_update(true);
    CHECK(aborts == 2);
    ++now;
    server_update(true);
    CHECK(aborts == 3 && !inbound.recv && server_accepted == 0 && server_rejected == 0);
}
static void send_backpressure(void)
{
    accept_inbound();
    uint8_t data[] = {0x54, 1, 0, 0, 0, 1, 0x54, 1, 0, 0, 0, 2};
    struct pbuf input = packet(data, 12, NULL), refused = packet(data, 6, NULL);
    CHECK(receive(&inbound, &input) == ERR_OK);
    write_error = ERR_MEM;
    server_update(true);
    CHECK(receive(&inbound, &refused) == ERR_MEM);
    CHECK(writes == 0 && frees == 0 && recved == 6 && server_accepted == 1);
    write_error = ERR_OK;
    output_error = ERR_MEM;
    server_update(true);
    CHECK(written == 6 && recved == 6 && frees == 0);
    output_error = ERR_OK;
    server_update(true);
    CHECK(written == 12 && writes == 2 && outputs == 3 && frees == 1 && recved == 12);
    CHECK(wire[5] == 1 && wire[11] == 2 && server_accepted == 2);
    client_init(false);
    press(true);
    write_error = ERR_MEM;
    connected();
    CHECK(written == 12 && client_result == CLIENT_WAITING);
    write_error = ERR_OK;
    output_error = ERR_MEM;
    sample(true, true, 0);
    CHECK(written == 18 && writes == 3);
    output_error = ERR_OK;
    sample(true, true, 0);
    CHECK(written == 18 && writes == 3 && outputs == 5 && aborts == 0);
}
static void close_backpressure(void)
{
    accept_inbound();
    uint8_t data[] = {0x54, 1, 0, 0, 0, 1};
    struct pbuf input = packet(data, 6, NULL);
    CHECK(receive(&inbound, &input) == ERR_OK);
    CHECK(receive(&inbound, NULL) == ERR_OK);
    write_error = ERR_MEM;
    server_update(true);
    CHECK(!closes && inbound.recv && written == 0);
    write_error = ERR_OK;
    close_error = ERR_MEM;
    server_update(true);
    CHECK(closes == 1 && inbound.recv && inbound.errf && written == 6 && frees == 1);
    CHECK(accept_fn(NULL, &other, ERR_OK) == ERR_MEM && !other.recv);
    close_error = ERR_OK;
    server_update(true);
    CHECK(closes == 2 && !inbound.recv && !inbound.errf && !inbound.callback_arg);
    CHECK(accept_fn(NULL, &other, ERR_OK) == ERR_OK && other.recv && written == 6);
    client_init(false);
    press(true);
    connected();
    uint8_t accepted[] = {0x54, 0x81, 0, 0, 0, 1};
    struct pbuf reply = packet(accepted, 6, NULL);
    CHECK(receive(outbound, &reply) == ERR_OK);
    close_error = ERR_MEM;
    sample(true, true, 0);
    CHECK(closes == 3 && outbound->recv && client_result == CLIENT_ACCEPTED);
    sample(true, true, 2000);
    CHECK(!outbound->recv && client_result == CLIENT_ACCEPTED && aborts == 1);
}
static void lifecycle(void)
{
    bind_error = ERR_USE;
    server_update(true);
    CHECK(allocations == 1 && closes == 1 && !accept_fn);
    bind_error = ERR_OK;
    listen_error = true;
    now += 1000;
    server_update(true);
    CHECK(allocations == 2 && closes == 2 && !accept_fn);
    listen_error = false;
    now += 1000;
    accept_inbound();
    uint8_t data[] = {0x54, 1, 0, 0, 0, 1};
    struct pbuf pending = packet(data, 6, NULL);
    CHECK(receive(&inbound, &pending) == ERR_OK);
    tcp_recv_fn old_recv = inbound.recv;
    void *old_arg = inbound.callback_arg;
    inbound.errf(old_arg, ERR_RST); /* lwIP already owns/frees this PCB. */
    CHECK(frees == 1 && closes == 2 && aborts == 0);
    CHECK(accept_fn(NULL, &other, ERR_OK) == ERR_OK);
    CHECK(old_recv(old_arg, &inbound, NULL, ERR_OK) == ERR_OK);
    server_update(true);
    CHECK(closes == 2 && other.recv && !server_accepted);
    client_init(false);
    no_memory = true;
    press(true);
    CHECK(client_result == CLIENT_TCP_ERROR && connects == 0);
    no_memory = false;
    press(true);
    outbound->errf(outbound->callback_arg, ERR_RST);
    CHECK(client_result == CLIENT_TCP_ERROR && aborts == 0);
    press(true);
    CHECK(connects == 2 && client_result == CLIENT_CONNECTING);
    CHECK(connected_fn(outbound->callback_arg, outbound, ERR_RST) == ERR_ABRT);
    CHECK(client_result == CLIENT_TCP_ERROR && aborts == 1);
}

static void check_can(unsigned queued, unsigned ok, unsigned failed, unsigned dropped, unsigned commanded)
{
    CHECK(server_can_queued == queued && server_can_ok == ok && server_can_failed == failed);
    CHECK(server_can_dropped == dropped && server_can_led_on == commanded);
}

static void check_finish(unsigned count, uint32_t mailbox, bool aborted)
{
    CHECK(can_finishes == count);
    CHECK(can_finished[count - 1].mailbox == mailbox && can_finished[count - 1].aborted == aborted);
}

static void can_request(uint8_t type, uint8_t sequence, uint8_t reply)
{
    uint8_t bytes[] = {0x54, type, 0, 0, 0, sequence};
    const uint8_t expected[] = {0x54, reply, 0, 0, 0, sequence};
    unsigned before = written, accepted = server_accepted, rejected = server_rejected;
    unsigned write_count = writes, output_count = outputs;
    struct pbuf req = packet(bytes, sizeof bytes, NULL);
    CHECK(receive(&inbound, &req) == ERR_OK);
    server_update(true);
    CHECK(written == before + sizeof expected && !memcmp(wire + before, expected, sizeof expected));
    CHECK(writes == write_count + 1U && outputs == output_count + 1U);
    CHECK(server_accepted == accepted + (reply == 0x81) && server_rejected == rejected + (reply == 0x82));
}

static void can(void)
{
    now = UINT32_MAX - 49U;
    accept_inbound();
    check_can(0, 0, 0, 0, 0);
    fake_can_mailbox = 2U;
    can_request(0x01, 1, 0x81);
    CHECK(can_submits == 1 && can_values[0] == 0x01 && can_finishes == 0);
    CHECK(led_on && led_on_writes == 1);
    check_can(1, 0, 0, 0, 0);

    /* Mailbox 1 has TXOK only; mailbox 0's complete result is irrelevant. */
    fake_can_tsr = 0x00000203U;
    server_update(true);
    CHECK(can_submits == 1 && can_finishes == 0);
    check_can(1, 0, 0, 0, 0);
    fake_can_tsr = 0x00000300U;
    server_update(true);
    check_finish(1, 2U, false);
    check_can(1, 1, 0, 0, 1);

    fake_can_mailbox = 4U;
    can_request(0x01, 2, 0x81);
    CHECK(can_submits == 2 && can_values[1] == 0x00);
    check_can(2, 1, 0, 0, 1);
    fake_can_tsr = 0x00010002U; /* Mailbox 2 completed without its own TXOK. */
    server_update(true);
    check_finish(2, 4U, false);
    check_can(2, 1, 1, 0, 1);

    can_request(0x81, 3, 0x82);
    CHECK(can_submits == 2 && can_finishes == 2 && led_on_writes == 2);
    check_can(2, 1, 1, 0, 1);

    fake_can_mailbox = 1U;
    can_request(0x01, 4, 0x81);
    CHECK(can_submits == 3 && can_values[2] == 0x00); /* Retry the uncommitted value. */
    for (uint8_t seq = 5; seq <= 9; ++seq) {
        can_request(0x01, seq, 0x81);
        CHECK(can_submits == 3 && can_finishes == 2);
        check_can(3, 1, 1, seq == 9, 1);
    }
    CHECK(receive(&inbound, NULL) == ERR_OK);
    server_update(true);
    CHECK(closes == 1 && !inbound.recv);
    now += 99U;
    server_update(false);
    CHECK(can_submits == 3 && can_finishes == 2);
    check_can(3, 1, 1, 1, 1);
    ++now;
    fake_can_mailbox = 2U;
    server_update(false);
    check_finish(3, 1U, true);
    CHECK(can_submits == 4 && can_values[3] == 0x00);
    check_can(4, 1, 2, 1, 1);

    /* Drain exactly four retained requests with no TCP connection or link. */
    for (unsigned i = 0; i < 4U; ++i) {
        fake_can_tsr = 0x00000300U;
        server_update(false);
        check_finish(4U + i, 2U, false);
        CHECK(can_submits == (i == 3U ? 7U : 5U + i));
        CHECK(can_values[3U + i] == (i & 1U));
        check_can(can_submits, 2U + i, 2, 1, i & 1U);
    }
    CHECK(written == 54 && server_accepted == 8 && server_rejected == 1);

    accept_inbound();
    can_submit_error = true;
    can_request(0x01, 10, 0x81);
    CHECK(can_submits == 8 && can_values[7] == 0x00 && can_finishes == 7);
    check_can(7, 5, 3, 1, 1);
    server_update(true);
    CHECK(can_submits == 8 && can_finishes == 7 && written == 60);
    CHECK(server_accepted == 9 && server_rejected == 1);
    check_can(7, 5, 3, 1, 1);
}

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*run)(void); } tests[] = {
        {"exchange", exchange}, {"stream", stream}, {"malformed", malformed},
        {"sequence", sequence}, {"debounce", debounce}, {"reconnect", reconnect},
        {"timeout", timeout}, {"send", send_backpressure}, {"close", close_backpressure},
        {"lifecycle", lifecycle}, {"can", can}
    };
    CHECK(argc == 2);
    for (unsigned i = 0; i < sizeof tests / sizeof *tests; ++i) {
        if (!strcmp(tests[i].name, argv[1])) {
            tests[i].run();
            printf("PASS %s\n", argv[1]);
            return 0;
        }
    }
    return 2;
}
