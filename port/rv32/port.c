#include "port.h"
#include <stdint.h>
#include <stdbool.h>
void port_init(void)
{
}

void port_yield(void)
{
}
uint32_t *port_init_stack(uint32_t *stack_end, void (*fn)(void *), void *arg, void (*exit_fn)(void))
{
    return 0;
}
__attribute__((noreturn)) void port_start_first_task(void)
{
}
uint32_t port_enter_critical(void)
{
    volatile uint32_t old = 0;
    __asm volatile("csrrc %0, mstatus, %1" : "=r"(old) : "r"(MIE_MASK) : "memory");

    return old;
}
void port_exit_critical(uint32_t old)
{
    if (old & MIE_MASK) {
        __asm volatile("csrs mstatus, %0" : : "r"(MIE_MASK) : "memory");
    }
}
bool port_in_isr(void)
{
    return false;
}

uint8_t port_highest_priority(uint32_t mask)
{
    return 0;
}
