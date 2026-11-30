/*
 * 01_semaphore - Zephyr
 *
 * Task A wakes every SAMPLE_PERIOD_MS, reads the (simulated) sensor, stores
 * the sample in `latest` and signals Task B with a binary semaphore.
 * Task B waits for the signal, copies `latest` and updates the statistics.
 * A mutex protects `latest` against concurrent access.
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

/* The LED comes from the board's devicetree, not from board code. */
static const struct gpio_dt_spec led = GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios);

/* Kernel objects are defined and initialised at build time. */
K_SEM_DEFINE(sample_ready, 0, 1); /* binary semaphore: A -> B */
K_MUTEX_DEFINE(latest_lock);      /* protects `latest` */
K_TIMER_DEFINE(sample_timer, NULL, NULL);
static struct sample latest;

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

        k_mutex_lock(&latest_lock, K_FOREVER);
        latest = s;
#ifdef CONFIG_APP_MEASURE_LATENCY
        latest.t_cycles = (uint32_t)timing_counter_get();
#endif
        k_mutex_unlock(&latest_lock);

        k_sem_give(&sample_ready);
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
        k_sem_take(&sample_ready, K_FOREVER);
#ifdef CONFIG_APP_MEASURE_LATENCY
        uint32_t woke = (uint32_t)timing_counter_get();
#endif

        k_mutex_lock(&latest_lock, K_FOREVER);
        s = latest;
        k_mutex_unlock(&latest_lock);

        stats_add(&st, &s);
#ifdef CONFIG_APP_MEASURE_LATENCY
        stats_add_latency(&st, woke - s.t_cycles);
#endif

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

    printk("01_semaphore: Zephyr %s on %s\n", KERNEL_VERSION_STRING, CONFIG_BOARD_TARGET);

    if (!gpio_is_ready_dt(&led) || gpio_pin_configure_dt(&led, GPIO_OUTPUT_INACTIVE) < 0) {
        printk("LED not available\n");
    }
    return 0;
}
