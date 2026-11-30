/*
 * Glue between FreeRTOS, the ST HAL and the BSP.
 */
#include "FreeRTOS.h"
#include "task.h"

#include "board.h"

/* Provided by portable/GCC/ARM_CM4F/port.c */
extern void xPortSysTickHandler(void);

/*
 * SysTick drives both the HAL time base (HAL_GetTick/HAL_Delay) and, once the
 * scheduler runs, the FreeRTOS tick. Both run at 1 kHz.
 */
void SysTick_Handler(void)
{
    HAL_IncTick();
    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED) {
        xPortSysTickHandler();
    }
}

void vApplicationMallocFailedHook(void)
{
    configASSERT(0);
}

void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    (void)name;
    configASSERT(0);
}
