/*
 * 02_message_queue - FreeRTOS
 *
 * Task A wakes every SAMPLE_PERIOD_MS, reads the (simulated) sensor and sends
 * the sample by value through a message queue. Task B blocks on the queue and
 * updates the statistics. The queue both signals and carries the data, so no
 * shared variable and no mutex are needed.
 */
#include <stdio.h>

#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

#include "board.h"
#include "sensor.h"

/* FreeRTOS: higher number = higher priority. Stack depth is in words. */
#define TASK_A_PRIORITY   (tskIDLE_PRIORITY + 3)
#define TASK_B_PRIORITY   (tskIDLE_PRIORITY + 2)
#define TASK_A_STACK_SIZE 256
#define TASK_B_STACK_SIZE 512

#define QUEUE_LENGTH 8

static QueueHandle_t sample_queue; /* struct sample, by value: A -> B */

static void task_a(void *arg)
{
    TickType_t last_wake = xTaskGetTickCount();
    struct sample s;

    (void)arg;

    for (uint32_t seq = 0;; seq++) {
        /* Fixed-rate period: no drift, unlike vTaskDelay(). */
        xTaskDelayUntil(&last_wake, pdMS_TO_TICKS(SAMPLE_PERIOD_MS));

        sensor_read(&s, seq, xTaskGetTickCount() * portTICK_PERIOD_MS);
#ifdef CONFIG_APP_MEASURE_LATENCY
        s.t_cycles = board_cycles();
#endif

        /* Never block the sampler: if B falls behind, drop the sample.
         * B notices the gap in `seq` and counts it as missed. */
        (void)xQueueSend(sample_queue, &s, 0);
    }
}

static void task_b(void *arg)
{
    struct stats st;
    struct sample s;
    char line[96];

    (void)arg;
    stats_init(&st);

    for (;;) {
        xQueueReceive(sample_queue, &s, portMAX_DELAY);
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

int main(void)
{
    board_init();
    printf("02_message_queue: FreeRTOS %s on %s\n", tskKERNEL_VERSION_NUMBER, BOARD_NAME);

    /* Items are copied into the queue: any size, given in bytes. */
    sample_queue = xQueueCreate(QUEUE_LENGTH, sizeof(struct sample));
    configASSERT(sample_queue != NULL);

    xTaskCreate(task_a, "task_a", TASK_A_STACK_SIZE, NULL, TASK_A_PRIORITY, NULL);
    xTaskCreate(task_b, "task_b", TASK_B_STACK_SIZE, NULL, TASK_B_PRIORITY, NULL);

    vTaskStartScheduler();

    /* Only reached if there was not enough heap to create the idle task. */
    for (;;) {
    }
}
