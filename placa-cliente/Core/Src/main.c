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
#include <string.h>
#include "lwip/tcp.h"
#include "stm32f769i_discovery.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
/* ==========================================================================
 * Autoría del código de usuario de este archivo
 *   [BOTÓN]  Parte 1 · Cliente TCP del botón USER (Nicolás): protocolo,
 *            antirrebote, cliente lwIP y máquina de estados.
 *   [SENSOR] Parte 2 · Sensor HC-SR04 (Richie), añadido después sobre el
 *            mismo cliente. Entra como un "botón virtual" en
 *            entrada_actualizar(); también usa TIM2 y los pines TRIG/ECHO
 *            configurados en el .ioc.
 * ======================================================================== */

/* [BOTÓN] Estados de la máquina y resultado de cada petición */
typedef enum {st_PANIC = 0, st_REPOSO, st_CONECTANDO, st_ENVIANDO, st_ESPERANDO, st_CERRANDO} stateMachine_t;

/* Resultado de la última petición (visible por UART y SWD) */
typedef enum {
  CLIENT_IDLE = 0, CLIENT_CONNECTING, CLIENT_WAITING, CLIENT_ACCEPTED, CLIENT_REJECTED,
  CLIENT_PROTOCOL_ERROR, CLIENT_TIMEOUT, CLIENT_TCP_ERROR
} clientStatus_t;

/* [SENSOR] ------------------------------------------------------------- */
/* Sensor HC-SR04: un objeto que entra a 2-20 cm equivale a una pulsación */
typedef struct {
  uint8_t armado;
  uint8_t lejosVisto;
  uint32_t lejosDesde;
  uint8_t pulsando;
  uint32_t pulsoDesde;
  uint32_t eventos;
} sensorProx_t;
/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
/* [BOTÓN] ---------------------------------------------------------------- */
/* Protocolo TCP: trama fija de 6 bytes [magic][tipo][secuencia 32 bits big-endian] */
#define APP_PORT            5000U
#define APP_FRAME_SIZE      6U
#define APP_MAGIC           0x54U
#define APP_REQUEST         0x01U
#define APP_ACCEPTED        0x81U
#define APP_BAD_REQUEST     0x82U
#define APP_DEBOUNCE_MS     50U
#define APP_CONNECT_MS      3000U
#define APP_RESPONSE_MS     2000U
#define APP_CLOSE_MS        2000U

/* [SENSOR] ------------------------------------------------------------- */
/* HC-SR04 (58 us por cm, ida y vuelta); TIM2 cuenta en microsegundos */
#define PROX_MIN_US         116U    /* ~2 cm */
#define PROX_MAX_US         1160U   /* ~20 cm */
#define PROX_PERIOD_MS      65U     /* el sensor necesita >= 60 ms entre disparos */
#define PROX_PULSE_MS       100U    /* dura más que APP_DEBOUNCE_MS: una pulsación */
#define PROX_REARM_MS       300U    /* tiempo lejos antes de volver a disparar */
#define ECHO_START_US       10000U  /* sensor ausente: se abandona la medida */
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

I2C_HandleTypeDef hi2c4;

TIM_HandleTypeDef htim2;

UART_HandleTypeDef huart1;

/* USER CODE BEGIN PV */
/* [BOTÓN] ---------------------------------------------------------------- */
/* Diagnóstico (también visible por SWD) */
volatile clientStatus_t client_result = CLIENT_IDLE;
volatile uint32_t client_sequence;
volatile uint32_t client_echo_us, client_proximity_events; /* [SENSOR] */

/* Conexión TCP y eventos que fijan los callbacks de lwIP */
static struct tcp_pcb *conexion;
static uint8_t peticion[APP_FRAME_SIZE]; /* static: tcp_write() con copia */
static uint8_t respuesta[APP_FRAME_SIZE];
static uint8_t respLen;
static uint8_t evConectado, evError, evCerradoRemoto, evProtocolo;
static uint32_t faseDesde;

/* Entrada: botón USER + sensor, con antirrebote */
/* [SENSOR] estado del sensor */
static sensorProx_t sensor;
static uint8_t cerca;
static uint32_t ultimoDisparo;
/* [BOTÓN] antirrebote */
static uint8_t entradaEstable, entradaCandidata;
static uint32_t candidataDesde;
static uint8_t pulsacion;

