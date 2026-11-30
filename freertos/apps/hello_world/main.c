/*
 * Hello World - FreeRTOS on NUCLEO-G474RE
 *
 * Prints a greeting on the ST-LINK virtual COM port (115200 8N1) and blinks
 * LD2 to show that the scheduler is running.
 */
#include <stdio.h>

#include "FreeRTOS.h"
#include "task.h"

#include "board.h"

#define HELLO_STACK_SIZE (configMINIMAL_STACK_SIZE * 4)
#define HELLO_PRIORITY   (tskIDLE_PRIORITY + 1)

static void hello_task(void *arg)
{
    (void)arg;

    printf("Hello World! FreeRTOS %s on %s\n", tskKERNEL_VERSION_NUMBER, BOARD_NAME);

    for (;;) {
        board_led_toggle();
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

int main(void)
{
    board_init();

    xTaskCreate(hello_task, "hello", HELLO_STACK_SIZE, NULL, HELLO_PRIORITY, NULL);
    vTaskStartScheduler();

    /* Only reached if there was not enough heap to create the idle task. */
    for (;;) {
    }
}
