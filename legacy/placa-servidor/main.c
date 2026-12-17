#include "board.h"
#include "app.h"
#include "app_tcp.h"
#include "led.h"
#include "can_led.h"
#include "stm32f7xx_hal.h"

#define LD1_PIN GPIO_PIN_13

static CAN_HandleTypeDef can = {
    .Instance = CAN1,
    .Init = {
        .Prescaler = CAN_PRESCALER,
        .Mode = CAN_MODE_NORMAL,
        .SyncJumpWidth = CAN_SJW_1TQ,
        .TimeSeg1 = CAN_BS1_13TQ,
        .TimeSeg2 = CAN_BS2_4TQ,
        .TimeTriggeredMode = DISABLE,
        .AutoBusOff = ENABLE,
        .AutoWakeUp = DISABLE,
        .AutoRetransmission = ENABLE,
        .ReceiveFifoLocked = DISABLE,
        .TransmitFifoPriority = DISABLE,
    },
};

/* SWD diagnostics: CAN setup failure does not stop the TCP server. */
volatile uint32_t can_pclk_hz, can_ready;

/* STM32F769I-DISCO (UM2033): red LD1 is PJ13, active high. */
void board_led_set(bool on)
{
    HAL_GPIO_WritePin(GPIOJ, LD1_PIN, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void HAL_CAN_MspInit(CAN_HandleTypeDef *handle)
{
    if (handle->Instance != CAN1) return;
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN;
    (void)RCC->AHB1ENR;
    RCC->APB1ENR |= RCC_APB1ENR_CAN1EN;
    (void)RCC->APB1ENR;
    GPIO_InitTypeDef gpio = {
        .Pin = GPIO_PIN_8 | GPIO_PIN_9, .Mode = GPIO_MODE_AF_PP,
        .Pull = GPIO_NOPULL, .Speed = GPIO_SPEED_FREQ_VERY_HIGH,
        .Alternate = GPIO_AF9_CAN1,
    };
    HAL_GPIO_Init(GPIOB, &gpio);
}

bool board_can_submit(uint8_t value, uint32_t *mailbox)
{
    if (!can_ready || HAL_CAN_GetTxMailboxesFreeLevel(&can) == 0U) return false;
    CAN_TxHeaderTypeDef tx = {
        .StdId = CAN_LED_ID, .IDE = CAN_ID_STD, .RTR = CAN_RTR_DATA,
        .DLC = CAN_LED_DLC, .TransmitGlobalTime = DISABLE,
    };
    uint8_t data[8] = {value}; /* HAL reads the full data register width. */
    /* RQCP is write-one-to-clear, and clearing it also clears TXOK. */
    CAN1->TSR = CAN_TSR_RQCP0 | CAN_TSR_RQCP1 | CAN_TSR_RQCP2;
    return HAL_CAN_AddTxMessage(&can, &tx, data, mailbox) == HAL_OK;
}

uint32_t board_can_tsr(void) { return CAN1->TSR; }

void board_can_finish(uint32_t mailbox, bool abort_requested)
{
    if (abort_requested) (void)HAL_CAN_AbortTxRequest(&can, mailbox);
    CAN1->TSR = can_tx_rqcp_mask(mailbox);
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

    can_pclk_hz = HAL_RCC_GetPCLK1Freq();
    can_ready = can_pclk_hz == CAN_PCLK_HZ &&
                HAL_CAN_Init(&can) == HAL_OK && HAL_CAN_Start(&can) == HAL_OK;
}

int main(void) { board_run(APP_SERVER_OCTET, init, server_update); }
