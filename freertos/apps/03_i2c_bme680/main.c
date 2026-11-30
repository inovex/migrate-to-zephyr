/*
 * 03_i2c_bme680 - FreeRTOS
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

#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

#include "board.h"
#include "bme680_port.h"
#include "env_proc.h"

/* FreeRTOS: higher number = higher priority. Stack depth is in words. */
#define TASK_A_PRIORITY   (tskIDLE_PRIORITY + 3)
#define TASK_B_PRIORITY   (tskIDLE_PRIORITY + 2)
#define TASK_A_STACK_SIZE 512
#define TASK_B_STACK_SIZE 768

#define QUEUE_LENGTH 4

#define NOW_MS() ((uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS))

static QueueHandle_t sample_queue; /* struct env_sample, by value: A -> B */

/* Delay callback for the Bosch library: block the calling task.
 * Round up to whole ticks, +1 because the current tick is already running. */
static void delay_us(uint32_t us, void *intf_ptr)
{
    (void)intf_ptr;
    vTaskDelay(pdMS_TO_TICKS((us + 999U) / 1000U) + 1U);
}

static void task_a(void *arg)
{
    TickType_t last_wake;
    struct env_sample s = {0};
    uint32_t wait_ms;
    int addr;

    (void)arg;

    while ((addr = bme680_port_init(delay_us)) < 0) {
        printf("BME680 not found (%d), retrying\n", addr);
        vTaskDelay(pdMS_TO_TICKS(ENV_PERIOD_MS));
    }
    printf("BME680 at 0x%02x\n", addr);

    last_wake = xTaskGetTickCount();
    for (uint32_t seq = 0;; seq++) {
        xTaskDelayUntil(&last_wake, pdMS_TO_TICKS(ENV_PERIOD_MS));

        /* On errors skip the sample: B counts the gap in `seq`. */
        s.t_ms = NOW_MS();
        if (bme680_port_trigger(&wait_ms) != 0) {
            continue;
        }

        /* The gas heater runs ~200 ms: sleep, other tasks get the CPU. */
        vTaskDelay(pdMS_TO_TICKS(wait_ms) + 1U);

        if (bme680_port_read(&s) != 0) {
            continue;
        }
        s.seq = seq;
        s.meas_ms = NOW_MS() - s.t_ms;

        /* Never block the sampler: if B falls behind, drop the sample. */
        (void)xQueueSend(sample_queue, &s, 0);
    }
}

static void task_b(void *arg)
{
    struct env_proc proc;
    struct env_sample s;
    char line[200];

    (void)arg;
    env_init(&proc);

    for (;;) {
        xQueueReceive(sample_queue, &s, portMAX_DELAY);

        env_add(&proc, &s);
        env_report(&proc, line, sizeof(line));
        printf("%s\n", line);
        board_led_toggle();
    }
}

int main(void)
{
    board_init();
    printf("03_i2c_bme680: FreeRTOS %s on %s\n", tskKERNEL_VERSION_NUMBER, BOARD_NAME);

    if (board_i2c_init() != 0) {
        printf("I2C init failed\n");
    }

    sample_queue = xQueueCreate(QUEUE_LENGTH, sizeof(struct env_sample));
    configASSERT(sample_queue != NULL);

    xTaskCreate(task_a, "task_a", TASK_A_STACK_SIZE, NULL, TASK_A_PRIORITY, NULL);
    xTaskCreate(task_b, "task_b", TASK_B_STACK_SIZE, NULL, TASK_B_PRIORITY, NULL);

    vTaskStartScheduler();

    /* Only reached if there was not enough heap to create the idle task. */
    for (;;) {
    }
}
