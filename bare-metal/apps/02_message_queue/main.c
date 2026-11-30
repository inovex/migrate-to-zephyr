/*
 * 02_message_queue - bare-metal
 *
 * Cooperative super loop: Task A and Task B are run-to-completion functions
 * that take turns in main().
 *
 *   Task A is time-triggered: every SAMPLE_PERIOD_MS it reads the (simulated)
 *   sensor and puts the sample into a ring buffer.
 *   Task B is event-triggered: it runs once for every sample in the buffer.
 *
 * The ring buffer plays the role of the RTOS message queue. No locking is
 * needed because producer and consumer never preempt each other.
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "board.h"
#include "sensor.h"

#define QUEUE_LENGTH 8 /* power of two, so head/tail can wrap freely */

/* "Message queue": A -> B, samples by value. */
static struct {
    struct sample buf[QUEUE_LENGTH];
    uint32_t head; /* total samples written */
    uint32_t tail; /* total samples read */
} sample_queue;

static bool queue_put(const struct sample *s)
{
    if (sample_queue.head - sample_queue.tail == QUEUE_LENGTH) {
        return false; /* full */
    }
    sample_queue.buf[sample_queue.head % QUEUE_LENGTH] = *s;
    sample_queue.head++;
    return true;
}

static bool queue_get(struct sample *s)
{
    if (sample_queue.head == sample_queue.tail) {
        return false; /* empty */
    }
    *s = sample_queue.buf[sample_queue.tail % QUEUE_LENGTH];
    sample_queue.tail++;
    return true;
}

/* Without an RTOS the application owns SysTick: it only drives the HAL tick. */
void SysTick_Handler(void)
{
    HAL_IncTick();
}

static void task_a(void)
{
    static uint32_t seq;
    struct sample s;

    sensor_read(&s, seq++, HAL_GetTick());
#ifdef CONFIG_APP_MEASURE_LATENCY
    s.t_cycles = board_cycles();
#endif

    /* If B falls behind, drop the sample. B notices the gap in `seq`. */
    (void)queue_put(&s);
}

static void task_b(const struct sample *s)
{
    static struct stats st;
    static bool initialized;
    char line[96];

    if (!initialized) {
        stats_init(&st);
        initialized = true;
    }

#ifdef CONFIG_APP_MEASURE_LATENCY
    stats_add_latency(&st, board_cycles() - s->t_cycles);
#endif
    stats_add(&st, s);

    if (stats_report(&st, line, sizeof(line))) {
        printf("%s\n", line);
        board_led_toggle();
    }
}

int main(void)
{
    uint32_t next_wake;
    struct sample s;

    board_init();
    printf("02_message_queue: bare-metal on %s\n", BOARD_NAME);

    next_wake = HAL_GetTick() + SAMPLE_PERIOD_MS;
    for (;;) {
        /* Task A: time-triggered. Fixed-rate deadline, no drift. */
        if ((int32_t)(HAL_GetTick() - next_wake) >= 0) {
            next_wake += SAMPLE_PERIOD_MS;
            task_a();
        }

        /* Task B: event-triggered, once per queued sample. */
        while (queue_get(&s)) {
            task_b(&s);
        }

        /* Sleep until the next interrupt (SysTick wakes us every 1 ms). */
        __WFI();
    }
}
