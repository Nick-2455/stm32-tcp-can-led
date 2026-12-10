#include <assert.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <string.h>
#include "ethernetif.h"
#include "stm32f7xx_hal.h"
#include "lan8742.h"
#include "lwip/etharp.h"

#define PHY_POLL_MS 250U
#define ETH_DMA __attribute__((section(".eth_dma"), aligned(4)))
#define MAX_FRAME 1522U

static_assert(MAX_FRAME <= ETH_RX_BUF_SIZE && MAX_FRAME <= ETH_TX_BUF_SIZE,
              "A standard Ethernet frame must fit in one DMA buffer");

static ETH_HandleTypeDef eth;
static ETH_DMADescTypeDef rx_desc[ETH_RXBUFNB] ETH_DMA, tx_desc[ETH_TXBUFNB] ETH_DMA;
static uint8_t rx_buf[ETH_RXBUFNB][ETH_RX_BUF_SIZE] ETH_DMA;
static uint8_t tx_buf[ETH_TXBUFNB][ETH_TX_BUF_SIZE] ETH_DMA;
static uint8_t mac[6] = {0x02, 0, 0, 0, 0x77, 0};
static uint32_t last_poll;
static unsigned link_mode;
static bool negotiation_started;

void HAL_ETH_MspInit(ETH_HandleTypeDef *handle)
{
    if (handle->Instance != ETH) return;
    RCC->AHB1ENR |= RCC_AHB1ENR_ETHMACEN | RCC_AHB1ENR_ETHMACTXEN | RCC_AHB1ENR_ETHMACRXEN |
                    RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOCEN | RCC_AHB1ENR_GPIOGEN;
    (void)RCC->AHB1ENR;
    GPIO_InitTypeDef pins = { .Mode = GPIO_MODE_AF_PP, .Pull = GPIO_NOPULL,
        .Speed = GPIO_SPEED_FREQ_VERY_HIGH, .Alternate = GPIO_AF11_ETH };
    pins.Pin = GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_7;
    HAL_GPIO_Init(GPIOA, &pins);
    pins.Pin = GPIO_PIN_1 | GPIO_PIN_4 | GPIO_PIN_5;
    HAL_GPIO_Init(GPIOC, &pins);
    pins.Pin = GPIO_PIN_11 | GPIO_PIN_13 | GPIO_PIN_14;
    HAL_GPIO_Init(GPIOG, &pins);
}

/* HAL V1.2.5 issues a TX poll demand only if TBUS is already set when it checks.
 * The DMA can read the descriptor just before OWN becomes visible and suspend
 * right after that check (TPS=6, TBUS=1), leaving an owned frame unsent forever
 * (issue #1). A poll demand while TX is running is ignored, so always issue it. */
static void wake_tx_dma(void)
{
    __DSB();
    ETH->DMASR = ETH_DMASR_TBUS;
    ETH->DMATPDR = 0U;
}

static err_t output(struct netif *netif, struct pbuf *packet)
{
    (void)netif;
    if (!link_mode) return ERR_IF;
    if (packet->tot_len > MAX_FRAME) return ERR_BUF;
    ETH_DMADescTypeDef *desc = eth.TxDesc;
    if (desc->Status & ETH_DMATXDESC_OWN) {
        wake_tx_dma(); /* Recover a frame stranded by an earlier missed wakeup. */
        return ERR_MEM;
    }
    uint8_t *dst = (uint8_t *)desc->Buffer1Addr;
    for (const struct pbuf *part = packet; part; part = part->next) {
        memcpy(dst, part->payload, part->len);
        dst += part->len;
    }
    /* Complete the buffer writes before HAL publishes the descriptor. */
    __DSB();
    if (HAL_ETH_TransmitFrame(&eth, packet->tot_len) != HAL_OK) return ERR_MEM;
    wake_tx_dma();
    return ERR_OK;
}

