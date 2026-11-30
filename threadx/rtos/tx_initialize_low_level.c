/*
 * ThreadX low-level initialisation for the NUCLEO-G474RE.
 *
 * C replacement for ports/cortex_m4/gnu/example_build/tx_initialize_low_level.S,
 * which is a template with a hard-coded 6 MHz clock and 100 Hz tick.
 *
 * _tx_initialize_low_level() is called by tx_kernel_enter() with interrupts
 * disabled, before tx_application_define().
 */
#include <stdbool.h>

#include "tx_api.h"
#include "tx_initialize.h"

#include "board.h"

/* Provided by ports/cortex_m4/gnu/src/tx_timer_interrupt.S */
extern VOID _tx_timer_interrupt(VOID);

static volatile bool tx_tick_enabled;

VOID _tx_initialize_low_level(VOID)
{
    extern uint8_t end; /* linker: first free RAM after .bss */

    __disable_irq();

    /* Handed to tx_application_define(). Not used by this app (all ThreadX
     * objects are statically allocated); newlib's heap also starts here. */
    _tx_initialize_unused_memory = &end;

    /* SysTick at TX_TIMER_TICKS_PER_SECOND. SysTick_Config() already ran in
     * HAL_Init() at 1 kHz, redo it here in case the tick rate differs. */
    SysTick_Config(SystemCoreClock / TX_TIMER_TICKS_PER_SECOND);

    /* Same priorities as the ThreadX reference port: PendSV (context switch)
     * and SVC lowest, SysTick just above. */
    NVIC_SetPriority(SVCall_IRQn, 15);
    NVIC_SetPriority(PendSV_IRQn, 15);
    NVIC_SetPriority(SysTick_IRQn, 4);

    tx_tick_enabled = true;
}

/*
 * SysTick drives both the HAL time base (HAL_GetTick/HAL_Delay) and, once
 * ThreadX is initialised, the ThreadX timer. Both run at 1 kHz.
 */
void SysTick_Handler(void)
{
    HAL_IncTick();
    if (tx_tick_enabled) {
        _tx_timer_interrupt();
    }
}
