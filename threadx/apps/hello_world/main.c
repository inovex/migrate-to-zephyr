/*
 * Hello World - ThreadX on NUCLEO-G474RE
 *
 * Prints a greeting on the ST-LINK virtual COM port (115200 8N1) and blinks
 * LD2 to show that the scheduler is running.
 */
#include <stdio.h>

#include "tx_api.h"

#include "board.h"

#define HELLO_STACK_SIZE 2048
#define HELLO_PRIORITY   10

static TX_THREAD hello_thread;
static ULONG hello_stack[HELLO_STACK_SIZE / sizeof(ULONG)];

static VOID hello_thread_entry(ULONG arg)
{
    (void)arg;

    printf("Hello World! ThreadX %d.%d.%d on %s\n",
           THREADX_MAJOR_VERSION, THREADX_MINOR_VERSION, THREADX_PATCH_VERSION, BOARD_NAME);

    for (;;) {
        board_led_toggle();
        tx_thread_sleep(TX_TIMER_TICKS_PER_SECOND / 2);
    }
}

/* Called by tx_kernel_enter() to create the initial application objects. */
VOID tx_application_define(VOID *first_unused_memory)
{
    (void)first_unused_memory;

    tx_thread_create(&hello_thread, "hello", hello_thread_entry, 0,
                     hello_stack, sizeof(hello_stack),
                     HELLO_PRIORITY, HELLO_PRIORITY, TX_NO_TIME_SLICE, TX_AUTO_START);
}

int main(void)
{
    board_init();

    /* Never returns. */
    tx_kernel_enter();

    for (;;) {
    }
}