stateMachine_t sm = st_REPOSO;
stateMachine_t last_st = st_REPOSO;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MPU_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART1_UART_Init(void);
static void MX_TIM2_Init(void);
static void MX_I2C4_Init(void);
/* USER CODE BEGIN PFP */
static uint8_t boton_pulsado(void);
static uint32_t medir_eco_us(void); /* [SENSOR] */
static uint8_t sensor_actualizar(uint8_t esCerca, uint32_t ahora); /* [SENSOR] */
static void entrada_actualizar(void);
static uint8_t cliente_conectar(void);
static void cliente_abortar(clientStatus_t estado);
static void cliente_resultado(clientStatus_t estado);
static clientStatus_t cliente_validar(void);
static err_t cliente_conectado(void *arg, struct tcp_pcb *tpcb, err_t err);
static err_t cliente_recv(void *arg, struct tcp_pcb *tpcb, struct pbuf *p, err_t err);
static void cliente_err(void *arg, err_t err);
stateMachine_t fcn_REPOSO(void);
stateMachine_t fcn_CONECTANDO(void);
stateMachine_t fcn_ENVIANDO(void);
stateMachine_t fcn_ESPERANDO(void);
stateMachine_t fcn_CERRANDO(void);
stateMachine_t fcn_PANIC(void);
void Run_StateMachine(void);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
/* [BOTÓN] ================================================================ */
/* printf() por USART1 (VCP del ST-LINK, 115200 8N1); SWO no está disponible en esta placa */
int _write(int fd, char *ptr, int len)
{
  (void)fd;
  HAL_UART_Transmit(&huart1, (uint8_t *)ptr, (uint16_t)len, HAL_MAX_DELAY);
  return len;
}

/* ------------------------------- Entradas ---------------------------------*/
/* [BOTÓN] lectura del botón USER */
static uint8_t boton_pulsado(void)
{
  /* En este BSP PB_SET vale 0; BSP_PB_GetState() devuelve el nivel del pin (activo en alto) */
  return BSP_PB_GetState(BUTTON_USER) == (uint32_t)GPIO_PIN_SET;
}

/* [SENSOR] =============================================================== */
/* [SENSOR] medir_eco_us() y sensor_actualizar(): añadidos con el HC-SR04 */
/* Espera acotada: ~11 ms como máximo si el sensor falta, ~1,2 ms con un objeto cerca */
static uint32_t medir_eco_us(void)
{
  HAL_GPIO_WritePin(TRIG_GPIO_Port, TRIG_Pin, GPIO_PIN_SET);
  __HAL_TIM_SET_COUNTER(&htim2, 0);
  while (__HAL_TIM_GET_COUNTER(&htim2) < 10U)
  {
  }
  HAL_GPIO_WritePin(TRIG_GPIO_Port, TRIG_Pin, GPIO_PIN_RESET);

  __HAL_TIM_SET_COUNTER(&htim2, 0);
  while (HAL_GPIO_ReadPin(ECHO_GPIO_Port, ECHO_Pin) == GPIO_PIN_RESET)
  {
    if (__HAL_TIM_GET_COUNTER(&htim2) >= ECHO_START_US)
    {
      return 0U;
    }
  }
  __HAL_TIM_SET_COUNTER(&htim2, 0);
  while (HAL_GPIO_ReadPin(ECHO_GPIO_Port, ECHO_Pin) == GPIO_PIN_SET)
  {
    if (__HAL_TIM_GET_COUNTER(&htim2) > PROX_MAX_US)
    {
      return PROX_MAX_US + 1U;
    }
  }
  return __HAL_TIM_GET_COUNTER(&htim2);
}

/* Devuelve el nivel del "botón virtual": alto durante PROX_PULSE_MS al entrar un objeto */
static uint8_t sensor_actualizar(uint8_t esCerca, uint32_t ahora)
{
  if (esCerca)
  {
    sensor.lejosVisto = 0;
    if (sensor.armado)
    {
      sensor.armado = 0;
      sensor.pulsando = 1;
      sensor.pulsoDesde = ahora;
      sensor.eventos++;
    }
  }
  else
  {
    if (!sensor.lejosVisto)
    {
      sensor.lejosVisto = 1;
      sensor.lejosDesde = ahora;
    }
    if (!sensor.armado && (ahora - sensor.lejosDesde) >= PROX_REARM_MS)
    {
      sensor.armado = 1;
    }
  }
  if (sensor.pulsando && (ahora - sensor.pulsoDesde) >= PROX_PULSE_MS)
  {
    sensor.pulsando = 0;
  }
  return sensor.pulsando;
}

