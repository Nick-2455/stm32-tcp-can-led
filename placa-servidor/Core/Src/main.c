/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "lwip.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include "lwip/tcp.h"
#include "stm32f769i_discovery.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
typedef enum {st_PANIC = 0, st_CAN_ESPERA, st_CAN_ENVIO} stateMachine_t;
/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
/* Protocolo TCP: trama fija de 6 bytes [magic][tipo][secuencia 32 bits big-endian] */
#define APP_PORT            5000U
#define APP_FRAME_SIZE      6U
#define APP_MAGIC           0x54U
#define APP_REQUEST         0x01U
#define APP_ACCEPTED        0x81U
#define APP_BAD_REQUEST     0x82U

/* tcp_poll() cada 2 ticks lentos de lwIP (2 x 500 ms): 5 sondeos = 5 s sin datos */
#define TCP_POLL_INTERVAL   2U
#define TCP_IDLE_POLLS      5U

#define LED_PULSE_MS        200U

/* LED remoto en el nodo LM3S2110 */
#define CAN_LED_ID          0x700U
#define CAN_LED_DLC         1U
#define CAN_LED_QUEUE_MAX   4U
#define CAN_TX_TIMEOUT_MS   100U
#define CAN_LM3S_BUTTONS_ID 0x34U
#if CAN_LOOPBACK
#define CAN_FILTER_ID       CAN_LED_ID          /* recibe sus propias tramas */
#else
#define CAN_FILTER_ID       CAN_LM3S_BUTTONS_ID /* botones UP/DOWN del LM3S2110 */
#endif
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
CAN_HandleTypeDef hcan1;

I2C_HandleTypeDef hi2c4;

UART_HandleTypeDef huart1;

/* USER CODE BEGIN PV */
/* Diagnóstico (también visible por SWD) */
volatile uint32_t server_accepted, server_rejected;
volatile uint32_t server_can_queued, server_can_dropped, server_can_rx;
volatile uint8_t server_can_led_on;
volatile uint8_t can_ready;

/* Conexión TCP: una a la vez */
static struct tcp_pcb *conexion;
static uint8_t tramaRx[APP_FRAME_SIZE]; /* static: tcp_write() con copia desde un callback */
static uint8_t llenos;
static uint8_t pollsInactivo;
static uint8_t cierrePendiente;

/* LED LD1 local */
static uint32_t ledDesde;
static uint8_t ledActivo;

/* CAN1 */
CAN_TxHeaderTypeDef TxCAN;
uint8_t BufferTxCAN[8];
uint32_t txMailBox;
CAN_RxHeaderTypeDef RxCAN;
uint8_t BufferRxCAN[8];
CAN_FilterTypeDef sFilterConfig;
static uint8_t canPendientes;
static uint32_t canDesde;

stateMachine_t sm = st_CAN_ESPERA;
stateMachine_t last_st = st_CAN_ESPERA;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MPU_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART1_UART_Init(void);
static void MX_CAN1_Init(void);
static void MX_I2C4_Init(void);
/* USER CODE BEGIN PFP */
static void servidor_init(void);
static err_t servidor_accept(void *arg, struct tcp_pcb *newpcb, err_t err);
static err_t servidor_recv(void *arg, struct tcp_pcb *tpcb, struct pbuf *p, err_t err);
static void servidor_err(void *arg, err_t err);
static err_t servidor_poll(void *arg, struct tcp_pcb *tpcb);
static void servidor_cerrar(struct tcp_pcb *tpcb);
static err_t servidor_responder(struct tcp_pcb *tpcb);
static void can_init(void);
static void can_recibir(void);
static void led_actualizar(void);
stateMachine_t fcn_CAN_ESPERA(void);
stateMachine_t fcn_CAN_ENVIO(void);
stateMachine_t fcn_PANIC(void);
void Run_StateMachine(void);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
/* printf() por USART1 (VCP del ST-LINK, 115200 8N1); SWO no está disponible en esta placa */
int _write(int fd, char *ptr, int len)
{
  (void)fd;
  HAL_UART_Transmit(&huart1, (uint8_t *)ptr, (uint16_t)len, HAL_MAX_DELAY);
  return len;
}

