#include "board.h"
#include "app_tcp.h"
#include "ethernetif.h"
#include "stm32f7xx_hal.h"
#include "lwip/init.h"
#include "lwip/sys.h"
#include "lwip/timeouts.h"
#include "netif/ethernet.h"

static struct netif network;
volatile uint32_t board_fault; /* 0: no fault, 1: HAL, 2: clock, 3: Ethernet init */

static _Noreturn void fail(uint32_t code)
{
    board_fault = code;
    for (;;) {}
}

void SysTick_Handler(void) { HAL_IncTick(); }
u32_t sys_now(void) { return HAL_GetTick(); }

static void clock_init(void)
{
    RCC_OscInitTypeDef osc = {0};
    RCC_ClkInitTypeDef clk = {0};
    RCC->APB1ENR |= RCC_APB1ENR_PWREN;
    (void)RCC->APB1ENR;
    MODIFY_REG(PWR->CR1, PWR_CR1_VOS, PWR_REGULATOR_VOLTAGE_SCALE1);
    osc.OscillatorType = RCC_OSCILLATORTYPE_HSI;
    osc.HSIState = RCC_HSI_ON;
    osc.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    osc.PLL.PLLState = RCC_PLL_ON;
    osc.PLL.PLLSource = RCC_PLLSOURCE_HSI;
    osc.PLL.PLLM = 8U;
    osc.PLL.PLLN = 216U;
    osc.PLL.PLLP = RCC_PLLP_DIV2;
    osc.PLL.PLLQ = 2U;
    if (HAL_RCC_OscConfig(&osc) != HAL_OK || HAL_PWREx_EnableOverDrive() != HAL_OK) fail(2);
    clk.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    clk.AHBCLKDivider = RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider = RCC_HCLK_DIV4;
    clk.APB2CLKDivider = RCC_HCLK_DIV2;
    if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_7) != HAL_OK) fail(2);
}

_Noreturn void board_run(uint8_t host, void (*init)(void), void (*step)(bool))
{
    if (HAL_Init() != HAL_OK) fail(1);
    /* Legacy HAL Ethernet DMA baseline: SRAM1 only and no caches. */
    SCB_DisableICache();
    SCB_DisableDCache();
    clock_init();
    lwip_init();
    ip4_addr_t address = APP_ADDRESS(host);
    const ip4_addr_t mask = IPADDR4_INIT_BYTES(255, 255, 255, 0);
    const ip4_addr_t gateway = IPADDR4_INIT_BYTES(0, 0, 0, 0);
    if (!netif_add(&network, &address, &mask, &gateway, &host, ethernetif_init, ethernet_input)) fail(3);
    netif_set_default(&network);
    if (init) init();
    for (;;) {
        ethernetif_poll_link(&network);
        step(netif_is_link_up(&network));
        ethernetif_input(&network);
        sys_check_timeouts();
    }
}