/* [BOTÓN] ================================================================ */
/* [BOTÓN] antirrebote de 50 ms. El sensor se añadió después en las líneas
 * marcadas [SENSOR]; sin él sería: uint8_t nivel = boton_pulsado(); */
/* Antirrebote de botón + sensor; un flanco de subida estable genera una pulsación */
static void entrada_actualizar(void)
{
  uint32_t ahora = HAL_GetTick();
  /* [SENSOR] mide el eco cada 65 ms */
  if ((ahora - ultimoDisparo) >= PROX_PERIOD_MS)
  {
    ultimoDisparo = ahora;
    client_echo_us = medir_eco_us();
    cerca = client_echo_us >= PROX_MIN_US && client_echo_us <= PROX_MAX_US;
  }
  uint8_t nivel = boton_pulsado() | sensor_actualizar(cerca, ahora); /* [SENSOR] OR con el botón virtual */
  client_proximity_events = sensor.eventos; /* [SENSOR] */

  if (nivel != entradaCandidata)
  {
    entradaCandidata = nivel;
    candidataDesde = ahora;
  }
  if (entradaEstable != entradaCandidata && (ahora - candidataDesde) >= APP_DEBOUNCE_MS)
  {
    entradaEstable = entradaCandidata;
    if (entradaEstable && sm == st_REPOSO)
    {
      pulsacion = 1;
    }
  }
}

/* [BOTÓN] ================================================================ */
/* ------------------------------ Cliente TCP -------------------------------*/
static void cliente_resultado(clientStatus_t estado)
{
  static const char *const nombres[] = {
    "IDLE", "CONNECTING", "WAITING", "ACCEPTED", "REJECTED",
    "PROTOCOL_ERROR", "TIMEOUT", "TCP_ERROR"
  };
  client_result = estado;
  printf("Cliente: secuencia %lu -> %s\r\n", client_sequence, nombres[estado]);
}

static uint8_t cliente_conectar(void)
{
  ip_addr_t servidor;
  conexion = tcp_new();
  if (conexion == NULL)
  {
    cliente_resultado(CLIENT_TCP_ERROR);
    return 0;
  }
  evConectado = evError = evCerradoRemoto = evProtocolo = 0;
  respLen = 0;

  client_sequence++;
  uint32_t secuenciaRed = lwip_htonl(client_sequence);
  peticion[0] = APP_MAGIC;
  peticion[1] = APP_REQUEST;
  memcpy(&peticion[2], &secuenciaRed, sizeof(secuenciaRed));

  tcp_err(conexion, cliente_err);
  tcp_recv(conexion, cliente_recv);
  IP4_ADDR(&servidor, 192, 168, 77, 2);
  faseDesde = HAL_GetTick();
  client_result = CLIENT_CONNECTING;
  if (tcp_connect(conexion, &servidor, APP_PORT, cliente_conectado) != ERR_OK)
  {
    cliente_abortar(CLIENT_TCP_ERROR);
    return 0;
  }
  return 1;
}

static void cliente_abortar(clientStatus_t estado)
{
  if (conexion != NULL)
  {
    tcp_err(conexion, NULL);
    tcp_recv(conexion, NULL);
    tcp_abort(conexion);
    conexion = NULL;
  }
  cliente_resultado(estado);
}

static clientStatus_t cliente_validar(void)
{
  if (respuesta[0] != APP_MAGIC ||
      (respuesta[1] != APP_ACCEPTED && respuesta[1] != APP_BAD_REQUEST) ||
      memcmp(&respuesta[2], &peticion[2], APP_FRAME_SIZE - 2U) != 0)
  {
    return CLIENT_PROTOCOL_ERROR;
  }
  return respuesta[1] == APP_ACCEPTED ? CLIENT_ACCEPTED : CLIENT_REJECTED;
}

static err_t cliente_conectado(void *arg, struct tcp_pcb *tpcb, err_t err)
{
  (void)arg;
  (void)tpcb;
  if (err == ERR_OK)
  {
    evConectado = 1;
  }
  return ERR_OK;
}