void ethernetif_input(struct netif *netif)
{
    /* A bounded amount of RX work per iteration keeps app deadlines live. */
    if (!link_mode || HAL_ETH_GetReceivedFrame(&eth) != HAL_OK) return;
    ETH_DMADescTypeDef *desc = eth.RxFrameInfos.FSRxDesc;
    uint32_t length = eth.RxFrameInfos.length;
    uint32_t segments = eth.RxFrameInfos.SegCount;
    struct pbuf *packet = NULL;
    atomic_thread_fence(memory_order_seq_cst);
    if (segments == 1U && length >= 14U && length <= MAX_FRAME &&
        !(desc->Status & ETH_DMARXDESC_ES)) {
        packet = pbuf_alloc(PBUF_RAW, (u16_t)length, PBUF_POOL);
        if (packet) {
            const uint8_t *src = (const uint8_t *)eth.RxFrameInfos.buffer;
            for (struct pbuf *part = packet; part; part = part->next) {
                memcpy(part->payload, src, part->len);
                src += part->len;
            }
        }
    }
    atomic_thread_fence(memory_order_seq_cst);
    for (uint32_t i = 0; i < segments && i < ETH_RXBUFNB; ++i) {
        desc->Status |= ETH_DMARXDESC_OWN;
        desc = (ETH_DMADescTypeDef *)desc->Buffer2NextDescAddr;
    }
    eth.RxFrameInfos.SegCount = 0U;
    if (ETH->DMASR & ETH_DMASR_RBUS) {
        ETH->DMASR = ETH_DMASR_RBUS;
        ETH->DMARPDR = 0U;
    }
    if (packet && netif->input(packet, netif) != ERR_OK) pbuf_free(packet);
}

err_t ethernetif_init(struct netif *netif)
{
    mac[5] = *(const uint8_t *)netif->state;
    eth.Instance = ETH;
    eth.Init.AutoNegotiation = ETH_AUTONEGOTIATION_DISABLE;
    eth.Init.PhyAddress = LAN8742A_PHY_ADDRESS;
    eth.Init.MACAddr = mac;
    eth.Init.RxMode = ETH_RXPOLLING_MODE;
    eth.Init.ChecksumMode = ETH_CHECKSUM_BY_SOFTWARE;
    eth.Init.MediaInterface = ETH_MEDIA_INTERFACE_RMII;
    eth.Init.Speed = ETH_SPEED_100M;
    eth.Init.DuplexMode = ETH_MODE_FULLDUPLEX;
    if (HAL_ETH_Init(&eth) != HAL_OK ||
        HAL_ETH_DMATxDescListInit(&eth, tx_desc, &tx_buf[0][0], ETH_TXBUFNB) != HAL_OK ||
        HAL_ETH_DMARxDescListInit(&eth, rx_desc, &rx_buf[0][0], ETH_RXBUFNB) != HAL_OK) return ERR_IF;
    netif->name[0] = 's';
    netif->name[1] = 't';
    netif->hwaddr_len = ETH_HWADDR_LEN;
    memcpy(netif->hwaddr, mac, ETH_HWADDR_LEN);
    netif->mtu = 1500U;
    netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP;
    netif->output = etharp_output;
    netif->linkoutput = output;
    return ERR_OK;
}

static int read_phy(uint16_t address, uint32_t *value)
{
    return HAL_ETH_ReadPHYRegister(&eth, address, value) == HAL_OK;
}

void ethernetif_poll_link(struct netif *netif)
{
    uint32_t now = HAL_GetTick();
    if (now - last_poll < PHY_POLL_MS) return;
    last_poll = now;
    /* Never wait for a cable in the HAL initialization path. */
    if (!negotiation_started) {
        if (HAL_ETH_WritePHYRegister(&eth, PHY_BCR,
            PHY_AUTONEGOTIATION | PHY_RESTART_AUTONEGOTIATION) != HAL_OK) return;
        negotiation_started = true;
    }
    int observed_mode = lan8742_link_mode(read_phy);
    if (observed_mode == LAN8742_MODE_UNREADABLE) return;
    unsigned mode = (unsigned)observed_mode;
    if (mode == link_mode) return;
    if (link_mode) {
        (void)HAL_ETH_Stop(&eth);
        link_mode = 0;
        netif_set_link_down(netif);
        netif_set_down(netif);
        return; /* Let the application see link loss before restarting. */
    }
    eth.Init.Speed = mode & LAN8742_MODE_10M ? ETH_SPEED_10M : ETH_SPEED_100M;
    eth.Init.DuplexMode = mode & LAN8742_MODE_FULL ? ETH_MODE_FULLDUPLEX : ETH_MODE_HALFDUPLEX;
    if (HAL_ETH_ConfigMAC(&eth, NULL) == HAL_OK && HAL_ETH_Start(&eth) == HAL_OK) {
        link_mode = mode;
        netif_set_link_up(netif);
        netif_set_up(netif);
    }
}
