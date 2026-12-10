/* Real client + lwIP + Ethernet copies; only the peripheral/wire peer is modeled. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "lwip/init.h"
#include "lwip/netif.h"
#include "netif/ethernet.h"
#include "../../common/app.h"
#include "../../placa-servidor/led.h"
#include "../../placa-servidor/can_led.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static void *copy_driver(void *dst, const void *src, size_t size);
#if defined(__APPLE__)
#define section(name) section("__DATA,__eth_dma")
#endif
/* macOS fortifies memcpy with a macro; intercept only the included driver. */
#undef memcpy
#define memcpy copy_driver
#include "../../common/ethernetif.c"
#undef memcpy
#if defined(__APPLE__)
#undef section
#endif

static_assert(MEM_ALIGNMENT >= _Alignof(struct pbuf), "Host pbuf pointers require native alignment");

TestETH test_eth;
TestRCC test_rcc;
static uint32_t tick;
static uint8_t frames[32][MAX_FRAME], incoming[MAX_FRAME], copied[MAX_FRAME];
static unsigned sizes[32], frame_count, incoming_size, copy_size, copy_parts;
static unsigned data_copy_parts;
static bool server_role;
static const uint8_t client_mac[6] = {2, 0, 0, 0, 0x77, 1};
static const uint8_t server_mac[6] = {2, 0, 0, 0, 0x77, 2};
static const uint8_t request_bytes[6] = {0x54, 1, 0, 0, 0, 0x11};

static void *copy_driver(void *dst, const void *src, size_t size)
{
    uintptr_t offset = (uintptr_t)dst - (uintptr_t)&tx_buf[0][0];
    if (offset < sizeof tx_buf[0]) {
        if (!offset) copy_size = copy_parts = 0;
        CHECK(offset == copy_size && copy_size + size <= sizeof copied);
        memcpy(copied + copy_size, src, size);
        copy_size += (unsigned)size;
        ++copy_parts;
    }
    return memcpy(dst, src, size);
}

uint32_t HAL_GetTick(void) { return tick; }
u32_t sys_now(void) { return tick; }
void board_led_set(bool on) { (void)on; }
bool board_can_submit(uint8_t value, uint32_t *mailbox)
{ (void)value; (void)mailbox; return false; }
uint32_t board_can_tsr(void) { return 0; }
void board_can_finish(uint32_t mailbox, bool abort_requested)
{ (void)mailbox; (void)abort_requested; }
void HAL_GPIO_Init(int port, GPIO_InitTypeDef *pins) { (void)port; (void)pins; }
int HAL_ETH_Init(ETH_HandleTypeDef *h) { CHECK(h->Instance == ETH); return HAL_OK; }
int HAL_ETH_DMATxDescListInit(ETH_HandleTypeDef *h, ETH_DMADescTypeDef *d, uint8_t *b, unsigned n)
{
    CHECK(n == ETH_TXBUFNB);
    h->TxDesc = d;
    d->Buffer1Addr = (uintptr_t)b;
    return HAL_OK;
}
int HAL_ETH_DMARxDescListInit(ETH_HandleTypeDef *h, ETH_DMADescTypeDef *d, uint8_t *b, unsigned n)
{
    CHECK(n == ETH_RXBUFNB);
    h->RxFrameInfos.FSRxDesc = d;
    d->Buffer1Addr = (uintptr_t)b;
    d->Buffer2NextDescAddr = (uintptr_t)d;
    d->Status = ETH_DMARXDESC_OWN;
    return HAL_OK;
}
int HAL_ETH_TransmitFrame(ETH_HandleTypeDef *h, uint32_t size)
{
    CHECK(frame_count < 32U && size <= MAX_FRAME && size == copy_size);
    memcpy(frames[frame_count], (void *)h->TxDesc->Buffer1Addr, size);
    CHECK(memcmp(frames[frame_count], copied, size) == 0);
    sizes[frame_count++] = size;
    if (size == 60U && memcmp(copied + 54, request_bytes, 6) == 0)
        data_copy_parts = copy_parts;
    return HAL_OK;
}
int HAL_ETH_GetReceivedFrame(ETH_HandleTypeDef *h)
{
    if (!incoming_size) return HAL_ERROR;
    ETH_DMADescTypeDef *d = h->RxFrameInfos.FSRxDesc;
    CHECK(d->Status & ETH_DMARXDESC_OWN);
    memcpy((void *)d->Buffer1Addr, incoming, incoming_size);
    d->Status = 0;
    h->RxFrameInfos.buffer = d->Buffer1Addr;
    h->RxFrameInfos.length = incoming_size;
    h->RxFrameInfos.SegCount = 1U;
    incoming_size = 0;
    return HAL_OK;
}
int HAL_ETH_ReadPHYRegister(ETH_HandleTypeDef *h, uint16_t address, uint32_t *value)
{ (void)h; CHECK(address == PHY_BSR || address == PHY_SR); *value = address == PHY_BSR ? 0x24U : 0x10U; return HAL_OK; }
int HAL_ETH_WritePHYRegister(ETH_HandleTypeDef *h, uint16_t address, uint32_t value)
{ (void)h; CHECK(address == PHY_BCR && value == 0x1200U); return HAL_OK; }
int HAL_ETH_ConfigMAC(ETH_HandleTypeDef *h, void *config)
{ (void)h; CHECK(config == NULL); return HAL_OK; }
int HAL_ETH_Start(ETH_HandleTypeDef *h) { (void)h; return HAL_OK; }
int HAL_ETH_Stop(ETH_HandleTypeDef *h) { (void)h; return HAL_OK; }