static err_t cliente_recv(void *arg, struct tcp_pcb *tpcb, struct pbuf *p, err_t err)
{
  (void)arg;
  if (p == NULL)
  {
    evCerradoRemoto = 1; /* el servidor cerró la conexión */
    return ERR_OK;
  }
  if (err != ERR_OK)
  {
    pbuf_free(p);
    return err;
  }
  for (struct pbuf *q = p; q != NULL; q = q->next)
  {
    const uint8_t *datos = (const uint8_t *)q->payload;
    for (uint16_t i = 0; i < q->len; i++)
    {
      if (respLen < APP_FRAME_SIZE)
      {
        respuesta[respLen++] = datos[i];
      }
      else
      {
        evProtocolo = 1; /* más de una trama de respuesta */
      }
    }
  }
  tcp_recved(tpcb, p->tot_len);
  pbuf_free(p);
  return ERR_OK;
}

static void cliente_err(void *arg, err_t err)
{
  (void)arg;
  (void)err;
  conexion = NULL; /* lwIP ya liberó el PCB */
  evError = 1;
}

/* [BOTÓN] ================================================================ */
/* ------------------ Máquina de estados (patrón 3_C_M7) --------------------*/
stateMachine_t fcn_REPOSO(void)
{
  stateMachine_t returnValue = st_PANIC; //just in case
  returnValue = st_REPOSO;
  if (pulsacion)
  {
    pulsacion = 0;
    if (cliente_conectar())
    {
      returnValue = st_CONECTANDO;
    }
  }
  return returnValue;
}

stateMachine_t fcn_CONECTANDO(void)
{
  stateMachine_t returnValue = st_PANIC; //just in case
  if (evError)
  {
    cliente_resultado(CLIENT_TCP_ERROR);
    returnValue = st_REPOSO;
  }
  else if (evConectado)
  {
    client_result = CLIENT_WAITING;
    faseDesde = HAL_GetTick();
    returnValue = st_ENVIANDO;
  }
  else if ((HAL_GetTick() - faseDesde) >= APP_CONNECT_MS)
  {
    cliente_abortar(CLIENT_TIMEOUT);
    returnValue = st_REPOSO;
  }
  else
  {
    returnValue = st_CONECTANDO;
  }
  return returnValue;
}

stateMachine_t fcn_ENVIANDO(void)
{
  stateMachine_t returnValue = st_PANIC; //just in case
  if (evError)
  {
    cliente_resultado(CLIENT_TCP_ERROR);
    returnValue = st_REPOSO;
  }
  else if (tcp_sndbuf(conexion) >= APP_FRAME_SIZE)
  {
    err_t error = tcp_write(conexion, peticion, APP_FRAME_SIZE, TCP_WRITE_FLAG_COPY);
    if (error == ERR_OK)
    {
      error = tcp_output(conexion);
    }
    if (error == ERR_OK)
    {
      returnValue = st_ESPERANDO;
    }
    else if (error == ERR_MEM)
    {
      returnValue = st_ENVIANDO;
    }
    else
    {
      cliente_abortar(CLIENT_TCP_ERROR);
      returnValue = st_REPOSO;
    }
  }
  else if ((HAL_GetTick() - faseDesde) >= APP_RESPONSE_MS)
  {
    cliente_abortar(CLIENT_TIMEOUT);
    returnValue = st_REPOSO;
  }
  else
  {
    returnValue = st_ENVIANDO;
  }
  return returnValue;
}

stateMachine_t fcn_ESPERANDO(void)
{
  stateMachine_t returnValue = st_PANIC; //just in case
  if (evError)
  {
    cliente_resultado(CLIENT_TCP_ERROR);
    returnValue = st_REPOSO;
  }
  else if (evProtocolo)
  {
    cliente_abortar(CLIENT_PROTOCOL_ERROR);
    returnValue = st_REPOSO;
  }
  else if (respLen == APP_FRAME_SIZE)
  {
    clientStatus_t estado = cliente_validar();
    if (estado == CLIENT_PROTOCOL_ERROR)
    {
      cliente_abortar(estado);
      returnValue = st_REPOSO;
    }
    else
    {
      cliente_resultado(estado);
      faseDesde = HAL_GetTick();
      returnValue = st_CERRANDO;
    }
  }
  else if (evCerradoRemoto)
  {
    cliente_abortar(CLIENT_TCP_ERROR);
    returnValue = st_REPOSO;
  }
  else if ((HAL_GetTick() - faseDesde) >= APP_RESPONSE_MS)
  {
    cliente_abortar(CLIENT_TIMEOUT);
    returnValue = st_REPOSO;
  }
  else
  {
    returnValue = st_ESPERANDO;
  }
  return returnValue;
}

