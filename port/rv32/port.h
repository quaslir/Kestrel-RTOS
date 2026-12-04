#ifndef KESTREL_PORT_RV32_H
#define KESTREL_PORT_RV32_H

#define MIE_MASK    (1u << 3)
#define PORT_CLK_HZ 40000000
#ifndef PORT_TICK_HZ
#define PORT_TICK_HZ 1000
#endif
#define PORT_TICK_CYCLES (PORT_CLK_HZ / PORT_TICK_HZ)
#define MTIE_MASK        (1u << 7)
#include <stdint.h>
#include <stdbool.h>
void port_init(void);

void port_yield(void);
uint32_t *port_init_stack(uint32_t *stack_end, void (*fn)(void *), void *arg,
                          void (*exit_fn)(void));
__attribute__((noreturn)) void port_start_first_task(void);
uint32_t port_enter_critical(void);
void port_exit_critical(uint32_t old);
bool port_in_isr(void);

uint8_t port_highest_priority(uint32_t mask);

#endif
