/*
 * Hello World - bare-metal on NUCLEO-G474RE
 *
 * Prints a greeting on the ST-LINK virtual COM port (115200 8N1) and blinks
 * LD2 from a classic tick-driven super loop.
 */
#include <stdint.h>
#include <stdio.h>

#include "board.h"

#define BLINK_PERIOD_MS 500U

/* Without an RTOS the application owns SysTick: it only drives the HAL tick. */
void SysTick_Handler(void)
{
    HAL_IncTick();
}

int main(void)
{
    uint32_t last_blink;

    board_init();

    printf("Hello World! bare-metal on %s\n", BOARD_NAME);

    last_blink = HAL_GetTick();
    for (;;) {
        if (HAL_GetTick() - last_blink >= BLINK_PERIOD_MS) {
            last_blink += BLINK_PERIOD_MS;
            board_led_toggle();
        }

        /* Sleep until the next interrupt (SysTick wakes us every 1 ms). */
        __WFI();
    }
}
