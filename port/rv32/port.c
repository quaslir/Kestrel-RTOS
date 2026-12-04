#include "port.h"
#include "wren.h"
#include "frame.h"
#include <stdint.h>
#include <stdbool.h>

static uint64_t next_tick = 0;

static uint64_t read_mtime(void)
{
    uint32_t hi = 0;
    uint32_t low = 0;
    do {
        hi = MTIME_HI;
        low = MTIME_LO;
    } while (hi != MTIME_HI);
    uint64_t result = 0;
    result |= ((uint64_t)hi << 32);
    result |= low;

    return result;
}

static void write_mtimecmp(uint64_t time)
{
    MTIMECMP_LO = 0xFFFFFFFF;
    MTIMECMP_HI = ((uint32_t)(time >> 32));
    MTIMECMP_LO = (uint32_t)time;
}

void port_init(void)
{
    next_tick = read_mtime() + PORT_TICK_CYCLES;
    write_mtimecmp(next_tick);
    __asm volatile("csrs mie, %0" : : "r"(MTIE_MASK) : "memory");
}

void port_yield(void)
{
}
uint32_t *port_init_stack(uint32_t *stack_end, void (*fn)(void *), void *arg, void (*exit_fn)(void))
{
    uint32_t *stack_end_aligned = (uint32_t *)((uintptr_t)stack_end & ~(uintptr_t)15);
    uint32_t *frame = stack_end_aligned - FRAME_WORDS;
    uint32_t *mepc = frame;
    uint32_t *ra = frame + FRAME_RA;
    uint32_t *mstatus = frame + FRAME_MSTATUS;
    uint32_t *a0 = frame + FRAME_A0;

    for (uint8_t i = 0; i < FRAME_WORDS; i++) {
        frame[i] = 0;
    }

    *mepc = (uint32_t)fn;
    *ra = (uint32_t)exit_fn;
    *mstatus = MSTATUS_MPIE;
    *a0 = (uint32_t)arg;

    return frame;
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
