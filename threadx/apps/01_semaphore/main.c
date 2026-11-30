/*
 * 01_semaphore - ThreadX
 *
 * Task A wakes every SAMPLE_PERIOD_MS, reads the (simulated) sensor, stores
 * the sample in `latest` and signals Task B with a semaphore.
 * Task B waits for the signal, copies `latest` and updates the statistics.
 * A mutex protects `latest` against concurrent access.
 */
#include <stdio.h>

#include "tx_api.h"

#include "board.h"
#include "sensor.h"

/* ThreadX: lower number = higher priority (0..TX_MAX_PRIORITIES-1).
 * Stacks are provided by the application, sizes are in bytes. */
#define TASK_A_PRIORITY   5
#define TASK_B_PRIORITY   10
#define TASK_A_STACK_SIZE 1024
#define TASK_B_STACK_SIZE 2048

#define MS_TO_TICKS(ms) ((ULONG)(ms) * TX_TIMER_TICKS_PER_SECOND / 1000U)
#define TICKS_TO_MS(t)  ((ULONG)(t) * 1000U / TX_TIMER_TICKS_PER_SECOND)

static TX_THREAD task_a_thread;
static TX_THREAD task_b_thread;
static ULONG task_a_stack[TASK_A_STACK_SIZE / sizeof(ULONG)];
static ULONG task_b_stack[TASK_B_STACK_SIZE / sizeof(ULONG)];

static TX_SEMAPHORE sample_ready; /* counting semaphore, capped at 1: A -> B */
static TX_MUTEX latest_lock;      /* protects `latest` */
static struct sample latest;

static VOID task_a(ULONG arg)
{
    ULONG next_wake = tx_time_get();
    struct sample s;

    (void)arg;

    for (uint32_t seq = 0;; seq++) {
        /* ThreadX has no "delay until": sleep relative to an absolute
         * deadline so the period does not drift. */
        next_wake += MS_TO_TICKS(SAMPLE_PERIOD_MS);
        ULONG now = tx_time_get();
        if ((LONG)(next_wake - now) > 0) {
            tx_thread_sleep(next_wake - now);
        }

        sensor_read(&s, seq, TICKS_TO_MS(tx_time_get()));

        tx_mutex_get(&latest_lock, TX_WAIT_FOREVER);
        latest = s;
#ifdef CONFIG_APP_MEASURE_LATENCY
        latest.t_cycles = board_cycles();
#endif
        tx_mutex_put(&latest_lock);

        /* ThreadX only has counting semaphores; the ceiling makes this one
         * binary (TX_CEILING_EXCEEDED if B has not consumed the last one). */
        tx_semaphore_ceiling_put(&sample_ready, 1);
    }
}

static VOID task_b(ULONG arg)
{
    struct stats st;
    struct sample s;
    char line[96];

    (void)arg;
    stats_init(&st);

    for (;;) {
        tx_semaphore_get(&sample_ready, TX_WAIT_FOREVER);
#ifdef CONFIG_APP_MEASURE_LATENCY
        uint32_t woke = board_cycles();
#endif

        tx_mutex_get(&latest_lock, TX_WAIT_FOREVER);
        s = latest;
        tx_mutex_put(&latest_lock);

        stats_add(&st, &s);
#ifdef CONFIG_APP_MEASURE_LATENCY
        stats_add_latency(&st, woke - s.t_cycles);
#endif

        if (stats_report(&st, line, sizeof(line))) {
            printf("%s\n", line);
            board_led_toggle();
        }
    }
}

/* Called by tx_kernel_enter() to create the initial application objects. */
VOID tx_application_define(VOID *first_unused_memory)
{
    (void)first_unused_memory;

    tx_semaphore_create(&sample_ready, "sample_ready", 0);
    /* TX_INHERIT: enable priority inheritance (off by default in ThreadX). */
    tx_mutex_create(&latest_lock, "latest_lock", TX_INHERIT);

    tx_thread_create(&task_a_thread, "task_a", task_a, 0,
                     task_a_stack, sizeof(task_a_stack),
                     TASK_A_PRIORITY, TASK_A_PRIORITY, TX_NO_TIME_SLICE, TX_AUTO_START);
    tx_thread_create(&task_b_thread, "task_b", task_b, 0,
                     task_b_stack, sizeof(task_b_stack),
                     TASK_B_PRIORITY, TASK_B_PRIORITY, TX_NO_TIME_SLICE, TX_AUTO_START);
}

int main(void)
{
    board_init();
    printf("01_semaphore: ThreadX %d.%d.%d on %s\n",
           THREADX_MAJOR_VERSION, THREADX_MINOR_VERSION, THREADX_PATCH_VERSION, BOARD_NAME);

    /* Never returns. */
    tx_kernel_enter();

    for (;;) {
    }
}
