/*
 * 03_i2c_bme680 - bare-metal
 *
 * Cooperative super loop, as in 02. The difference: a BME680 measurement
 * takes ~200 ms (gas heater), and a run-to-completion task must not block
 * the loop that long. So Task A is a small state machine:
 *
 *   IDLE      --period-->       trigger measurement, remember ready time
 *   MEASURING --ready time-->   read result, put it into the ring buffer
 *
 * Task B is event-triggered as before: it smooths each sample, derives dew
 * point, altitude, pressure trend and a gas-based air quality value, and
 * prints one line per sample.
 *
 * Sensor driver: Bosch BME68x SensorAPI + apps/common/bme680_port.c on top
 * of the BSP's blocking I2C functions.
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "board.h"
#include "bme680_port.h"
#include "env_proc.h"

#define QUEUE_LENGTH 4 /* power of two, so head/tail can wrap freely */

/* "Message queue": A -> B, samples by value. */
static struct {
    struct env_sample buf[QUEUE_LENGTH];
    uint32_t head; /* total samples written */
    uint32_t tail; /* total samples read */
} sample_queue;

static bool queue_put(const struct env_sample *s)
{
    if (sample_queue.head - sample_queue.tail == QUEUE_LENGTH) {
        return false; /* full */
    }
    sample_queue.buf[sample_queue.head % QUEUE_LENGTH] = *s;
    sample_queue.head++;
    return true;
}

static bool queue_get(struct env_sample *s)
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

/* Delay callback for the Bosch library: nothing else to run, so busy-wait.
 * Only used at init and if a result is not ready when we read it. */
static void delay_us(uint32_t us, void *intf_ptr)
{
    uint32_t start = board_cycles();
    uint32_t cycles = us * (SystemCoreClock / 1000000U);

    (void)intf_ptr;
    while (board_cycles() - start < cycles) {
    }
}

/* ---------------------------------------------------------------- Task A */

static struct {
    enum { A_IDLE, A_MEASURING } state;
    uint32_t seq;
    uint32_t ready_ms;
    struct env_sample s;
} task_a;

/* Time-triggered: start a measurement, do not wait for it. */
static void task_a_trigger(uint32_t now)
{
    uint32_t wait_ms;

    if (task_a.state != A_IDLE) {
        task_a.seq++; /* previous one still running: skip this period */
        return;
    }
    task_a.s.t_ms = now;
    if (bme680_port_trigger(&wait_ms) != 0) {
        task_a.seq++; /* B counts the gap in `seq` */
        return;
    }
    task_a.ready_ms = now + wait_ms;
    task_a.state = A_MEASURING;
}

/* Called every loop iteration: collect the result once it is ready. */
static void task_a_poll(uint32_t now)
{
    if (task_a.state != A_MEASURING || (int32_t)(now - task_a.ready_ms) < 0) {
        return;
    }
    task_a.state = A_IDLE;

    if (bme680_port_read(&task_a.s) == 0) {
        task_a.s.seq = task_a.seq;
        task_a.s.meas_ms = HAL_GetTick() - task_a.s.t_ms;
        /* If B falls behind, drop the sample. B notices the gap in `seq`. */
        (void)queue_put(&task_a.s);
    }
    task_a.seq++;
}

/* ---------------------------------------------------------------- Task B */

static void task_b(const struct env_sample *s)
{
    static struct env_proc proc;
    static bool initialized;
    char line[200];

    if (!initialized) {
        env_init(&proc);
        initialized = true;
    }

    env_add(&proc, s);
    env_report(&proc, line, sizeof(line));
    printf("%s\n", line);
    board_led_toggle();
}

int main(void)
{
    uint32_t next_wake;
    struct env_sample s;
    int addr;

    board_init();
    printf("03_i2c_bme680: bare-metal on %s\n", BOARD_NAME);

    if (board_i2c_init() != 0) {
        printf("I2C init failed\n");
    }
    while ((addr = bme680_port_init(delay_us)) < 0) {
        printf("BME680 not found (%d), retrying\n", addr);
        HAL_Delay(ENV_PERIOD_MS);
    }
    printf("BME680 at 0x%02x\n", addr);

    next_wake = HAL_GetTick() + ENV_PERIOD_MS;
    for (;;) {
        uint32_t now = HAL_GetTick();

        /* Task A: time-triggered start, then polled until the data is ready. */
        if ((int32_t)(now - next_wake) >= 0) {
            next_wake += ENV_PERIOD_MS;
            task_a_trigger(now);
        }
        task_a_poll(now);

        /* Task B: event-triggered, once per queued sample. */
        while (queue_get(&s)) {
            task_b(&s);
        }

        /* Sleep until the next interrupt (SysTick wakes us every 1 ms). */
        __WFI();
    }
}
