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

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include <string.h>

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define BUTTON_DEBOUNCE_MS  25U
#define TELEMETRY_PERIOD_MS 100U // ช่วงเวลาระหว่างการรายงานสถานะตามรอบ (จะได้ไม่ spam เฉยๆ)

// 2 mode AUTO = 0, MANUAL = 1

#define MODE_AUTO            0U
#define MODE_MANUAL          1U

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
ADC_HandleTypeDef hadc1;

UART_HandleTypeDef huart2; // for debug
UART_HandleTypeDef huart6; // for ESP

/* USER CODE BEGIN PV */
static uint8_t rx_byte;
static char command_line[32];
static uint8_t command_length;
static uint8_t command_discard;
static volatile uint8_t command_ready;
#define DARK_RAW_IS_LOW  0U

// threshold สำหรับ on/off LED ตอนนี้คือ 3800 
#define LIGHT_ON_BELOW   3800U
#define LIGHT_OFF_ABOVE  3800U

static volatile uint32_t light_raw = 0U;
static uint8_t light_on = 0U;
static uint8_t brightness = 100U;
static uint8_t red = 100U; // default คือ red
static uint8_t green = 0U;
static uint8_t mode = MODE_AUTO;
static GPIO_PinState button_sample = GPIO_PIN_SET;
static GPIO_PinState button_stable = GPIO_PIN_SET;
static uint32_t button_changed_at = 0U;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART2_UART_Init(void);
static void MX_ADC1_Init(void);
static void MX_USART6_UART_Init(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
static void ApplyLight(void)
{
  // คำนวณว่าแต่ละสี เปิดนานแค่ไหนในแต่ละรอบ PWM
  if (mode == MODE_MANUAL && brightness == 0U) light_on = 0U;
  const uint32_t level = light_on ? (mode == MODE_AUTO ? 100U : brightness) * 10U : 0U;
  TIM3->CCR1 = level * red / 100U;
  TIM3->CCR2 = level * green / 100U;
  TIM3->CCR3 = level * (100U - red - green) / 100U;
}

static void InitLedPwm(void)
{
  // เตรียมขา LED และเริ่มจับเวลา
  GPIO_InitTypeDef gpio = {0};
  gpio.Pin = LED_R_Pin | LED_G_Pin | LED_B_Pin;
  gpio.Mode = GPIO_MODE_AF_PP;
  gpio.Pull = GPIO_NOPULL;
  gpio.Speed = GPIO_SPEED_FREQ_LOW;
  gpio.Alternate = GPIO_AF2_TIM3;
  HAL_GPIO_Init(LED_R_GPIO_Port, &gpio);
  __HAL_RCC_TIM3_CLK_ENABLE();
  // APB1 is divided by two, so TIM3 runs at twice PCLK1 (84 MHz).
  TIM3->PSC = HAL_RCC_GetPCLK1Freq() * 2U / 1000000U - 1U; // ทุกๆ 1 micro-sec
  TIM3->ARR = 999U;
  TIM3->CCR1 = 0U;
  TIM3->CCR2 = 0U;
  TIM3->CCR3 = 0U;
  TIM3->CCMR1 = TIM_CCMR1_OC1M_1 | TIM_CCMR1_OC1M_2 | TIM_CCMR1_OC1PE;
  TIM3->CCMR1 |= TIM_CCMR1_OC2M_1 | TIM_CCMR1_OC2M_2 | TIM_CCMR1_OC2PE;
  TIM3->CCMR2 = TIM_CCMR2_OC3M_1 | TIM_CCMR2_OC3M_2 | TIM_CCMR2_OC3PE;
  TIM3->CCER = TIM_CCER_CC1E | TIM_CCER_CC2E | TIM_CCER_CC3E;
  TIM3->EGR = TIM_EGR_UG;
  TIM3->CR1 = TIM_CR1_ARPE | TIM_CR1_CEN;
}

static uint8_t ReadPercent(const char **input, uint8_t *result)
{
  // ใช้อ่าน brigtness, color (3 หลัก ) ไม่เกิน 100
  const char *start = *input;
  const char *p = start;
  unsigned int value = 0U;
  while (*p >= '0' && *p <= '9')
  {
    if (p - start >= 3) return 0U;
    value = value * 10U + (unsigned int)(*p++ - '0');
  }
  if (p == start || value > 100U) return 0U;
  *input = p;
  *result = (uint8_t)value;
  return 1U;
}

static const char *ApplyCommand(const char *command)
{
  // apply cmd จาก ESP

  // mode
  if (strcmp(command, "MODE AUTO") == 0)
  {
    mode = MODE_AUTO;
  }
  else if (strcmp(command, "MODE MANUAL") == 0)
  {
    mode = MODE_MANUAL;
  }
  // manual only สั่งเปิดปิดไฟ
  else if (strcmp(command, "POWER 0") == 0 || strcmp(command, "POWER 1") == 0)
  {
    if (mode != MODE_MANUAL) return "ERR MANUAL_REQUIRED\r\n";
    light_on = command[6] == '1';
    if (light_on && brightness == 0U) brightness = 100U;
  }
  // ปรับความสว่าง
  else if (strncmp(command, "BRIGHTNESS ", 11U) == 0)
  {
    const char *value = command + 11U;
    uint8_t percent;
    if (!ReadPercent(&value, &percent) || *value != '\0') return "ERR COMMAND\r\n";
    if (mode != MODE_MANUAL) return "ERR MANUAL_REQUIRED\r\n";
    brightness = percent;
    light_on = brightness > 0U;
  }
  // ปรับสี
  else if (strncmp(command, "COLOR ", 6U) == 0)
  {
    const char *value = command + 6U;
    uint8_t r, g;
    if (!ReadPercent(&value, &r) || *value++ != ' ' ||
        !ReadPercent(&value, &g) || *value != '\0' || r + g > 100U)
      return "ERR COMMAND\r\n";
    red = r;
    green = g;
  }
  else
  {
    return "ERR COMMAND\r\n";
  }
  ApplyLight();
  return "OK\r\n";
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *uart)
{
  // รับ cmd จาก ESP32 ทีละ byte ตัดด้วย  \n
  if (uart->Instance != USART6) return;

  // shortcut: one queued command, wait for its reply before sending another.
  if (command_ready)
  {
    command_discard = rx_byte != '\n';
  }
  else if (rx_byte == '\n')
  {
    command_line[command_length] = '\0';
    command_ready = command_discard ? 2U : (command_length != 0U);
    command_length = 0U;
    command_discard = 0U;
  }
  else if (rx_byte != '\r' && !command_discard)
  {
    if (rx_byte < 32U || rx_byte > 126U || command_length >= sizeof(command_line) - 1U)
      command_discard = 1U;
    else
      command_line[command_length++] = (char)rx_byte;
  }

  if (HAL_UART_Receive_IT(&huart6, &rx_byte, 1U) != HAL_OK) Error_Handler();
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *uart)
{
  // แจ้งข้อผิดพลาด
  if (uart->Instance != USART6) return;
  command_length = 0U;
  command_discard = 1U;
  command_ready = 0U;
  HAL_UART_AbortReceive(uart);
  if (HAL_UART_Receive_IT(&huart6, &rx_byte, 1U) != HAL_OK) Error_Handler();
}

static uint8_t ProcessCommand(void)
{
  // หยิบคำสั่งจาก buffer มาทำในลูปหลัก / ตัวเรียก  apply command
  if (!command_ready) return 0U;

  char command[sizeof(command_line)];
  HAL_NVIC_DisableIRQ(USART6_IRQn);
  const uint8_t ready = command_ready;
  memcpy(command, command_line, sizeof(command));
  command_ready = 0U;
  HAL_NVIC_EnableIRQ(USART6_IRQn);

  const char *reply = ready == 1U ? ApplyCommand(command) : "ERR LINE\r\n";
  HAL_UART_Transmit(&huart6, (uint8_t *)reply, (uint16_t)strlen(reply), 20U);
  return 1U;
}

static uint8_t UpdateButton(uint32_t now)
{
  // ปุ่มสลับ mode auto/manual
  const GPIO_PinState sample = HAL_GPIO_ReadPin(MODE_BUTTON_GPIO_Port, MODE_BUTTON_Pin);

  if (sample != button_sample)
  {
    button_sample = sample;
    button_changed_at = now;
  }

  if (button_sample == button_stable || now - button_changed_at < BUTTON_DEBOUNCE_MS)
  {
    return 0U;
  }

  button_stable = button_sample;
  if (button_stable == GPIO_PIN_RESET)
  {
    mode = (mode == MODE_AUTO) ? MODE_MANUAL : MODE_AUTO;
  }
  return 1U;
}

static uint8_t ReadLight(uint32_t *light_level)
{
  // อ่าน adc -> แปลงเป็น ligth level
  if (HAL_ADC_Start(&hadc1) != HAL_OK)
  {
    return 0U;
  }

  const HAL_StatusTypeDef result = HAL_ADC_PollForConversion(&hadc1, 10U);
  if (result == HAL_OK)
  {
    light_raw = HAL_ADC_GetValue(&hadc1);
    *light_level = DARK_RAW_IS_LOW ? light_raw : 4095U - light_raw;
  }
  HAL_ADC_Stop(&hadc1);
  return result == HAL_OK;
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
  MX_USART2_UART_Init();
  MX_ADC1_Init();
  MX_USART6_UART_Init();
  /* USER CODE BEGIN 2 */
  InitLedPwm();
  if (HAL_UART_Receive_IT(&huart6, &rx_byte, 1U) != HAL_OK) Error_Handler();
  uint32_t last_report = HAL_GetTick() - TELEMETRY_PERIOD_MS;

  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */
    /* USER CODE BEGIN 3 */
    const uint32_t now = HAL_GetTick();
    const uint8_t button_changed = UpdateButton(now);
    const uint8_t command_changed = ProcessCommand();

    if (button_changed || command_changed || now - last_report >= TELEMETRY_PERIOD_MS)
    {
      last_report = now;
      uint32_t light_level = 0U;
      const uint8_t light_valid = ReadLight(&light_level); // อ่าน adc, light level

      // ปรับไฟ mode ตาม threshold
      if (light_valid && mode == MODE_AUTO)
      {
        if (light_level < LIGHT_ON_BELOW)
        {
          light_on = 1U;
        }
        else if (light_level > LIGHT_OFF_ABOVE)
        {
          light_on = 0U;
        }
      }

      ApplyLight();

      // เอาไว้ Debug บน uart เฉยๆ + ส่งไปให้ ESP
      const char *button_status = button_stable == GPIO_PIN_RESET ? "PRESSED" : "RELEASED";
      const char *led_status = light_on ? "ON" : "OFF";
      char message[112];
      int length;
      if (light_valid)
      {
        length = snprintf(message, sizeof(message),
                          "Mode=%u Button=%s Light=%lu/4095 ADC=%lu LED=%s Brightness=%u R=%u G=%u B=%u\r\n",
                          (unsigned int)mode, button_status,
                          (unsigned long)light_level, (unsigned long)light_raw, led_status,
                          (unsigned int)(mode == MODE_AUTO ? 100U : brightness),
                          (unsigned int)red, (unsigned int)green, (unsigned int)(100U - red - green));
      }
      else
      {
        length = snprintf(message, sizeof(message),
                          "Mode=%u Button=%s Light=ERR ADC=ERR LED=%s Brightness=%u R=%u G=%u B=%u\r\n",
                          (unsigned int)mode, button_status, led_status,
                          (unsigned int)(mode == MODE_AUTO ? 100U : brightness),
                          (unsigned int)red, (unsigned int)green, (unsigned int)(100U - red - green));
      }

      if (length > 0 && (size_t)length < sizeof(message))
      {
        HAL_UART_Transmit(&huart2, (uint8_t *)message, (uint16_t)length, 10U);
        HAL_UART_Transmit(&huart6, (uint8_t *)message, (uint16_t)length, 10U);
      }
    }

    HAL_Delay(1U);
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
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = 16;
  RCC_OscInitStruct.PLL.PLLN = 336;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV4;
  RCC_OscInitStruct.PLL.PLLQ = 4;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief ADC1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_ADC1_Init(void)
{

  /* USER CODE BEGIN ADC1_Init 0 */

  /* USER CODE END ADC1_Init 0 */

  ADC_ChannelConfTypeDef sConfig = {0};

  /* USER CODE BEGIN ADC1_Init 1 */

  /* USER CODE END ADC1_Init 1 */

  /** Configure the global features of the ADC (Clock, Resolution, Data Alignment and number of conversion)
  */
  hadc1.Instance = ADC1;
  hadc1.Init.ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV4;
  hadc1.Init.Resolution = ADC_RESOLUTION_12B;
  hadc1.Init.ScanConvMode = DISABLE;
  hadc1.Init.ContinuousConvMode = DISABLE;
  hadc1.Init.DiscontinuousConvMode = DISABLE;
  hadc1.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
  hadc1.Init.ExternalTrigConv = ADC_SOFTWARE_START;
  hadc1.Init.DataAlign = ADC_DATAALIGN_RIGHT;
  hadc1.Init.NbrOfConversion = 1;
  hadc1.Init.DMAContinuousRequests = DISABLE;
  hadc1.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
  if (HAL_ADC_Init(&hadc1) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure for the selected ADC regular channel its corresponding rank in the sequencer and its sample time.
  */
  sConfig.Channel = ADC_CHANNEL_0;
  sConfig.Rank = 1;
  sConfig.SamplingTime = ADC_SAMPLETIME_84CYCLES;
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN ADC1_Init 2 */

  /* USER CODE END ADC1_Init 2 */

}

/**
  * @brief USART2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART6_UART_Init(void)
{
  huart6.Instance = USART6;
  huart6.Init.BaudRate = 115200;
  huart6.Init.WordLength = UART_WORDLENGTH_8B;
  huart6.Init.StopBits = UART_STOPBITS_1;
  huart6.Init.Parity = UART_PARITY_NONE;
  huart6.Init.Mode = UART_MODE_TX_RX;
  huart6.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart6.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart6) != HAL_OK) Error_Handler();
}

static void MX_USART2_UART_Init(void)
{

  /* USER CODE BEGIN USART2_Init 0 */

  /* USER CODE END USART2_Init 0 */

  /* USER CODE BEGIN USART2_Init 1 */

  /* USER CODE END USART2_Init 1 */
  huart2.Instance = USART2;
  huart2.Init.BaudRate = 115200;
  huart2.Init.WordLength = UART_WORDLENGTH_8B;
  huart2.Init.StopBits = UART_STOPBITS_1;
  huart2.Init.Parity = UART_PARITY_NONE;
  huart2.Init.Mode = UART_MODE_TX_RX;
  huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart2.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART2_Init 2 */

  /* USER CODE END USART2_Init 2 */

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
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(LD2_GPIO_Port, LD2_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(LED_R_GPIO_Port, LED_R_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin : B1_Pin */
  GPIO_InitStruct.Pin = B1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_FALLING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(B1_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : LD2_Pin */
  GPIO_InitStruct.Pin = LD2_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(LD2_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : MODE_BUTTON_Pin */
  GPIO_InitStruct.Pin = MODE_BUTTON_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(MODE_BUTTON_GPIO_Port, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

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
