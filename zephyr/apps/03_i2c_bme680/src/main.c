/*
 * 03_i2c_bme680 - Zephyr
 *
 * Task A reads the environmental sensor every ENV_PERIOD_MS and sends the
 * sample by value through a message queue. Task B smooths it, derives dew
 * point, altitude, pressure trend and a gas-based air quality value, and
 * prints one line per sample.
 *
 * Sensor driver: Zephyr's in-tree bosch,bme680 driver, instantiated by the
 * devicetree overlay (boards/nucleo_g474re.overlay). The application uses
 * the generic sensor API only and finds the device via its devicetree node
 * label "bme680".
 */
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/version.h>

#include "env_proc.h"

/* Zephyr: lower number = higher priority; negative = cooperative.
 * Stack sizes are in bytes. */
#define TASK_A_PRIORITY   5
#define TASK_B_PRIORITY   7
#define TASK_A_STACK_SIZE 2048
#define TASK_B_STACK_SIZE 3072

#define QUEUE_LENGTH 4

/* LED and sensor come from the devicetree, not from board code. */
static const struct gpio_dt_spec led = GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios);
static const struct device *const sensor = DEVICE_DT_GET(DT_NODELABEL(bme680));

/* Kernel objects are defined and initialised at build time. */
K_MSGQ_DEFINE(sample_queue, sizeof(struct env_sample), QUEUE_LENGTH, 4); /* A -> B */
K_TIMER_DEFINE(sample_timer, NULL, NULL);

static int read_channel(enum sensor_channel chan, float *out)
{
    struct sensor_value v;
    int ret = sensor_channel_get(sensor, chan, &v);

    if (ret == 0) {
        *out = sensor_value_to_float(&v);
    }
    return ret;
}

static void task_a(void *p1, void *p2, void *p3)
{
    struct env_sample s = {0};

    ARG_UNUSED(p1);
    ARG_UNUSED(p2);
    ARG_UNUSED(p3);

    /* The driver probed the sensor at boot. */
    if (!device_is_ready(sensor)) {
        printk("Sensor %s not ready\n", sensor->name);
        return;
    }
    printk("Sensor %s ready\n", sensor->name);

    /* Periodic kernel timer: fixed rate, no drift. */
    k_timer_start(&sample_timer, K_MSEC(ENV_PERIOD_MS), K_MSEC(ENV_PERIOD_MS));

    for (uint32_t seq = 0;; seq++) {
        k_timer_status_sync(&sample_timer);

        /* Triggers a forced measurement and sleeps until it is done (gas
         * heater ~200 ms): other threads get the CPU meanwhile.
         * On errors skip the sample: B counts the gap in `seq`. */
        s.t_ms = k_uptime_get_32();
        if (sensor_sample_fetch(sensor) < 0) {
            continue;
        }
        s.meas_ms = k_uptime_get_32() - s.t_ms;

        /* Values come in standard units (pressure in kPa). */
        if (read_channel(SENSOR_CHAN_AMBIENT_TEMP, &s.temp_c) < 0 ||
            read_channel(SENSOR_CHAN_PRESS, &s.press_pa) < 0 ||
            read_channel(SENSOR_CHAN_HUMIDITY, &s.hum_pct) < 0) {
            continue;
        }
        s.press_pa *= 1000.0f;

        /* Gas is optional: e.g. a BME280 in its place has none. */
        s.status = read_channel(SENSOR_CHAN_GAS_RES, &s.gas_ohm) == 0 ? ENV_GAS_VALID : 0U;
        s.seq = seq;

        /* Never block the sampler: if B falls behind, drop the sample
         * (-ENOMSG). B notices the gap in `seq` and counts it as missed. */
        (void)k_msgq_put(&sample_queue, &s, K_NO_WAIT);
    }
}

static void task_b(void *p1, void *p2, void *p3)
{
    struct env_proc proc;
    struct env_sample s;
    char line[200];

    ARG_UNUSED(p1);
    ARG_UNUSED(p2);
    ARG_UNUSED(p3);

    env_init(&proc);

    for (;;) {
        k_msgq_get(&sample_queue, &s, K_FOREVER);

        env_add(&proc, &s);
        env_report(&proc, line, sizeof(line));
        printk("%s\n", line);
        gpio_pin_toggle_dt(&led);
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
    printk("03_i2c_bme680: Zephyr %s on %s\n", KERNEL_VERSION_STRING, CONFIG_BOARD_TARGET);

    if (!gpio_is_ready_dt(&led) || gpio_pin_configure_dt(&led, GPIO_OUTPUT_INACTIVE) < 0) {
        printk("LED not available\n");
    }
    return 0;
}
