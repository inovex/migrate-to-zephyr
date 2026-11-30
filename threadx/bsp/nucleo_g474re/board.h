/*
 * Minimal board support for the NUCLEO-G474RE.
 *
 * RTOS-agnostic on purpose: the same BSP is used by the bare-metal, FreeRTOS
 * and ThreadX variants of the demo application.
 *
 *   LD2 (green user LED)  : PA5
 *   ST-LINK virtual COM   : LPUART1, PA2 (TX) / PA3 (RX), 115200 8N1
 *   I2C (Arduino header)  : I2C1, PB8 = SCL (D15) / PB9 = SDA (D14), 400 kHz
 */
#ifndef BOARD_H
#define BOARD_H

#include <stdbool.h>
#include <stddef.h>

#include "stm32g4xx_hal.h"

#ifndef BOARD_NAME
#define BOARD_NAME "NUCLEO-G474RE"
#endif

/* HAL_Init(), 170 MHz system clock, LED GPIO and console UART. */
void board_init(void);

void board_led_set(bool on);
void board_led_toggle(void);

/* Blocking write to the console UART. Used by printf() via _write(). */
void board_console_write(const char *buf, size_t len);

/*
 * I2C1 on the Arduino header. Not set up by board_init(): call
 * board_i2c_init() once before using the bus.
 *
 * Register access in the usual sensor style: write the register address,
 * then read/write `len` bytes. Blocking (polling, the CPU busy-waits for the
 * whole transfer). Not thread-safe: one user at a time.
 * Return 0 on success, -1 on error (NACK, bus error, timeout).
 */
int board_i2c_init(void);
int board_i2c_read_regs(uint8_t addr, uint8_t reg, uint8_t *buf, size_t len);
int board_i2c_write_regs(uint8_t addr, uint8_t reg, const uint8_t *buf, size_t len);

/* Free-running CPU cycle counter (DWT->CYCCNT, 170 MHz), enabled by board_init(). */
static inline uint32_t board_cycles(void)
{
    return DWT->CYCCNT;
}

#endif /* BOARD_H */
