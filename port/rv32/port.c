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
    return 0;
}
void port_exit_critical(uint32_t old_basepri)
{
}
bool port_in_isr(void)
{
    return false;
}

uint8_t port_highest_priority(uint32_t mask)
{
    return 0;
}
