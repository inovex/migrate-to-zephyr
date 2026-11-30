/*
 * 02_message_queue - ThreadX
 *
 * Task A wakes every SAMPLE_PERIOD_MS, reads the (simulated) sensor and sends
 * the sample by value through a message queue. Task B blocks on the queue and
 * updates the statistics. The queue both signals and carries the data, so no
 * shared variable and no mutex are needed.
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

#define QUEUE_LENGTH 8

/* ThreadX messages are 1, 2, 4, 8 or 16 ULONGs (32-bit words). */
#define SAMPLE_MSG_SIZE TX_4_ULONG
_Static_assert(sizeof(struct sample) == SAMPLE_MSG_SIZE * sizeof(ULONG),
               "struct sample must match a ThreadX message size");

static TX_THREAD task_a_thread;
static TX_THREAD task_b_thread;
static ULONG task_a_stack[TASK_A_STACK_SIZE / sizeof(ULONG)];
static ULONG task_b_stack[TASK_B_STACK_SIZE / sizeof(ULONG)];

static TX_QUEUE sample_queue; /* struct sample, by value: A -> B */
static ULONG sample_queue_storage[QUEUE_LENGTH * SAMPLE_MSG_SIZE];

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
#ifdef CONFIG_APP_MEASURE_LATENCY
        s.t_cycles = board_cycles();
#endif

        /* Never block the sampler: if B falls behind, drop the sample
         * (TX_QUEUE_FULL). B notices the gap in `seq` and counts it. */
        (void)tx_queue_send(&sample_queue, &s, TX_NO_WAIT);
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
        tx_queue_receive(&sample_queue, &s, TX_WAIT_FOREVER);
#ifdef CONFIG_APP_MEASURE_LATENCY
        stats_add_latency(&st, board_cycles() - s.t_cycles);
#endif

        stats_add(&st, &s);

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

    tx_queue_create(&sample_queue, "sample_queue", SAMPLE_MSG_SIZE,
                    sample_queue_storage, sizeof(sample_queue_storage));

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
    printf("02_message_queue: ThreadX %d.%d.%d on %s\n",
           THREADX_MAJOR_VERSION, THREADX_MINOR_VERSION, THREADX_PATCH_VERSION, BOARD_NAME);

    /* Never returns. */
    tx_kernel_enter();

    for (;;) {
    }
}
