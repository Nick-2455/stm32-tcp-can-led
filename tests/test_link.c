/* Exercise the public poll entry point from the real driver, with fake hardware. */
#include <assert.h>
#include <stdio.h>
/* Keep section placement in the host model, using Mach-O's segment syntax. */
#ifdef __APPLE__
#define section(name) section("__DATA,__eth_dma")
#endif
#include "../common/ethernetif.c"
#ifdef __APPLE__
#undef section
#endif

TestETH test_eth;
TestRCC test_rcc;
static uint32_t tick, bsr = 0x24U, scsr = 0x10U;
static unsigned reads, fail_at, starts, stops, configs, changes, writes;
static int write_error, config_error, start_error;

void HAL_GPIO_Init(int port, GPIO_InitTypeDef *pins) { (void)port; (void)pins; }
uint32_t HAL_GetTick(void) { return tick; }
int HAL_ETH_Init(ETH_HandleTypeDef *h) { (void)h; return HAL_OK; }
int HAL_ETH_DMATxDescListInit(ETH_HandleTypeDef *h, ETH_DMADescTypeDef *d, uint8_t *b, unsigned n)
{ (void)h; (void)d; (void)b; (void)n; return HAL_OK; }
int HAL_ETH_DMARxDescListInit(ETH_HandleTypeDef *h, ETH_DMADescTypeDef *d, uint8_t *b, unsigned n)
{ (void)h; (void)d; (void)b; (void)n; return HAL_OK; }
/* Model of HAL V1.2.5: publish OWN, then poll only if TBUS is already set.
 * late_suspend models the DMA suspending right after that check, which is the
 * hardware state captured in issue #1 (OWN=1, DMASR.TPS=6, TBUS=1). */
static int late_suspend;
int HAL_ETH_TransmitFrame(ETH_HandleTypeDef *h, uint32_t n)
{
    (void)n;
    h->TxDesc->Status |= ETH_DMATXDESC_OWN;
    if (test_eth.DMASR & ETH_DMASR_TBUS) { test_eth.DMASR = 0U; test_eth.DMATPDR = 0U; }
    if (late_suspend) test_eth.DMASR |= ETH_DMASR_TBUS;
    return HAL_OK;
}
int HAL_ETH_GetReceivedFrame(ETH_HandleTypeDef *h) { (void)h; return HAL_ERROR; }
int HAL_ETH_ReadPHYRegister(ETH_HandleTypeDef *h, uint16_t address, uint32_t *value)
{
    (void)h;
    ++reads;
    if (reads == fail_at) return HAL_ERROR;
    assert(address == (reads <= 2U ? PHY_BSR : PHY_SR));
    *value = reads == 1U ? 0U : (address == PHY_BSR ? bsr : scsr);
    return HAL_OK;
}
int HAL_ETH_WritePHYRegister(ETH_HandleTypeDef *h, uint16_t address, uint32_t value)
{
    (void)h;
    assert(address == PHY_BCR && value == 0x1200U);
    ++writes;
    return write_error;
}
int HAL_ETH_ConfigMAC(ETH_HandleTypeDef *h, void *config)
{ assert(h == &eth && config == NULL); ++configs; return config_error; }
int HAL_ETH_Start(ETH_HandleTypeDef *h)
{ assert(h == &eth); ++starts; return start_error; }
int HAL_ETH_Stop(ETH_HandleTypeDef *h)
{ assert(h == &eth); ++stops; return HAL_OK; }
void netif_set_up(struct netif *n) { n->flags |= NETIF_FLAG_UP; ++changes; }
void netif_set_down(struct netif *n) { n->flags &= ~NETIF_FLAG_UP; ++changes; }
void netif_set_link_up(struct netif *n) { n->flags |= NETIF_FLAG_LINK_UP; ++changes; }
void netif_set_link_down(struct netif *n) { n->flags &= ~NETIF_FLAG_LINK_UP; ++changes; }
struct pbuf *pbuf_alloc(pbuf_layer layer, u16_t length, pbuf_type type)
{ (void)layer; (void)length; (void)type; return NULL; }
u8_t pbuf_free(struct pbuf *p) { (void)p; return 1; }
err_t etharp_output(struct netif *n, struct pbuf *p, const ip4_addr_t *ip)
{ (void)n; (void)p; (void)ip; return ERR_OK; }

static void poll(struct netif *n)
{
    tick += PHY_POLL_MS;
    reads = 0;
    ethernetif_poll_link(n);
}

