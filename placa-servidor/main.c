#include "board.h"
#include "app.h"
#include "app_tcp.h"
#include "led.h"
#include "stm32f7xx_hal.h"

#define LD1_PIN GPIO_PIN_13

/* STM32F769I-DISCO (UM2033): red LD1 is PJ13, active high. */
void board_led_set(bool on)
{
    HAL_GPIO_WritePin(GPIOJ, LD1_PIN, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static void init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOJEN;
    (void)RCC->AHB1ENR;
    board_led_set(false); /* Preload the output latch before enabling the driver. */
    GPIO_InitTypeDef gpio = {
        .Pin = LD1_PIN, .Mode = GPIO_MODE_OUTPUT_PP,
        .Pull = GPIO_NOPULL, .Speed = GPIO_SPEED_FREQ_LOW
    };
    HAL_GPIO_Init(GPIOJ, &gpio);
}

int main(void) { board_run(APP_SERVER_OCTET, init, server_update); }
