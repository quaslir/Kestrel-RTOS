#include <stddef.h>
#include <stdint.h>

#include "wren.h"

#include "kestrel/task.h"

static void token(char name, uint32_t n)
{
    uart_putc(name);
    uart_putc((char)('0' + n));
    uart_putc(' ');
}

static void task_a(void *arg)
{
    (void)arg;
    for (uint32_t i = 1; i <= 4; i++) {
        kestrel_delay(3);
        token('A', i);
    }
}

static void task_b(void *arg)
{
    (void)arg;
    for (uint32_t i = 1; i <= 3; i++) {
        kestrel_delay(5);
        token('B', i);
    }
    uart_puts(".\n");
}

int main(void)
{
    if (WREN_UART_DIV != 0) {
        UART_DIV = WREN_UART_DIV;
    }
    uart_puts("boot ");
    kestrel_new_task(task_a, NULL, 2U);
    kestrel_new_task(task_b, NULL, 1U);
    kestrel_start();
}
