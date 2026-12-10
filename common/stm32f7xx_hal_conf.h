#ifndef TCP_BOARD_HAL_CONF_H
#define TCP_BOARD_HAL_CONF_H

#define HAL_MODULE_ENABLED
#define HAL_CAN_MODULE_ENABLED
#define HAL_ETH_MODULE_ENABLED
#define HAL_GPIO_MODULE_ENABLED
#define HAL_RCC_MODULE_ENABLED
#define HAL_FLASH_MODULE_ENABLED
#define HAL_PWR_MODULE_ENABLED
#define HAL_CORTEX_MODULE_ENABLED
#define HAL_DMA_MODULE_ENABLED

#define HSE_VALUE 25000000U
#define HSE_STARTUP_TIMEOUT 100U
#define HSI_VALUE 16000000U
#define LSI_VALUE 32000U
#define LSE_VALUE 32768U
#define LSE_STARTUP_TIMEOUT 5000U
#define EXTERNAL_CLOCK_VALUE 12288000U
#define VDD_VALUE 3300U
#define TICK_INT_PRIORITY 0U
#define USE_RTOS 0U
#define PREFETCH_ENABLE 0U
#define ART_ACCLERATOR_ENABLE 0U

#define ETH_RX_BUF_SIZE 1536U
#define ETH_TX_BUF_SIZE 1536U
#define ETH_RXBUFNB 4U
#define ETH_TXBUFNB 4U
#define LAN8742A_PHY_ADDRESS 0U
#define PHY_READ_TO 5U
#define PHY_WRITE_TO 5U
#define PHY_RESET_DELAY 0xffU
#define PHY_CONFIG_DELAY 0xfffU
#define PHY_BCR 0x00U
#define PHY_BSR 0x01U
#define PHY_SR 0x1fU
#define PHY_RESET 0x8000U
#define PHY_AUTONEGOTIATION 0x1000U
#define PHY_RESTART_AUTONEGOTIATION 0x0200U
#define PHY_AUTONEGO_COMPLETE 0x0020U
#define PHY_LINKED_STATUS 0x0004U
#define PHY_SPEED_STATUS 0x0004U
#define PHY_DUPLEX_STATUS 0x0010U

#ifdef STM32F769xx
#include "stm32f7xx_hal_rcc.h"
#include "stm32f7xx_hal_gpio.h"
#include "stm32f7xx_hal_dma.h"
#include "stm32f7xx_hal_cortex.h"
#include "stm32f7xx_hal_eth.h"
#include "stm32f7xx_hal_can.h"
#include "stm32f7xx_hal_flash.h"
#include "stm32f7xx_hal_pwr.h"
#endif

#define assert_param(expression) ((void)0U)

#endif