int main(void)
{
    struct netif n = {0};
    uint8_t role = 1U;
    n.state = &role;
    assert(ethernetif_init(&n) == ERR_OK);
    write_error = HAL_ERROR;
    poll(&n);
    assert(writes == 1U && reads == 0U && starts == 0U && changes == 0U);
    write_error = HAL_OK;
    poll(&n);
    assert(writes == 2U && starts == 1U && configs == 1U && changes == 2U);
    assert(netif_is_up(&n) && netif_is_link_up(&n));
    assert(eth.Init.Speed == ETH_SPEED_100M && eth.Init.DuplexMode == ETH_MODE_FULLDUPLEX);

    /* A failed MDIO read is not evidence that the negotiated link went down. */
    for (fail_at = 1U; fail_at <= 3U; ++fail_at) {
        unsigned old_starts = starts, old_configs = configs, old_changes = changes;
        unsigned old_mode = link_mode;
        uint8_t old_flags = n.flags;
        poll(&n);
        assert(reads == fail_at);
        if (stops != 0U || starts != old_starts || configs != old_configs ||
            changes != old_changes || n.flags != old_flags || link_mode != old_mode) {
            fprintf(stderr, "FAIL MDIO read %u changed a live link (stops=%u)\n", fail_at, stops);
            return 1;
        }
        unsigned old_reads = reads;
        ethernetif_poll_link(&n);
        assert(reads == old_reads); /* Preserve the scheduled poll interval. */
    }
    fail_at = 0U;
    poll(&n);
    assert(stops == 0U && starts == 1U && changes == 2U);

    /* TX handoff: the DMA must be woken even when it suspends after HAL's TBUS check. */
    static uint8_t frame[60], dma_buf[ETH_TX_BUF_SIZE];
    ETH_DMADescTypeDef tx = { .Buffer1Addr = (uintptr_t)dma_buf };
    tx.Buffer2NextDescAddr = (uintptr_t)&tx;
    struct pbuf p = { .payload = frame, .len = sizeof frame, .tot_len = sizeof frame };
    frame[54] = 0x54U;
    for (late_suspend = 0; late_suspend <= 1; ++late_suspend) {
        eth.TxDesc = &tx;
        tx.Status = 0U;
        test_eth.DMASR = 0U;
        test_eth.DMATPDR = 0xFFFFFFFFU;
        assert(output(&n, &p) == ERR_OK);
        assert(tx.Status & ETH_DMATXDESC_OWN);
        assert(dma_buf[54] == 0x54U);
        if (test_eth.DMATPDR != 0U) {
            fprintf(stderr, "FAIL TX late_suspend=%d: OWN frame left without poll demand\n",
                    late_suspend);
            return 1;
        }
    }
    /* A descriptor still owned by the DMA is not overwritten, but the DMA is woken. */
    late_suspend = 0;
    frame[54] = 0x99U;
    test_eth.DMATPDR = 0xFFFFFFFFU;
    assert(output(&n, &p) == ERR_MEM);
    assert(dma_buf[54] == 0x54U && test_eth.DMATPDR == 0U);
    /* Link down: nothing is copied and the DMA is not touched. */
    unsigned saved_mode = link_mode;
    link_mode = 0U;
    tx.Status = 0U;
    test_eth.DMATPDR = 0xFFFFFFFFU;
    assert(output(&n, &p) == ERR_IF);
    assert(dma_buf[54] == 0x54U && test_eth.DMATPDR == 0xFFFFFFFFU && !(tx.Status & ETH_DMATXDESC_OWN));
    link_mode = saved_mode;

    /* A successfully read cable loss still stops the MAC and clears both flags. */
    bsr = 0U;
    poll(&n);
    assert(stops == 1U && !netif_is_up(&n) && !netif_is_link_up(&n));
    poll(&n);
    assert(stops == 1U);
    bsr = 0x24U;
    config_error = HAL_ERROR;
    poll(&n);
    assert(!netif_is_up(&n) && starts == 1U);
    config_error = HAL_OK;
    start_error = HAL_ERROR;
    poll(&n);
    assert(!netif_is_up(&n) && starts == 2U);
    start_error = HAL_OK;
    poll(&n);
    assert(netif_is_up(&n) && netif_is_link_up(&n) && starts == 3U);
    assert(writes == 2U); /* No unnecessary autonegotiation restarts. */
    puts("PASS driver poll: MDIO failures preserve link; real loss/recovery and HAL failures");
    puts("PASS driver TX: poll demand after every handoff, including late DMA suspend");
    return 0;
}