/* ---------------------------- Servidor TCP --------------------------------*/
static void servidor_init(void)
{
  struct tcp_pcb *pcb = tcp_new();
  if (pcb == NULL)
  {
    Error_Handler();
  }
  if (tcp_bind(pcb, IP_ADDR_ANY, APP_PORT) != ERR_OK)
  {
    Error_Handler();
  }
  struct tcp_pcb *escucha = tcp_listen(pcb);
  if (escucha == NULL)
  {
    Error_Handler();
  }
  tcp_accept(escucha, servidor_accept);
}

static err_t servidor_accept(void *arg, struct tcp_pcb *newpcb, err_t err)
{
  (void)arg;
  if (err != ERR_OK || newpcb == NULL)
  {
    return ERR_VAL;
  }
  if (conexion != NULL)
  {
    printf("TCP: ocupado, conexion rechazada\r\n");
    return ERR_MEM; /* lwIP aborta la nueva conexión */
  }
  conexion = newpcb;
  llenos = 0;
  pollsInactivo = 0;
  cierrePendiente = 0;
  tcp_recv(newpcb, servidor_recv);
  tcp_err(newpcb, servidor_err);
  tcp_poll(newpcb, servidor_poll, TCP_POLL_INTERVAL);
  printf("TCP: cliente conectado\r\n");
  return ERR_OK;
}

static err_t servidor_recv(void *arg, struct tcp_pcb *tpcb, struct pbuf *p, err_t err)
{
  (void)arg;
  if (p == NULL)
  {
    /* El cliente cerró; una trama incompleta se descarta sin respuesta */
    servidor_cerrar(tpcb);
    return ERR_OK;
  }
  if (err != ERR_OK)
  {
    pbuf_free(p);
    return err;
  }

  /* Sin espacio para todas las respuestas: lwIP conserva el pbuf y lo reintenta.
     Una ráfaga mayor que TCP_SND_BUF nunca cabría y termina abortando abajo. */
  uint32_t bytesRespuesta = ((llenos + p->tot_len) / APP_FRAME_SIZE) * APP_FRAME_SIZE;
  if (bytesRespuesta <= TCP_SND_BUF && tcp_sndbuf(tpcb) < bytesRespuesta)
  {
    return ERR_MEM;
  }

  err_t resultado = ERR_OK;
  for (struct pbuf *q = p; q != NULL; q = q->next)
  {
    const uint8_t *datos = (const uint8_t *)q->payload;
    for (uint16_t i = 0; i < q->len; i++)
    {
      tramaRx[llenos++] = datos[i];
      if (llenos == APP_FRAME_SIZE)
      {
        llenos = 0;
        if (resultado == ERR_OK)
        {
          resultado = servidor_responder(tpcb);
        }
      }
    }
  }
  tcp_recved(tpcb, p->tot_len);
  pbuf_free(p);
  pollsInactivo = 0;

  if (resultado == ERR_OK)
  {
    resultado = tcp_output(tpcb);
  }
  if (resultado != ERR_OK)
  {
    printf("TCP: error %d al responder, se aborta\r\n", resultado);
    conexion = NULL;
    tcp_err(tpcb, NULL);
    tcp_abort(tpcb);
    return ERR_ABRT;
  }
  return ERR_OK;
}

/* Valida tramaRx, la convierte en respuesta y la encola con tcp_write() */
static err_t servidor_responder(struct tcp_pcb *tpcb)
{
  if (tramaRx[0] == APP_MAGIC && tramaRx[1] == APP_REQUEST)
  {
    tramaRx[1] = APP_ACCEPTED;
    server_accepted++;
    BSP_LED_On(LED1);
    ledDesde = HAL_GetTick();
    ledActivo = 1;
    if (canPendientes < CAN_LED_QUEUE_MAX)
    {
      canPendientes++;
    }
    else
    {
      server_can_dropped++;
    }
    printf("TCP: peticion %02X%02X%02X%02X -> ACCEPTED\r\n",
           tramaRx[2], tramaRx[3], tramaRx[4], tramaRx[5]);
  }
  else
  {
    tramaRx[0] = APP_MAGIC;
    tramaRx[1] = APP_BAD_REQUEST;
    server_rejected++;
    printf("TCP: trama invalida %02X%02X%02X%02X -> BAD_REQUEST\r\n",
           tramaRx[2], tramaRx[3], tramaRx[4], tramaRx[5]);
  }
  return tcp_write(tpcb, tramaRx, APP_FRAME_SIZE, TCP_WRITE_FLAG_COPY);
}

