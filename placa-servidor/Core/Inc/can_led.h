/**
  ******************************************************************************
  * @file    can_led.h
  * @brief   Orden CAN1 al LED remoto del LM3S2110 (ID 0x700, DLC 1, 01/00).
  ******************************************************************************
  */
#ifndef CAN_LED_H
#define CAN_LED_H

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#define CAN_LED_ID 0x700U
#define CAN_LED_DLC 1U
#define CAN_LED_OFF 0U
#define CAN_LED_ON 1U
/* 6_CAN_CM7: APB1 = 54 MHz, Normal mode, 18 tq, sample point 88.9 %. */
#define CAN_PCLK_HZ 54000000U
#define CAN_PRESCALER 12U
#define CAN_BS1_TQ 15U
#define CAN_BS2_TQ 2U
#define CAN_LED_TX_TIMEOUT_MS 100U
#define CAN_LED_QUEUE_MAX 4U

static_assert(CAN_PCLK_HZ / (CAN_PRESCALER * (1U + CAN_BS1_TQ + CAN_BS2_TQ)) == 250000U,
              "CAN1 must run at 250 kbit/s");

/* HAL mailbox selectors are bit flags, not mailbox indices. */
static inline uint32_t can_tx_rqcp_mask(uint32_t mailbox)
{
  switch (mailbox) {
  case 1U: return 0x00000001U;
  case 2U: return 0x00000100U;
  case 4U: return 0x00010000U;
  default: return 0U;
  }
}

static inline uint32_t can_tx_txok_mask(uint32_t mailbox)
{
  switch (mailbox) {
  case 1U: return 0x00000002U;
  case 2U: return 0x00000200U;
  case 4U: return 0x00020000U;
  default: return 0U;
  }
}

static inline bool can_tx_completion_ok(uint32_t mailbox, uint32_t tsr)
{
  uint32_t required = can_tx_rqcp_mask(mailbox) | can_tx_txok_mask(mailbox);
  return required != 0U && (tsr & required) == required;
}

/* Implemented in main.c. Non-blocking; clears stale completions before submitting. */
bool board_can_submit(uint8_t value, uint32_t *mailbox);
uint32_t board_can_tsr(void);
/* Optionally requests abort, then clears this mailbox's completion status. */
void board_can_finish(uint32_t mailbox, bool abort_requested);

extern volatile uint32_t server_can_queued, server_can_ok, server_can_failed;
extern volatile uint32_t server_can_dropped, server_can_led_on;

#endif /* CAN_LED_H */
