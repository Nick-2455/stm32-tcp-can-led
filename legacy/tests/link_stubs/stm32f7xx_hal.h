/* Host-only peripheral model: no STM32 instructions or physical DMA. */
#ifndef TEST_LINK_HAL_H
#define TEST_LINK_HAL_H
#include <stdint.h>
#include "stm32f7xx_hal_conf.h"
#define HAL_OK 0
#define HAL_ERROR 1
#define ETH_DMATXDESC_OWN 0x80000000U
#define ETH_DMARXDESC_OWN 0x80000000U
#define ETH_DMARXDESC_ES 0x8000U
#define ETH_DMASR_RBUS 0x80U
#define ETH_DMASR_TBUS 0x4U
#define ETH_AUTONEGOTIATION_DISABLE 0
#define ETH_RXPOLLING_MODE 0
#define ETH_CHECKSUM_BY_SOFTWARE 0
#define ETH_MEDIA_INTERFACE_RMII 0
#define ETH_SPEED_10M 0U
#define ETH_SPEED_100M 0x4000U
#define ETH_MODE_FULLDUPLEX 0x800U
#define ETH_MODE_HALFDUPLEX 0U
#define GPIO_MODE_AF_PP 0
#define GPIO_NOPULL 0
#define GPIO_SPEED_FREQ_VERY_HIGH 0
#define GPIO_AF11_ETH 11
#define GPIO_PIN_1 (1U << 1)
#define GPIO_PIN_2 (1U << 2)
#define GPIO_PIN_4 (1U << 4)
#define GPIO_PIN_5 (1U << 5)
#define GPIO_PIN_7 (1U << 7)
#define GPIO_PIN_11 (1U << 11)
#define GPIO_PIN_13 (1U << 13)
#define GPIO_PIN_14 (1U << 14)
#define RCC_AHB1ENR_ETHMACEN 1U
#define RCC_AHB1ENR_ETHMACTXEN 2U
#define RCC_AHB1ENR_ETHMACRXEN 4U
#define RCC_AHB1ENR_GPIOAEN 8U
#define RCC_AHB1ENR_GPIOCEN 16U
#define RCC_AHB1ENR_GPIOGEN 32U
#define GPIOA 0
#define GPIOC 0
#define GPIOG 0
typedef struct { uint32_t DMASR, DMARPDR, DMATPDR; } TestETH;
typedef struct { uint32_t AHB1ENR; } TestRCC;
extern TestETH test_eth;
extern TestRCC test_rcc;
#define ETH (&test_eth)
#define RCC (&test_rcc)
typedef struct { uint32_t Mode, Pull, Speed, Alternate, Pin; } GPIO_InitTypeDef;
typedef struct ETH_DMADescTypeDef {
    uint32_t Status;
    uintptr_t Buffer1Addr, Buffer2NextDescAddr;
} ETH_DMADescTypeDef;
typedef struct {
    TestETH *Instance;
    struct { unsigned AutoNegotiation, PhyAddress, RxMode, ChecksumMode,
        MediaInterface, Speed, DuplexMode; uint8_t *MACAddr; } Init;
    ETH_DMADescTypeDef *TxDesc;
    struct { ETH_DMADescTypeDef *FSRxDesc; uint32_t length, SegCount;
        uintptr_t buffer; } RxFrameInfos;
} ETH_HandleTypeDef;
void HAL_GPIO_Init(int port, GPIO_InitTypeDef *pins);
uint32_t HAL_GetTick(void);
int HAL_ETH_Init(ETH_HandleTypeDef *h);
int HAL_ETH_DMATxDescListInit(ETH_HandleTypeDef *h, ETH_DMADescTypeDef *d, uint8_t *b, unsigned n);
int HAL_ETH_DMARxDescListInit(ETH_HandleTypeDef *h, ETH_DMADescTypeDef *d, uint8_t *b, unsigned n);
int HAL_ETH_TransmitFrame(ETH_HandleTypeDef *h, uint32_t n);
int HAL_ETH_GetReceivedFrame(ETH_HandleTypeDef *h);
int HAL_ETH_ReadPHYRegister(ETH_HandleTypeDef *h, uint16_t address, uint32_t *value);
int HAL_ETH_WritePHYRegister(ETH_HandleTypeDef *h, uint16_t address, uint32_t value);
int HAL_ETH_ConfigMAC(ETH_HandleTypeDef *h, void *config);
int HAL_ETH_Start(ETH_HandleTypeDef *h);
int HAL_ETH_Stop(ETH_HandleTypeDef *h);
#endif