static void servidor_err(void *arg, err_t err)
{
  (void)arg;
  /* lwIP ya liberó el PCB */
  conexion = NULL;
  llenos = 0;
  printf("TCP: conexion perdida (%d)\r\n", err);
}

static err_t servidor_poll(void *arg, struct tcp_pcb *tpcb)
{
  (void)arg;
  if (cierrePendiente)
  {
    servidor_cerrar(tpcb);
    return ERR_OK;
  }
  if (++pollsInactivo >= TCP_IDLE_POLLS)
  {
    printf("TCP: 5 s sin datos, se aborta la conexion\r\n");
    conexion = NULL;
    tcp_err(tpcb, NULL);
    tcp_abort(tpcb);
    return ERR_ABRT;
  }
  return ERR_OK;
}

static void servidor_cerrar(struct tcp_pcb *tpcb)
{
  /* Tras un tcp_close() correcto el PCB es de lwIP y puede liberarse ya */
  tcp_recv(tpcb, NULL);
  tcp_err(tpcb, NULL);
  tcp_poll(tpcb, NULL, 0);
  if (tcp_close(tpcb) == ERR_OK)
  {
    conexion = NULL;
    cierrePendiente = 0;
    printf("TCP: conexion cerrada\r\n");
  }
  else
  {
    /* ERR_MEM: se reintenta en servidor_poll() */
    tcp_err(tpcb, servidor_err);
    tcp_poll(tpcb, servidor_poll, TCP_POLL_INTERVAL);
    cierrePendiente = 1;
  }
}

/* ------------------------------- LED LD1 ----------------------------------*/
static void led_actualizar(void)
{
  if (ledActivo && (HAL_GetTick() - ledDesde) >= LED_PULSE_MS)
  {
    ledActivo = 0;
    BSP_LED_Off(LED1);
  }
}

/* --------------------------------- CAN1 -----------------------------------*/
static void can_init(void)
{
  sFilterConfig.FilterBank = 0;
  sFilterConfig.FilterMode = CAN_FILTERMODE_IDMASK;
  sFilterConfig.FilterScale = CAN_FILTERSCALE_32BIT;
  sFilterConfig.FilterIdHigh = CAN_FILTER_ID << 5;
  sFilterConfig.FilterIdLow = 0x0000;
  sFilterConfig.FilterMaskIdHigh = 0x07FF << 5;
  sFilterConfig.FilterMaskIdLow = 0x0000;
  sFilterConfig.FilterFIFOAssignment = CAN_RX_FIFO0;
  sFilterConfig.FilterActivation = ENABLE;
  sFilterConfig.SlaveStartFilterBank = 14;

  TxCAN.StdId = CAN_LED_ID;
  TxCAN.ExtId = 0;
  TxCAN.IDE = CAN_ID_STD;
  TxCAN.RTR = CAN_RTR_DATA;
  TxCAN.DLC = CAN_LED_DLC;
  TxCAN.TransmitGlobalTime = DISABLE;

  /* Sin shield o sin bus, CAN falla pero el servidor TCP sigue atendiendo */
  can_ready = HAL_CAN_ConfigFilter(&hcan1, &sFilterConfig) == HAL_OK &&
              HAL_CAN_Start(&hcan1) == HAL_OK;
  printf("CAN1: %s, %s\r\n", can_ready ? "listo" : "NO disponible",
         CAN_LOOPBACK ? "Loopback" : "Normal 250 kbit/s");
}

/* Recepción por polling: eco propio en Loopback o botones del LM3S2110 */
static void can_recibir(void)
{
  while (can_ready && HAL_CAN_GetRxFifoFillLevel(&hcan1, CAN_RX_FIFO0) > 0)
  {
    if (HAL_CAN_GetRxMessage(&hcan1, CAN_RX_FIFO0, &RxCAN, BufferRxCAN) == HAL_OK)
    {
      server_can_rx++;
      printf("CAN RX: ID 0x%03lX DLC %lu dato %02X\r\n",
             RxCAN.StdId, RxCAN.DLC, BufferRxCAN[0]);
    }
  }
}

