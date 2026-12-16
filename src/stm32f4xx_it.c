#include "main.h"
#include "stm32f4xx_it.h"

extern TIM_HandleTypeDef htim10;

void TIM1_UP_TIM10_IRQHandler(void)
{
  HAL_TIM_IRQHandler(&htim10);
}

void EXTI1_IRQHandler(void)
{
  HAL_GPIO_EXTI_IRQHandler(GPIO_PIN_1);
}

void NMI_Handler(void)
{
  while (1)
  {
  }
}

void HardFault_Handler(void)
{
  while (1)
  {
  }
}

void MemManage_Handler(void)
{
  while (1)
  {
  }
}

void BusFault_Handler(void)
{
  while (1)
  {
  }
}

void UsageFault_Handler(void)
{
  while (1)
  {
  }
}

/* removed - would collide with FreeRTOS port.c and cmsis_os2.c
void SVC_Handler(void)
{
}
*/

void DebugMon_Handler(void)
{
}

/* removed - would collide with FreeRTOS port.c and cmsis_os2.c
void PendSV_Handler(void)
{
}
void SysTick_Handler(void)
{
  HAL_IncTick();
} */
