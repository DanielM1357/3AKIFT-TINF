#include "main.h"
#include "stdio.h"
#include "TP.hpp"
#include "7Seg.h"                          // 7-Segment-Bibliothek einbinden
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

ADC_HandleTypeDef hadc1;                   // ADC1-Handle
UART_HandleTypeDef huart2;                 // UART2-Handle (Virtual COM Port)
QueueHandle_t xFilterQueue;                // Globales Handle für 1-Element-Mailbox
TP_1O filter(0.020f);                      // Tiefpassfilter 1. Ordnung GLOBAL anlegen

static void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_ADC1_Init(void);
static void MX_USART2_UART_Init(void);
uint16_t Read_ADC_PA0(void); // forward declaration

/* --- 1. DSP-Task (Hohe Priorität, exaktes Zeitraster) --- */
void Task_DSP(void *argument)
{
    TickType_t xLastWakeTime = xTaskGetTickCount();
    const TickType_t xPeriod = pdMS_TO_TICKS(10); // exakt 100 Hz Abtastrate

    while(1) {
        uint16_t adc_raw = Read_ADC_PA0();        // Analogwert an PA0 einlesen
        float adc_val = static_cast<float>(adc_raw);
        filter.calc(adc_val); // Filterausgang berechnen
        // xQueueOverwrite(xFilterQueue, &adc_raw); // so ist es falsch: uint16 (2 Byte) statt float (4 Byte) -> Müll empfangen
        xQueueOverwrite(xFilterQueue, &adc_val); // aktuellen Wert in die Mailbox schreiben (blockiert nie!)
        vTaskDelayUntil(&xLastWakeTime, xPeriod); // Absolutes Warten für konstante Abtastfrequenz ohne Drift
        // RTOS überschreibt xLastWakeTime intern bei jedem Task_DSP-Aufruf, schläft bis bis (xLastWakeTime + 10 ms)
    }
}

/* --- 2. Display-Task (Mittlere Priorität, flackerfreies Multiplexing) --- */
void Task_Display(void *argument)
{
    float valueToShow = 0.0f;
    uint8_t A2_old_state = 1;                // Vorzustand Taster A2 (Aktiv-Low)
    uint8_t A3_old_state = 1;                // Vorzustand Taster A3 (Aktiv-Low)    

    while(1) {
        uint8_t A2_act_state = HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_4);
        uint8_t A3_act_state = HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_0);
        if ((A2_act_state == 0) && (A2_old_state == 1)) { // Flankenerkennung Taster A2
          filter.alpha(filter.alpha() - 0.005f);        // alpha-Wert verringern
        }
        if ((A3_act_state == 0) && (A3_old_state == 1)) { // Flankenerkennung Taster A3
          filter.alpha(filter.alpha() + 0.005f);        // alpha-Wert vergroessern
        }
        A2_old_state = A2_act_state; 
        A3_old_state = A3_act_state;

        //xQueuePeek(xFilterQueue, &valueToShow, 0); // Aktuellsten Wert lesen, ohne ihn aus der Queue zu entfernen
        WriteFloatToSegment(filter.alpha()); // alpha (z. B. 0.020) auf 7-Segment anzeigen
        vTaskDelay(pdMS_TO_TICKS(10));  // Verzögerung 10 ms -> 1.) für old_state und 2.) für Display-Refresh
    }
}

/* --- 3. Serial-Task (Niedrige Priorität, darf blockieren) --- */
void Task_Serial(void *argument)
{
    float valueToPrint = 0.0f;

    while(1) {
        if (xQueuePeek(xFilterQueue, &valueToPrint, 0) == pdTRUE) {
            printf("%f,%f\r\n", valueToPrint, filter.y);
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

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

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim) {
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

int main(void) {
  HAL_Init();                              // HAL initialisieren
  SystemClock_Config();                    // Systemtakt (84 MHz) konfigurieren
  MX_GPIO_Init();                          // GPIOs inkl. 7-Segment-Pins initialisieren
  MX_ADC1_Init();                          // ADC1 (PA0) initialisieren
  MX_USART2_UART_Init();                   // UART2 initialisieren (9600 Baud) 

  // 1. Mailbox-Queue für genau 1 float anlegen
  xFilterQueue = xQueueCreate(1, sizeof(float));

  // 2. Tasks mit abgestuften Prioritäten erstellen (je höher xPriority, desto wichtiger)
  BaseType_t ok = pdPASS;
  ok &= xTaskCreate(Task_DSP,     "DSP",     256, NULL, 3, NULL);
  ok &= xTaskCreate(Task_Display, "Display", 256, NULL, 2, NULL);
  ok &= xTaskCreate(Task_Serial,  "Serial",  512, NULL, 1, NULL); //  512 * sizeof(StackType_t) = 2048 Byte auf STM32F4
  configASSERT(ok == pdPASS);
  // xTaskCreate(TaskFunction_t pxTaskCode, const char *pcName, uint16_t usStackDepth, void *pvParameters, UBaseType_t xPriority, TaskHandle_t *pxCreatedTask)

  // 3. Scheduler starten (kehrt nie zurück!)
  vTaskStartScheduler();  // pre-emptives Multitasking! ()

  while (1)   {
      printf("Ende Gelände!!!\n");    // Wird nie erreicht, solange genug Heap für die Tasks vorhanden ist
      // HAL_GPIO_TogglePin(GPIOA, D1_Pin); // Status-LED D1 umschalten
           
      // WriteIntToSegment(-42,0);
      // HAL_Delay(1);
      // vTaskDelay(pdMS_TO_TICKS(50));

      // printf("%u,%d\n", adc_raw, static_cast<int>(filter.y)); // Rohwert & Filterwert per UART

  }
}

void SystemClock_Config(void) {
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
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)   {
    Error_Handler();
  }

  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK; // SYSCLK auf PLL
  RCC_ClkInitStruct.AHBCLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)   {
    Error_Handler();
  }
}

static void MX_ADC1_Init(void) {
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
  if (HAL_ADC_Init(&hadc1) != HAL_OK)   {
    Error_Handler();
  }

  sConfig.Channel = ADC_CHANNEL_0;         // Kanal 0 = PA0
  sConfig.Rank = 1;
  sConfig.SamplingTime = ADC_SAMPLETIME_84CYCLES; // Abtastzeit 84 Zyklen
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)   {
    Error_Handler();
  }
}

static void MX_USART2_UART_Init(void) {
  huart2.Instance = USART2;                // USART2-Instanz
  huart2.Init.BaudRate = 9600;           // Baudrate 921600 bps
  huart2.Init.WordLength = UART_WORDLENGTH_8B;
  huart2.Init.StopBits = UART_STOPBITS_1;
  huart2.Init.Parity = UART_PARITY_NONE;
  huart2.Init.Mode = UART_MODE_TX_RX;      // Senden und Empfangen
  huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart2.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart2) != HAL_OK)   {
    Error_Handler();
  }
}

static void MX_GPIO_Init(void) {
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

void Error_Handler(void) {
  __disable_irq();                         // Interrupts sperren
  while (1)
  {
  }
}