static uint16_t get16(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }
static uint32_t get32(const uint8_t *p)
{ return ((uint32_t)get16(p) << 16) | get16(p + 2); }
static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static void put32(uint8_t *p, uint32_t v) { put16(p, (uint16_t)(v >> 16)); put16(p + 2, (uint16_t)v); }
/* Independent byte-based checksum oracle, not lwIP's checksum implementation. */
static uint32_t sum_bytes(const uint8_t *p, unsigned n)
{
    uint32_t sum = 0;
    for (unsigned i = 0; i < n; i += 2)
        sum += ((uint32_t)p[i] << 8) | (i + 1U < n ? p[i + 1] : 0U);
    return sum;
}
static uint16_t finish_sum(uint32_t sum)
{
    while (sum >> 16) sum = (sum & 0xffffU) + (sum >> 16);
    return (uint16_t)~sum;
}
static uint16_t tcp_sum(const uint8_t *ip)
{
    unsigned ip_header = (ip[0] & 15U) * 4U, size = get16(ip + 2) - ip_header;
    return finish_sum(sum_bytes(ip + 12, 8) + 6U + size + sum_bytes(ip + ip_header, size));
}
static uint8_t *tcp_frame(unsigned i)
{
    CHECK(i < frame_count && sizes[i] >= 54U);
    uint8_t *f = frames[i], *ip = f + 14;
    CHECK(memcmp(f, server_role ? client_mac : server_mac, 6) == 0);
    CHECK(memcmp(f + 6, server_role ? server_mac : client_mac, 6) == 0);
    CHECK(get16(f + 12) == 0x0800U && ip[0] == 0x45U && ip[9] == 6U);
    uint8_t addresses[8] = {192,168,77,server_role ? 2 : 1,192,168,77,server_role ? 1 : 2};
    CHECK(memcmp(ip + 12, addresses, 8) == 0);
    CHECK(get16(ip + 2) + 14U == sizes[i]);
    CHECK(finish_sum(sum_bytes(ip, 20)) == 0 && tcp_sum(ip) == 0);
    CHECK(get16(f + (server_role ? 34 : 36)) == APP_PORT);
    return f + 34;
}
static void inject(struct netif *n, unsigned size)
{
    CHECK(size <= MAX_FRAME && !incoming_size);
    incoming_size = size;
    ethernetif_input(n);
    CHECK(!incoming_size && (eth.RxFrameInfos.FSRxDesc->Status & ETH_DMARXDESC_OWN));
}
static void arp_reply(struct netif *n)
{
    memset(incoming, 0, sizeof incoming);
    const uint8_t *local = server_role ? server_mac : client_mac;
    const uint8_t *remote = server_role ? client_mac : server_mac;
    memcpy(incoming, local, 6); memcpy(incoming + 6, remote, 6);
    put16(incoming + 12, 0x0806); put16(incoming + 14, 1); put16(incoming + 16, 0x0800);
    incoming[18] = 6; incoming[19] = 4; put16(incoming + 20, 2);
    memcpy(incoming + 22, remote, 6); memcpy(incoming + 28, (uint8_t[]){192,168,77,server_role ? 1 : 2}, 4);
    memcpy(incoming + 32, local, 6); memcpy(incoming + 38, (uint8_t[]){192,168,77,server_role ? 2 : 1}, 4);
    inject(n, 42);
}
static void peer_tcp(struct netif *n, uint16_t port, uint32_t seq, uint32_t ack,
                     uint8_t flags, const uint8_t *payload, unsigned size, bool corrupt)
{
    CHECK(size <= 6U);
    memset(incoming, 0, sizeof incoming);
    memcpy(incoming, server_role ? server_mac : client_mac, 6);
    memcpy(incoming + 6, server_role ? client_mac : server_mac, 6);
    put16(incoming + 12, 0x0800);
    uint8_t *ip = incoming + 14, *tcp = incoming + 34;
    ip[0] = 0x45; put16(ip + 2, (uint16_t)(40U + size)); ip[8] = 64; ip[9] = 6;
    memcpy(ip + 12, (uint8_t[]){192,168,77,server_role ? 1 : 2,192,168,77,server_role ? 2 : 1}, 8);
    put16(ip + 10, finish_sum(sum_bytes(ip, 20)));
    put16(tcp, server_role ? port : APP_PORT); put16(tcp + 2, server_role ? APP_PORT : port);
    put32(tcp + 4, seq); put32(tcp + 8, ack);
    tcp[12] = 0x50; tcp[13] = flags; put16(tcp + 14, 2048);
    if (size) memcpy(tcp + 20, payload, size);
    put16(tcp + 16, tcp_sum(ip));
    if (corrupt) {
        CHECK(size == 6U);
        memset(tcp + 20, 0, size); /* Historical symptom: zero bytes, stale TCP checksum. */
        CHECK(tcp_sum(ip) != 0U);
    }
    inject(n, 54U + size);
}

