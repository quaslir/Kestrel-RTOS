#include "kestrel/queue.h"
#include "kestrel/task.h"
#include "wren.h"
#include <stddef.h>
#define CAP 64
#ifndef STEP
#define STEP 500
#endif

static uint32_t buf[CAP];
static kestrel_queue_t q;

static void producer_task(void *arg)
{
    (void)arg;
    for (uint32_t i = 1; i <= 5; i++) {
        kestrel_delay(STEP);
        kestrel_queue_send(&q, (const void *)(&i), KESTREL_WAIT_FOREVER);
        uart_puts("p ");
        uart_putdec(i);
        uart_puts("\r\n");
    }
}

static void consumer_task(void *arg)
{
    (void)arg;
    uint32_t consumer_num;
    for (;;) {
        kestrel_queue_receive(&q, &consumer_num, KESTREL_WAIT_FOREVER);
        uart_puts("c ");
        uart_putdec(consumer_num);
        uart_puts("\r\n");
        GPIO_CLR = 0x7;
        GPIO_SET = consumer_num;
        if (consumer_num == 5) {
            uart_puts(".\r\n");
        }
    }
}

static void heartbeat_task(void *arg)
{
    (void)arg;
    for (;;) {
        GPIO_SET = (1U << 9);
        kestrel_delay(STEP);
        GPIO_CLR = (1U << 9);
        kestrel_delay(STEP);
    }
}
int main(void)
{
    if (WREN_UART_DIV != 0) {
        UART_DIV = WREN_UART_DIV;
    }
    GPIO_DIR = 0x207;

    kestrel_queue_init(&q, buf, sizeof(uint32_t), CAP);

    kestrel_new_task(producer_task, NULL, 1);
    kestrel_new_task(consumer_task, NULL, 2);
    kestrel_new_task(heartbeat_task, NULL, 3);

    kestrel_start();
}
