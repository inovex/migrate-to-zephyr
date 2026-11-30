/*
 * 01_semaphore - bare-metal
 *
 * Cooperative super loop: Task A and Task B are run-to-completion functions
 * that take turns in main().
 *
 *   Task A is time-triggered: every SAMPLE_PERIOD_MS it reads the (simulated)
 *   sensor, stores the sample in `latest` and sets the `sample_ready` flag.
 *   Task B is event-triggered: when the flag is set it consumes `latest` and
 *   updates the statistics.
 *
 * The flag plays the role of the RTOS semaphore. No mutex is needed: the
 * tasks never preempt each other, so `latest` is never accessed concurrently.
 * (Neither is the flag, so it does not need to be volatile either - only
 * main() touches it.)
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "board.h"
#include "sensor.h"

static bool sample_ready; /* "semaphore": A -> B */
static struct sample latest;

/* Without an RTOS the application owns SysTick: it only drives the HAL tick. */
void SysTick_Handler(void)
{
    HAL_IncTick();
}

static void task_a(void)
{
    static uint32_t seq;

    sensor_read(&latest, seq++, HAL_GetTick());
#ifdef CONFIG_APP_MEASURE_LATENCY
    latest.t_cycles = board_cycles();
#endif
    sample_ready = true;
}

static void task_b(void)
{
    static struct stats st;
    static bool initialized;
    char line[96];

    if (!initialized) {
        stats_init(&st);
        initialized = true;
    }

#ifdef CONFIG_APP_MEASURE_LATENCY
    stats_add_latency(&st, board_cycles() - latest.t_cycles);
#endif
    stats_add(&st, &latest);

    if (stats_report(&st, line, sizeof(line))) {
        printf("%s\n", line);
        board_led_toggle();
    }
}

int main(void)
{
    uint32_t next_wake;

    board_init();
    printf("01_semaphore: bare-metal on %s\n", BOARD_NAME);

    next_wake = HAL_GetTick() + SAMPLE_PERIOD_MS;
    for (;;) {
        /* Task A: time-triggered. Fixed-rate deadline, no drift. */
        if ((int32_t)(HAL_GetTick() - next_wake) >= 0) {
            next_wake += SAMPLE_PERIOD_MS;
            task_a();
        }

        /* Task B: event-triggered. */
        if (sample_ready) {
            sample_ready = false;
            task_b();
        }

        /* Sleep until the next interrupt (SysTick wakes us every 1 ms). */
        __WFI();
    }
}