stateMachine_t fcn_CERRANDO(void)
{
  stateMachine_t returnValue = st_PANIC; //just in case
  if (evError || conexion == NULL)
  {
    conexion = NULL;
    returnValue = st_REPOSO;
  }
  else
  {
    /* Tras un tcp_close() correcto el PCB es de lwIP y puede liberarse ya */
    tcp_recv(conexion, NULL);
    tcp_err(conexion, NULL);
    if (tcp_close(conexion) == ERR_OK)
    {
      conexion = NULL;
      returnValue = st_REPOSO;
    }
    else if ((HAL_GetTick() - faseDesde) >= APP_CLOSE_MS)
    {
      tcp_abort(conexion);
      conexion = NULL;
      returnValue = st_REPOSO;
    }
    else
    {
      tcp_err(conexion, cliente_err);
      returnValue = st_CERRANDO; /* ERR_MEM: se reintenta */
    }
  }
  return returnValue;
}

stateMachine_t fcn_PANIC(void)
{
  printf("Cliente: estado invalido tras %d\r\n", last_st);
  if (conexion != NULL)
  {
    cliente_abortar(CLIENT_TCP_ERROR);
  }
  pulsacion = 0;
  return st_REPOSO;
}

void Run_StateMachine(void)
{
  stateMachine_t siguiente;
  switch (sm)
  {
    case st_REPOSO:
      siguiente = fcn_REPOSO();
      break;
    case st_CONECTANDO:
      siguiente = fcn_CONECTANDO();
      break;
    case st_ENVIANDO:
      siguiente = fcn_ENVIANDO();
      break;
    case st_ESPERANDO:
      siguiente = fcn_ESPERANDO();
      break;
    case st_CERRANDO:
      siguiente = fcn_CERRANDO();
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
  MX_TIM2_Init();
  MX_I2C4_Init();
  MX_LWIP_Init();
  /* USER CODE BEGIN 2 */
  /* [BOTÓN] */
  BSP_PB_Init(BUTTON_USER, BUTTON_MODE_GPIO);
  /* [SENSOR] arranca TIM2 (1 us por cuenta) y arma el sensor */
  if (HAL_TIM_Base_Start(&htim2) != HAL_OK)
  {
    Error_Handler();
  }
  sensor.armado = 1;
  ultimoDisparo = HAL_GetTick() - PROX_PERIOD_MS;
  /* [BOTÓN] estado inicial del antirrebote y mensaje de arranque */
  entradaEstable = entradaCandidata = boton_pulsado();
  candidataDesde = HAL_GetTick();
  printf("\r\nCliente 192.168.77.1 (MAC 02:00:00:00:77:01) -> 192.168.77.2:%u\r\n", APP_PORT);
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    /* [BOTÓN] superloop: red -> entradas -> máquina de estados */
    MX_LWIP_Process();
    entrada_actualizar();
    Run_StateMachine();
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
  * @brief TIM2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_TIM2_Init(void)
{

  /* USER CODE BEGIN TIM2_Init 0 */

  /* USER CODE END TIM2_Init 0 */

  TIM_ClockConfigTypeDef sClockSourceConfig = {0};
  TIM_MasterConfigTypeDef sMasterConfig = {0};

  /* USER CODE BEGIN TIM2_Init 1 */

  /* USER CODE END TIM2_Init 1 */
  htim2.Instance = TIM2;
  htim2.Init.Prescaler = 107;
  htim2.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim2.Init.Period = 4294967295;
  htim2.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim2.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_Base_Init(&htim2) != HAL_OK)
  {
    Error_Handler();
  }
  sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
  if (HAL_TIM_ConfigClockSource(&htim2, &sClockSourceConfig) != HAL_OK)
  {
    Error_Handler();
  }
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim2, &sMasterConfig) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN TIM2_Init 2 */

  /* USER CODE END TIM2_Init 2 */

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
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOG_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();
  __HAL_RCC_GPIOJ_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(TRIG_GPIO_Port, TRIG_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin : TRIG_Pin */
  GPIO_InitStruct.Pin = TRIG_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(TRIG_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : ECHO_Pin */
  GPIO_InitStruct.Pin = ECHO_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLDOWN;
  HAL_GPIO_Init(ECHO_GPIO_Port, &GPIO_InitStruct);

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
