#include "board.h"
#include "app.h"
#include "app_tcp.h"
#include "proximity.h"
#include "stm32f7xx_hal.h"

/* HC-SR04 wiring (from ProximidadLED): Trig on D1 = PC6, Echo on D2 = PJ1
   through a 1k/2k divider to 3.3 V. */
#define TRIG_PORT GPIOC
#define TRIG_PIN GPIO_PIN_6
#define ECHO_PORT GPIOJ
#define ECHO_PIN GPIO_PIN_1
#define ECHO_START_US 10000U /* sensor absent or unwired: give up */

static struct proximity proximity;
static uint32_t last_trigger;
static bool near;
/* Exposed over SWD for physical tests. */
volatile uint32_t client_echo_us, client_proximity_events;

static bool button(void)
{
    return HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0) == GPIO_PIN_SET;
}

static bool echo(void) { return HAL_GPIO_ReadPin(ECHO_PORT, ECHO_PIN) == GPIO_PIN_SET; }

/* Bounded busy-wait: at most ~11 ms when the sensor is missing, ~1.6 ms otherwise. */
static uint32_t measure_echo_us(void)
{
    HAL_GPIO_WritePin(TRIG_PORT, TRIG_PIN, GPIO_PIN_SET);
    TIM2->CNT = 0U;
    while (TIM2->CNT < 10U) {}
    HAL_GPIO_WritePin(TRIG_PORT, TRIG_PIN, GPIO_PIN_RESET);

    TIM2->CNT = 0U;
    while (!echo())
        if (TIM2->CNT >= ECHO_START_US) return 0U;
    TIM2->CNT = 0U;
    while (echo())
        if (TIM2->CNT > PROXIMITY_MAX_US) return PROXIMITY_MAX_US + 1U;
    return TIM2->CNT;
}

static bool pressed(void)
{
    uint32_t now = HAL_GetTick();
    if (now - last_trigger >= PROXIMITY_PERIOD_MS) {
        last_trigger = now;
        client_echo_us = measure_echo_us();
        near = proximity_is_near(client_echo_us);
    }
    bool pulse = proximity_update(&proximity, near, now);
    client_proximity_events = proximity.events;
    return button() || pulse;
}

static void sensor_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOCEN | RCC_AHB1ENR_GPIOJEN;
    RCC->APB1ENR |= RCC_APB1ENR_TIM2EN;
    (void)RCC->APB1ENR;
    bool divided = (RCC->CFGR & RCC_CFGR_PPRE1) != RCC_CFGR_PPRE1_DIV1;
    TIM2->PSC = proximity_tim_prescaler(HAL_RCC_GetPCLK1Freq(), divided);
    TIM2->ARR = 0xFFFFFFFFU;
    TIM2->EGR = TIM_EGR_UG;
    TIM2->CR1 = TIM_CR1_CEN;

    GPIO_InitTypeDef gpio = { .Pin = TRIG_PIN, .Mode = GPIO_MODE_OUTPUT_PP, .Pull = GPIO_NOPULL };
    HAL_GPIO_Init(TRIG_PORT, &gpio);
    HAL_GPIO_WritePin(TRIG_PORT, TRIG_PIN, GPIO_PIN_RESET);
    gpio = (GPIO_InitTypeDef){ .Pin = ECHO_PIN, .Mode = GPIO_MODE_INPUT, .Pull = GPIO_PULLDOWN };
    HAL_GPIO_Init(ECHO_PORT, &gpio);
    proximity_init(&proximity);
}

static void init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    (void)RCC->AHB1ENR;
    GPIO_InitTypeDef gpio = { .Pin = GPIO_PIN_0, .Mode = GPIO_MODE_INPUT, .Pull = GPIO_NOPULL };
    HAL_GPIO_Init(GPIOA, &gpio);
    sensor_init();
    last_trigger = HAL_GetTick() - PROXIMITY_PERIOD_MS;
    client_init(button());
}

static void step(bool link) { client_update(link, pressed()); }

int main(void) { board_run(APP_CLIENT_OCTET, init, step); }
