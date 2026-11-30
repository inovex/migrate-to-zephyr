/*
 * 02_message_queue - Zephyr
 *
 * Task A wakes every SAMPLE_PERIOD_MS, reads the (simulated) sensor and sends
 * the sample by value through a message queue. Task B blocks on the queue and
 * updates the statistics. The queue both signals and carries the data, so no
 * shared variable and no mutex are needed.
 */
#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/timing/timing.h>
#include <zephyr/version.h>

#include "sensor.h"

/* Zephyr: lower number = higher priority; negative = cooperative.
 * Stack sizes are in bytes. */
#define TASK_A_PRIORITY   5
#define TASK_B_PRIORITY   7
#define TASK_A_STACK_SIZE 1024
#define TASK_B_STACK_SIZE 2048

#define QUEUE_LENGTH 8

/* The LED comes from the board's devicetree, not from board code. */
static const struct gpio_dt_spec led = GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios);

/* Kernel objects are defined and initialised at build time.
 * Messages can be any size (in bytes), here with 4-byte alignment. */
K_MSGQ_DEFINE(sample_queue, sizeof(struct sample), QUEUE_LENGTH, 4); /* A -> B */
K_TIMER_DEFINE(sample_timer, NULL, NULL);

static void task_a(void *p1, void *p2, void *p3)
{
    struct sample s;

    ARG_UNUSED(p1);
    ARG_UNUSED(p2);
    ARG_UNUSED(p3);

    /* Periodic kernel timer: fixed rate, no drift. */
    k_timer_start(&sample_timer, K_MSEC(SAMPLE_PERIOD_MS), K_MSEC(SAMPLE_PERIOD_MS));

    for (uint32_t seq = 0;; seq++) {
        k_timer_status_sync(&sample_timer);

        sensor_read(&s, seq, k_uptime_get_32());
#ifdef CONFIG_APP_MEASURE_LATENCY
        s.t_cycles = (uint32_t)timing_counter_get();
#endif

        /* Never block the sampler: if B falls behind, drop the sample
         * (-ENOMSG). B notices the gap in `seq` and counts it as missed. */
        (void)k_msgq_put(&sample_queue, &s, K_NO_WAIT);
    }
}

static void task_b(void *p1, void *p2, void *p3)
{
    struct stats st;
    struct sample s;
    char line[96];

    ARG_UNUSED(p1);
    ARG_UNUSED(p2);
    ARG_UNUSED(p3);

    stats_init(&st);

    for (;;) {
        k_msgq_get(&sample_queue, &s, K_FOREVER);
#ifdef CONFIG_APP_MEASURE_LATENCY
        stats_add_latency(&st, (uint32_t)timing_counter_get() - s.t_cycles);
#endif

        stats_add(&st, &s);

        if (stats_report(&st, line, sizeof(line))) {
            printk("%s\n", line);
            gpio_pin_toggle_dt(&led);
        }
    }
}

/* Threads are created and started by the kernel at boot: no create calls,
 * no scheduler start. */
K_THREAD_DEFINE(task_a_id, TASK_A_STACK_SIZE, task_a, NULL, NULL, NULL,
                TASK_A_PRIORITY, 0, 0);
K_THREAD_DEFINE(task_b_id, TASK_B_STACK_SIZE, task_b, NULL, NULL, NULL,
                TASK_B_PRIORITY, 0, 0);

/* main() is just another thread (priority 0, so it runs before A and B). */
int main(void)
{
#ifdef CONFIG_APP_MEASURE_LATENCY
    /* DWT cycle counter, see CONFIG_APP_MEASURE_LATENCY */
    timing_init();
    timing_start();
#endif

    printk("02_message_queue: Zephyr %s on %s\n", KERNEL_VERSION_STRING, CONFIG_BOARD_TARGET);

    if (!gpio_is_ready_dt(&led) || gpio_pin_configure_dt(&led, GPIO_OUTPUT_INACTIVE) < 0) {
        printk("LED not available\n");
    }
    return 0;
}
