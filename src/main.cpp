#include "main.h"
#include "math.h"
#include "stdio.h"
#include "TP.hpp"
#include "7Seg.h"                          // 7-Segment-Bibliothek einbinden
#include "cmsis_os.h"

ADC_HandleTypeDef hadc1;                   // ADC1-Handle
UART_HandleTypeDef huart2;                 // UART2-Handle (Virtual COM Port)

void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_ADC1_Init(void);
static void MX_USART2_UART_Init(void);

extern "C" int _write(int file, char *ptr, int len) {
    HAL_UART_Transmit(&huart2, (uint8_t *)ptr, len, 100); // printf ueber UART2 senden
    return len;
}

void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin) {
    static uint32_t last_interrupt_time = 0; // Letzter gueltiger Interrupt-Zeitpunkt
    uint32_t current_time = HAL_GetTick(); // Aktuelle Systemzeit in ms

    if (GPIO_Pin == GPIO_PIN_1) {
        if (current_time - last_interrupt_time > 50) { // 50 ms Entprellzeit
            HAL_GPIO_TogglePin(GPIOA, D1_Pin); // Status-LED D1 umschalten
            last_interrupt_time = current_time;
        }
    }
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  if (htim->Instance == TIM10) { // TIM10 als "Timebase Source" (statt SysTick -> FreeRTOS)
    HAL_IncTick();
  }
}

uint16_t Read_ADC_PA0(void) {
    uint16_t adc_val = 0;                  // Messwert-Puffer
    HAL_ADC_Start(&hadc1);                 // Einzelmessung starten
    if (HAL_ADC_PollForConversion(&hadc1, 10) == HAL_OK) { // Auf Wandlung warten
        adc_val = (uint16_t)HAL_ADC_GetValue(&hadc1); // 12-Bit-Ergebnis auslesen
    }
    HAL_ADC_Stop(&hadc1);                  // ADC stoppen
    return adc_val;
}

int main(void)
{
  HAL_Init();                              // HAL initialisieren
  SystemClock_Config();                    // Systemtakt (84 MHz) konfigurieren
  MX_GPIO_Init();                          // GPIOs inkl. 7-Segment-Pins initialisieren
  MX_ADC1_Init();                          // ADC1 (PA0) initialisieren
  MX_USART2_UART_Init();                   // UART2 (921600 Baud) initialisieren

  uint16_t adc_raw = 0;                    // Aktueller ADC-Rohwert
  uint8_t A2_old_state = 1;                // Vorzustand Taster A2 (Aktiv-Low)
  uint8_t A3_old_state = 1;                // Vorzustand Taster A3 (Aktiv-Low)
  float filter_coeff = 0.020f;             // Startwert fuer Filterkoeffizient alpha
  TP_1O filter(filter_coeff);              // Tiefpassfilter 1. Ordnung anlegen

  while (1)
  {
      adc_raw = Read_ADC_PA0();            // Analogwert an PA0 einlesen
      filter.calc(static_cast<float>(adc_raw)); // Filterausgang berechnen

      if ((HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_4) == 0) && (A2_old_state == 1)) {
        filter_coeff -= 0.010f;            // alpha um 0.010 senken
        filter.alpha(filter_coeff);        // Neuen alpha-Wert pruefen/setzen
        filter_coeff = filter.alpha();     // Gueltigen Wert zuruecklesen
      }
      if ((HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_0) == 0) && (A3_old_state == 1)) {
        filter_coeff += 0.010f;            // alpha um 0.010 erhoehen
        filter.alpha(filter_coeff);        // Neuen alpha-Wert pruefen/setzen
        filter_coeff = filter.alpha();     // Gueltigen Wert zuruecklesen
      }

      A2_old_state = HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_4); // Flankenerkennung Taster A2
      A3_old_state = HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_0); // Flankenerkennung Taster A3

      //WriteFloatToSegment(filter.alpha()); // alpha (z. B. 0.020) auf 7-Segment anzeigen
      WriteIntToSegment(-42,0);
      // HAL_Delay(50);
      vTaskDelay(pdMS_TO_TICKS(50));

      printf("%u,%d\n", adc_raw, static_cast<int>(filter.y)); // Rohwert & Filterwert per UART
  }
}

