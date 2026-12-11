#include "stm32f7xx_hal.h"

#define TRIG GPIO_PIN_6  /* D1, puerto C */
#define ECHO GPIO_PIN_1  /* D2, puerto J */
#define LED  GPIO_PIN_5  /* LED verde, puerto J */
#define UMBRAL_CM 20U

void SysTick_Handler(void) { HAL_IncTick(); }

static int objeto_cerca(void)
{
    HAL_GPIO_WritePin(GPIOC, TRIG, GPIO_PIN_SET);
    TIM2->CNT = 0;
    while (TIM2->CNT < 10U) {}
    HAL_GPIO_WritePin(GPIOC, TRIG, GPIO_PIN_RESET);

    TIM2->CNT = 0;
    while (HAL_GPIO_ReadPin(GPIOJ, ECHO) == GPIO_PIN_RESET)
        if (TIM2->CNT >= 30000U) return 0;

    TIM2->CNT = 0;
    while (HAL_GPIO_ReadPin(GPIOJ, ECHO) == GPIO_PIN_SET)
        if (TIM2->CNT > UMBRAL_CM * 58U) return 0;

    return TIM2->CNT >= 116U; /* Distancia minima del sensor: unos 2 cm */
}

int main(void)
{
    HAL_Init(); /* Reloj de arranque HSI, sin PLL */
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOJ_CLK_ENABLE();
    __HAL_RCC_TIM2_CLK_ENABLE();
    TIM2->PSC = HAL_RCC_GetPCLK1Freq() / 1000000U - 1U;
    TIM2->ARR = 0xFFFFFFFFU;
    TIM2->EGR = TIM_EGR_UG;
    TIM2->CR1 = TIM_CR1_CEN;

    GPIO_InitTypeDef pin = {0};
    pin.Mode = GPIO_MODE_OUTPUT_PP;
    pin.Pin = LED;
    HAL_GPIO_Init(GPIOJ, &pin);
    pin.Pin = TRIG;
    HAL_GPIO_Init(GPIOC, &pin);
    pin.Pin = ECHO;
    pin.Mode = GPIO_MODE_INPUT;
    pin.Pull = GPIO_PULLDOWN;
    HAL_GPIO_Init(GPIOJ, &pin);

    for (;;) {
        HAL_Delay(65);
        HAL_GPIO_WritePin(GPIOJ, LED, objeto_cerca() ? GPIO_PIN_SET : GPIO_PIN_RESET);
    }
}