/* Máquina de estados del envío CAN (patrón 3_C_M7) */
stateMachine_t fcn_CAN_ESPERA(void)
{
  stateMachine_t returnValue = st_PANIC; //just in case
  if (canPendientes > 0)
  {
    canDesde = HAL_GetTick();
    returnValue = st_CAN_ENVIO;
  }
  else
  {
    returnValue = st_CAN_ESPERA;
  }
  return returnValue;
}

stateMachine_t fcn_CAN_ENVIO(void)
{
  stateMachine_t returnValue = st_PANIC; //just in case
  if (can_ready && HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) > 0)
  {
    uint8_t nuevo = server_can_led_on ? 0U : 1U;
    BufferTxCAN[0] = nuevo;
    canPendientes--;
    if (HAL_CAN_AddTxMessage(&hcan1, &TxCAN, BufferTxCAN, &txMailBox) == HAL_OK)
    {
      server_can_led_on = nuevo;
      server_can_queued++;
      printf("CAN TX: ID 0x%03X dato %02X\r\n", CAN_LED_ID, nuevo);
    }
    else
    {
      server_can_dropped++;
    }
    returnValue = st_CAN_ESPERA;
  }
  else if ((HAL_GetTick() - canDesde) >= CAN_TX_TIMEOUT_MS)
  {
    /* Sin buzón libre (sin ACK en el bus) o CAN no disponible */
    canPendientes--;
    server_can_dropped++;
    printf("CAN: sin buzon libre en %u ms, orden descartada\r\n", CAN_TX_TIMEOUT_MS);
    returnValue = st_CAN_ESPERA;
  }
  else
  {
    returnValue = st_CAN_ENVIO;
  }
  return returnValue;
}

stateMachine_t fcn_PANIC(void)
{
  printf("CAN: estado invalido tras %d, se reinicia la cola\r\n", last_st);
  canPendientes = 0;
  return st_CAN_ESPERA;
}