static void setup(struct netif *n, bool is_server)
{
    static uint8_t role;
    server_role = is_server;
    role = is_server ? 2 : 1;
    ip4_addr_t ip, mask, gateway;
    IP4_ADDR(&ip, 192,168,77,role); IP4_ADDR(&mask, 255,255,255,0); IP4_ADDR(&gateway, 0,0,0,0);
    lwip_init();
    CHECK(netif_add(n, &ip, &mask, &gateway, &role, ethernetif_init, ethernet_input) == n);
    netif_set_default(n);
    tick = PHY_POLL_MS;
    ethernetif_poll_link(n);
    CHECK(netif_is_up(n) && netif_is_link_up(n));
    frame_count = 0; /* Ignore the permitted gratuitous ARP during interface setup. */
}

static int client_case(void)
{
    struct netif n = {0};
    setup(&n, false);
    client_init(false);
    client_sequence = 16U; /* Reproduce the historical six-byte sequence 17. */
    client_update(true, true);
    tick += APP_DEBOUNCE_MS;
    client_update(true, true);
    CHECK(client_sequence == 17U && client_result == CLIENT_CONNECTING && frame_count == 1U);
    CHECK(sizes[0] == 42U && get16(frames[0] + 12) == 0x0806U);
    CHECK(get16(frames[0] + 20) == 1U && memcmp(frames[0] + 38, (uint8_t[]){192,168,77,2}, 4) == 0);
    arp_reply(&n);
    CHECK(frame_count == 2U);
    uint8_t *syn = tcp_frame(1);
    CHECK((syn[13] & 0x12U) == 2U);
    uint16_t port = get16(syn);
    uint32_t seq = get32(syn + 4) + 1U;
    peer_tcp(&n, port, 9000U, seq, 0x12, NULL, 0, false);
    CHECK(client_result == CLIENT_WAITING && frame_count == 3U);
    uint8_t *ack = tcp_frame(2);
    CHECK(ack[13] == 0x10U && get32(ack + 8) == 9001U);
    client_update(true, true);
    CHECK(frame_count == 4U && sizes[3] == 60U);
    uint8_t *data = tcp_frame(3);
    CHECK(data[12] == 0x50U && (data[13] & 0x18U) == 0x18U);
    CHECK(get16(frames[3] + 16) == 46U && get32(data + 4) == seq);
    CHECK(memcmp(data + 20, request_bytes, 6) == 0 && data_copy_parts >= 1U);
    puts("PASS real lwIP: ARP, TCP handshake, TX bytes 54 01 00 00 00 11 and IP/TCP checksums");
    const uint8_t accepted[6] = {0x54, 0x81, 0, 0, 0, 0x11};
    unsigned before = frame_count;
    peer_tcp(&n, port, 9001U, seq + 6U, 0x18, accepted, 6, true);
    CHECK(client_result == CLIENT_WAITING && client_sequence == 17U && frame_count == before);
    peer_tcp(&n, port, 9001U, seq + 6U, 0x18, accepted, 6, false);
    CHECK(client_result == CLIENT_ACCEPTED && client_sequence == 17U);
    puts("PASS real lwIP: zeroed payload/stale checksum rejected; matching ACCEPTED received via RX copy");
    /* COPY may yield one contiguous TCP pbuf: separately exercise a real chain. */
    struct pbuf *head = pbuf_alloc(PBUF_RAW, 54, PBUF_RAM);
    struct pbuf *tail = pbuf_alloc(PBUF_RAW, 6, PBUF_RAM);
    CHECK(head && tail);
    CHECK(pbuf_take(head, frames[3], 54) == ERR_OK && pbuf_take(tail, request_bytes, 6) == ERR_OK);
    pbuf_cat(head, tail);
    before = frame_count;
    CHECK(n.linkoutput(&n, head) == ERR_OK && frame_count == before + 1U);
    CHECK(copy_parts == 2U && sizes[before] == 60U && memcmp(frames[before], frames[3], 60) == 0);
    CHECK(pbuf_free(head) == 2U);
    puts("PASS real driver: two-pbuf chain copied byte-for-byte to modeled DMA buffer");
    return 0;
}

