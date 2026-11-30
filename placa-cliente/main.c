#include "board.h"
#include "app.h"
#include "app_tcp.h"
#include "stm32f7xx_hal.h"

static bool pressed(void)
{
    return HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0) == GPIO_PIN_SET;
}

static void init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    (void)RCC->AHB1ENR;
    GPIO_InitTypeDef gpio = { .Pin = GPIO_PIN_0, .Mode = GPIO_MODE_INPUT, .Pull = GPIO_NOPULL };
    HAL_GPIO_Init(GPIOA, &gpio);
    client_init(pressed());
}

static void step(bool link) { client_update(link, pressed()); }

int main(void) { board_run(APP_CLIENT_OCTET, init, step); }