void Run_StateMachine(void)
{
  stateMachine_t siguiente;
  switch (sm)
  {
    case st_CAN_ESPERA:
      siguiente = fcn_CAN_ESPERA();
      break;
    case st_CAN_ENVIO:
      siguiente = fcn_CAN_ENVIO();
      break;
    default:
      siguiente = fcn_PANIC();
      break;
  }
  last_st = sm;
  sm = siguiente;
}
/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MPU Configuration--------------------------------------------------------*/
  MPU_Config();

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_USART1_UART_Init();
  MX_CAN1_Init();
  MX_I2C4_Init();
  MX_LWIP_Init();
  /* USER CODE BEGIN 2 */
  BSP_LED_Init(LED1);
  BSP_LED_Off(LED1);
  printf("\r\nServidor 192.168.77.2:%u (MAC 02:00:00:00:77:02)\r\n", APP_PORT);
  can_init();
  servidor_init();
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    MX_LWIP_Process();
    led_actualizar();
    Run_StateMachine();
    can_recibir();
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure the main internal regulator output voltage
  */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 25;
  RCC_OscInitStruct.PLL.PLLN = 432;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 9;
  RCC_OscInitStruct.PLL.PLLR = 2;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Activate the Over-Drive mode
  */
  if (HAL_PWREx_EnableOverDrive() != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_7) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief CAN1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_CAN1_Init(void)
{

  /* USER CODE BEGIN CAN1_Init 0 */

  /* USER CODE END CAN1_Init 0 */

  /* USER CODE BEGIN CAN1_Init 1 */

  /* USER CODE END CAN1_Init 1 */
  hcan1.Instance = CAN1;
  hcan1.Init.Prescaler = 12;
  hcan1.Init.Mode = CAN_MODE_NORMAL;
  hcan1.Init.SyncJumpWidth = CAN_SJW_1TQ;
  hcan1.Init.TimeSeg1 = CAN_BS1_15TQ;
  hcan1.Init.TimeSeg2 = CAN_BS2_2TQ;
  hcan1.Init.TimeTriggeredMode = DISABLE;
  hcan1.Init.AutoBusOff = ENABLE;
  hcan1.Init.AutoWakeUp = DISABLE;
  hcan1.Init.AutoRetransmission = ENABLE;
  hcan1.Init.ReceiveFifoLocked = DISABLE;
  hcan1.Init.TransmitFifoPriority = DISABLE;
  if (HAL_CAN_Init(&hcan1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN CAN1_Init 2 */
#if CAN_LOOPBACK
  hcan1.Init.Prescaler = 27;
  hcan1.Init.Mode = CAN_MODE_LOOPBACK;
  hcan1.Init.SyncJumpWidth = CAN_SJW_1TQ;
  hcan1.Init.TimeSeg1 = CAN_BS1_6TQ;
  hcan1.Init.TimeSeg2 = CAN_BS2_1TQ;
  if (HAL_CAN_Init(&hcan1) != HAL_OK)
  {
    Error_Handler();
  }
#endif
  /* USER CODE END CAN1_Init 2 */

}

/**
  * @brief I2C4 Initialization Function
  * @param None
  * @retval None
  */
static void MX_I2C4_Init(void)
{

  /* USER CODE BEGIN I2C4_Init 0 */

  /* USER CODE END I2C4_Init 0 */

  /* USER CODE BEGIN I2C4_Init 1 */

  /* USER CODE END I2C4_Init 1 */
  hi2c4.Instance = I2C4;
  hi2c4.Init.Timing = 0x20404768;
  hi2c4.Init.OwnAddress1 = 0;
  hi2c4.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c4.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
  hi2c4.Init.OwnAddress2 = 0;
  hi2c4.Init.OwnAddress2Masks = I2C_OA2_NOMASK;
  hi2c4.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c4.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c4) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Analogue filter
  */
  if (HAL_I2CEx_ConfigAnalogFilter(&hi2c4, I2C_ANALOGFILTER_ENABLE) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Digital filter
  */
  if (HAL_I2CEx_ConfigDigitalFilter(&hi2c4, 0) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN I2C4_Init 2 */

  /* USER CODE END I2C4_Init 2 */

}

/**
  * @brief USART1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART1_UART_Init(void)
{

  /* USER CODE BEGIN USART1_Init 0 */

  /* USER CODE END USART1_Init 0 */

  /* USER CODE BEGIN USART1_Init 1 */

  /* USER CODE END USART1_Init 1 */
  huart1.Instance = USART1;
  huart1.Init.BaudRate = 115200;
  huart1.Init.WordLength = UART_WORDLENGTH_8B;
  huart1.Init.StopBits = UART_STOPBITS_1;
  huart1.Init.Parity = UART_PARITY_NONE;
  huart1.Init.Mode = UART_MODE_TX_RX;
  huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart1.Init.OverSampling = UART_OVERSAMPLING_16;
  huart1.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE;
  huart1.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
  if (HAL_UART_Init(&huart1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART1_Init 2 */

  /* USER CODE END USART1_Init 2 */

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOG_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

 /* MPU Configuration */

void MPU_Config(void)
{
  MPU_Region_InitTypeDef MPU_InitStruct = {0};

  /* Disables the MPU */
  HAL_MPU_Disable();

  /** Initializes and configures the Region and the memory to be protected
  */
  MPU_InitStruct.Enable = MPU_REGION_ENABLE;
  MPU_InitStruct.Number = MPU_REGION_NUMBER0;
  MPU_InitStruct.BaseAddress = 0x0;
  MPU_InitStruct.Size = MPU_REGION_SIZE_4GB;
  MPU_InitStruct.SubRegionDisable = 0x87;
  MPU_InitStruct.TypeExtField = MPU_TEX_LEVEL0;
  MPU_InitStruct.AccessPermission = MPU_REGION_NO_ACCESS;
  MPU_InitStruct.DisableExec = MPU_INSTRUCTION_ACCESS_DISABLE;
  MPU_InitStruct.IsShareable = MPU_ACCESS_SHAREABLE;
  MPU_InitStruct.IsCacheable = MPU_ACCESS_NOT_CACHEABLE;
  MPU_InitStruct.IsBufferable = MPU_ACCESS_NOT_BUFFERABLE;

  HAL_MPU_ConfigRegion(&MPU_InitStruct);
  /* Enables the MPU */
  HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);

}

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