void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  __HAL_RCC_PWR_CLK_ENABLE();              // Power-Clock aktivieren
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE2); // Spannungsskala Scale 2

  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI; // Interner HSI-Oszillator
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON; // PLL aktivieren
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = 16;
  RCC_OscInitStruct.PLL.PLLN = 336;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV4;
  RCC_OscInitStruct.PLL.PLLQ = 7;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK; // SYSCLK auf PLL
  RCC_ClkInitStruct.AHBCLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }
}

static void MX_ADC1_Init(void)
{
  ADC_ChannelConfTypeDef sConfig = {0};

  hadc1.Instance = ADC1;                   // ADC1-Instanz
  hadc1.Init.ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV4;
  hadc1.Init.Resolution = ADC_RESOLUTION_12B; // 12-Bit-Aufloesung (0..4095)
  hadc1.Init.ScanConvMode = DISABLE;
  hadc1.Init.ContinuousConvMode = DISABLE; // Einzelwandlung per Software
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

  sConfig.Channel = ADC_CHANNEL_0;         // Kanal 0 = PA0
  sConfig.Rank = 1;
  sConfig.SamplingTime = ADC_SAMPLETIME_84CYCLES; // Abtastzeit 84 Zyklen
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }
}

static void MX_USART2_UART_Init(void)
{
  huart2.Instance = USART2;                // USART2-Instanz
  huart2.Init.BaudRate = 921600;           // Baudrate 921600 bps
  huart2.Init.WordLength = UART_WORDLENGTH_8B;
  huart2.Init.StopBits = UART_STOPBITS_1;
  huart2.Init.Parity = UART_PARITY_NONE;
  huart2.Init.Mode = UART_MODE_TX_RX;      // Senden und Empfangen
  huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart2.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart2) != HAL_OK)
  {
    Error_Handler();
  }
}

static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};

  __HAL_RCC_GPIOC_CLK_ENABLE();            // GPIOC-Takt einschalten
  __HAL_RCC_GPIOH_CLK_ENABLE();            // GPIOH-Takt einschalten
  __HAL_RCC_GPIOA_CLK_ENABLE();            // GPIOA-Takt einschalten
  __HAL_RCC_GPIOB_CLK_ENABLE();            // GPIOB-Takt einschalten

  HAL_GPIO_WritePin(D1_GPIO_Port, D1_Pin, GPIO_PIN_RESET); // LED D1 initial aus

  GPIO_InitStruct.Pin = S1_Pin;            // Interrupt-Eingang PA1
  GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(S1_GPIO_Port, &GPIO_InitStruct);

  GPIO_InitStruct.Pin = GPIO_PIN_4;        // Taster A2 (PA4) mit Pull-Up
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  GPIO_InitStruct.Pin = GPIO_PIN_0;        // Taster A3 (PB0) mit Pull-Up
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  GPIO_InitStruct.Pin = D1_Pin;            // LED D1 (PA5) als Ausgang
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(D1_GPIO_Port, &GPIO_InitStruct);

  GPIO_InitStruct.Pin = GPIO_PIN_7;        // Zusatzausgang PA7
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  GPIO_InitStruct.Pin = SEG_SDI_Pin | SEG_SFT_Pin; // 7-Segment SDI & SFT als Ausgang
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  GPIO_InitStruct.Pin = SEG_LAT_Pin;       // 7-Segment LAT als Ausgang
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  HAL_NVIC_SetPriority(EXTI1_IRQn, 2, 0);  // Interrupt-Prioritaet EXTI1
  HAL_NVIC_EnableIRQ(EXTI1_IRQn);         // EXTI1 im NVIC freigeben
}

void Error_Handler(void)
{
  __disable_irq();                         // Interrupts sperren
  while (1)
  {
  }
}
