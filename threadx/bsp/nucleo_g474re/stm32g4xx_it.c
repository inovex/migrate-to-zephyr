/*
 * Cortex-M fault handlers.
 *
 * SVC_Handler, PendSV_Handler and SysTick_Handler are intentionally *not*
 * defined here: they belong to the RTOS (or, for bare-metal, to the app).
 */
#include "board.h"

void NMI_Handler(void)
{
    for (;;) {
    }
}

void HardFault_Handler(void)
{
    for (;;) {
    }
}

void MemManage_Handler(void)
{
    for (;;) {
    }
}

void BusFault_Handler(void)
{
    for (;;) {
    }
}

void UsageFault_Handler(void)
{
    for (;;) {
    }
}

void DebugMon_Handler(void)
{
}
