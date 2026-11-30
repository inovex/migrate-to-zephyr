/*
 * 03_i2c_bme680 - ThreadX
 *
 * Task A triggers a forced BME680 measurement every ENV_PERIOD_MS, sleeps
 * while the gas heater runs (~200 ms), reads the result and sends it by
 * value through a message queue. Task B smooths it, derives dew point,
 * altitude, pressure trend and a gas-based air quality value, and prints
 * one line per sample.
 *
 * Sensor driver: Bosch BME68x SensorAPI + apps/common/bme680_port.c on top
 * of the BSP's blocking I2C functions.
 */
#include <stdio.h>

#include "tx_api.h"

#include "board.h"
#include "bme680_port.h"
#include "env_proc.h"

/* ThreadX: lower number = higher priority (0..TX_MAX_PRIORITIES-1).
 * Stacks are provided by the application, sizes are in bytes. */
#define TASK_A_PRIORITY   5
#define TASK_B_PRIORITY   10
#define TASK_A_STACK_SIZE 2048
#define TASK_B_STACK_SIZE 3072

#define MS_TO_TICKS(ms) ((ULONG)(ms) * TX_TIMER_TICKS_PER_SECOND / 1000U)
#define TICKS_TO_MS(t)  ((ULONG)(t) * 1000U / TX_TIMER_TICKS_PER_SECOND)

#define QUEUE_LENGTH 4

/* ThreadX messages are 1, 2, 4, 8 or 16 ULONGs (32-bit words). */
#define SAMPLE_MSG_SIZE TX_8_ULONG
_Static_assert(sizeof(struct env_sample) == SAMPLE_MSG_SIZE * sizeof(ULONG),
               "struct env_sample must match a ThreadX message size");

static TX_THREAD task_a_thread;
static TX_THREAD task_b_thread;
static ULONG task_a_stack[TASK_A_STACK_SIZE / sizeof(ULONG)];
static ULONG task_b_stack[TASK_B_STACK_SIZE / sizeof(ULONG)];

static TX_QUEUE sample_queue; /* struct env_sample, by value: A -> B */
static ULONG sample_queue_storage[QUEUE_LENGTH * SAMPLE_MSG_SIZE];

/* Delay callback for the Bosch library: block the calling thread.
 * Round up to whole ticks, +1 because the current tick is already running. */
static void delay_us(uint32_t us, void *intf_ptr)
{
    (void)intf_ptr;
    tx_thread_sleep(MS_TO_TICKS((us + 999U) / 1000U) + 1U);
}

static VOID task_a(ULONG arg)
{
    ULONG next_wake;
    struct env_sample s = {0};
    uint32_t wait_ms;
    int addr;

    (void)arg;

    /* Task B only prints once samples arrive, so A may print here
     * (ThreadX has no newlib reentrancy hook). */
    while ((addr = bme680_port_init(delay_us)) < 0) {
        printf("BME680 not found (%d), retrying\n", addr);
        tx_thread_sleep(MS_TO_TICKS(ENV_PERIOD_MS));
    }
    printf("BME680 at 0x%02x\n", addr);

    next_wake = tx_time_get();
    for (uint32_t seq = 0;; seq++) {
        /* ThreadX has no "delay until": sleep relative to an absolute
         * deadline so the period does not drift. */
        next_wake += MS_TO_TICKS(ENV_PERIOD_MS);
        ULONG now = tx_time_get();
        if ((LONG)(next_wake - now) > 0) {
            tx_thread_sleep(next_wake - now);
        }

        /* On errors skip the sample: B counts the gap in `seq`. */
        s.t_ms = TICKS_TO_MS(tx_time_get());
        if (bme680_port_trigger(&wait_ms) != 0) {
            continue;
        }

        /* The gas heater runs ~200 ms: sleep, other threads get the CPU. */
        tx_thread_sleep(MS_TO_TICKS(wait_ms) + 1U);

        if (bme680_port_read(&s) != 0) {
            continue;
        }
        s.seq = seq;
        s.meas_ms = TICKS_TO_MS(tx_time_get()) - s.t_ms;

        /* Never block the sampler: if B falls behind, drop the sample. */
        (void)tx_queue_send(&sample_queue, &s, TX_NO_WAIT);
    }
}

static VOID task_b(ULONG arg)
{
    struct env_proc proc;
    struct env_sample s;
    char line[200];

    (void)arg;
    env_init(&proc);

    for (;;) {
        tx_queue_receive(&sample_queue, &s, TX_WAIT_FOREVER);

        env_add(&proc, &s);
        env_report(&proc, line, sizeof(line));
        printf("%s\n", line);
        board_led_toggle();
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
    printf("03_i2c_bme680: ThreadX %d.%d.%d on %s\n",
           THREADX_MAJOR_VERSION, THREADX_MINOR_VERSION, THREADX_PATCH_VERSION, BOARD_NAME);

    if (board_i2c_init() != 0) {
        printf("I2C init failed\n");
    }

    /* Never returns. */
    tx_kernel_enter();

    for (;;) {
    }
}