static int server_case(void)
{
    struct netif n = {0};
    setup(&n, true);
    server_update(true);
    arp_reply(&n);
    unsigned before = frame_count;
    peer_tcp(&n, 40000, 5000, 0, 2, NULL, 0, false);
    CHECK(frame_count == before + 1U);
    uint8_t *syn_ack = tcp_frame(before);
    CHECK(syn_ack[13] == 0x12U && get32(syn_ack + 8) == 5001U);
    uint32_t seq = get32(syn_ack + 4) + 1U;
    peer_tcp(&n, 40000, 5001, seq, 0x10, NULL, 0, false);
    before = frame_count;
    peer_tcp(&n, 40000, 5001, seq, 0x18, request_bytes, 6, true);
    server_update(true);
    CHECK(server_accepted == 0U && server_rejected == 0U && frame_count == before);
    peer_tcp(&n, 40000, 5001, seq, 0x18, request_bytes, 6, false);
    server_update(true);
    CHECK(server_accepted == 1U && server_rejected == 0U && frame_count > before);
    unsigned response = frame_count;
    for (unsigned i = before; i < frame_count; ++i) {
        uint8_t *tcp = tcp_frame(i);
        if (sizes[i] == 60U) {
            CHECK(get32(tcp + 4) == seq && get32(tcp + 8) == 5007U);
            CHECK(tcp[12] == 0x50U && (tcp[13] & 0x18U) == 0x18U);
            CHECK(memcmp(tcp + 20, (uint8_t[]){0x54,0x81,0,0,0,0x11}, 6) == 0);
            response = i;
        }
    }
    CHECK(response < frame_count);
    puts("PASS real server/lwIP: zeroed payload/stale checksum leaves counters unchanged; valid request returns 54 81 00 00 00 11");
    return 0;
}

int main(int argc, char **argv)
{
    CHECK(argc == 2);
    if (strcmp(argv[1], "client") == 0) return client_case();
    CHECK(strcmp(argv[1], "server") == 0);
    return server_case();
}
