/*
 * 01_semaphore - FreeRTOS
 *
 * Task A wakes every SAMPLE_PERIOD_MS, reads the (simulated) sensor, stores
 * the sample in `latest` and signals Task B with a binary semaphore.
 * Task B waits for the signal, copies `latest` and updates the statistics.
 * A mutex protects `latest` against concurrent access.
 */
#include <stdio.h>

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

#include "board.h"
#include "sensor.h"

/* FreeRTOS: higher number = higher priority. Stack depth is in words. */
#define TASK_A_PRIORITY   (tskIDLE_PRIORITY + 3)
#define TASK_B_PRIORITY   (tskIDLE_PRIORITY + 2)
#define TASK_A_STACK_SIZE 256
#define TASK_B_STACK_SIZE 512

static SemaphoreHandle_t sample_ready; /* binary semaphore: A -> B */
static SemaphoreHandle_t latest_lock;  /* mutex protecting `latest` */
static struct sample latest;

static void task_a(void *arg)
{
    TickType_t last_wake = xTaskGetTickCount();
    struct sample s;

    (void)arg;

    for (uint32_t seq = 0;; seq++) {
        /* Fixed-rate period: no drift, unlike vTaskDelay(). */
        xTaskDelayUntil(&last_wake, pdMS_TO_TICKS(SAMPLE_PERIOD_MS));

        sensor_read(&s, seq, xTaskGetTickCount() * portTICK_PERIOD_MS);

        xSemaphoreTake(latest_lock, portMAX_DELAY);
        latest = s;
#ifdef CONFIG_APP_MEASURE_LATENCY
        latest.t_cycles = board_cycles();
#endif
        xSemaphoreGive(latest_lock);

        xSemaphoreGive(sample_ready);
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
        xSemaphoreTake(sample_ready, portMAX_DELAY);
#ifdef CONFIG_APP_MEASURE_LATENCY
        uint32_t woke = board_cycles();
#endif

        xSemaphoreTake(latest_lock, portMAX_DELAY);
        s = latest;
        xSemaphoreGive(latest_lock);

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

int main(void)
{
    board_init();
    printf("01_semaphore: FreeRTOS %s on %s\n", tskKERNEL_VERSION_NUMBER, BOARD_NAME);

    sample_ready = xSemaphoreCreateBinary();
    latest_lock = xSemaphoreCreateMutex();
    configASSERT(sample_ready != NULL && latest_lock != NULL);

    xTaskCreate(task_a, "task_a", TASK_A_STACK_SIZE, NULL, TASK_A_PRIORITY, NULL);
    xTaskCreate(task_b, "task_b", TASK_B_STACK_SIZE, NULL, TASK_B_PRIORITY, NULL);

    vTaskStartScheduler();

    /* Only reached if there was not enough heap to create the idle task. */
    for (;;) {
    }
}
