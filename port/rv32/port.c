#include "port.h"
#include "wren.h"
#include "frame.h"
#include <stdint.h>
#include <stdbool.h>
#include "kestrel_internal.h"

static uint64_t next_tick = 0;
static volatile bool in_trap = false;
static volatile bool switch_pending = false;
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

void port_trap_handler(void)
{
    in_trap = true;
    uint32_t mcause;

    __asm volatile("csrr %0, mcause" : "=r"(mcause));

    uint32_t *frame = kestrel_current->sp;

    switch (mcause) {
    case MCAUSE_ECALL_M:
        frame[FRAME_MEPC] += 4;
        kestrel_schedule();
        break;
    case MCAUSE_MTI:
        next_tick += PORT_TICK_CYCLES;
        write_mtimecmp(next_tick);
        if (kestrel_tick()) {
            kestrel_schedule();
        }
        break;
    default:

        while (1) {
        }
    }
    in_trap = false;

    if (switch_pending) {
        switch_pending = false;
        kestrel_schedule();
    }
}
void port_trap_entry(void);

void port_init(void)
{
    __asm volatile("csrw mtvec, %0" : : "r"(port_trap_entry));
    next_tick = read_mtime() + PORT_TICK_CYCLES;
    write_mtimecmp(next_tick);
    __asm volatile("csrs mie, %0" : : "r"(MTIE_MASK) : "memory");
}

void port_yield(void)
{
    if (in_trap) {
        switch_pending = true;
        return;
    }
    uint32_t mstatus;
    __asm volatile("csrr %0, mstatus" : "=r"(mstatus));

    if ((mstatus & MSTATUS_MIE) == 0) {
        switch_pending = true;
        return;
    }

    __asm volatile("ecall" ::: "memory");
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
    kestrel_started = true;
    __asm volatile("j port_restore_context");

    __builtin_unreachable();
}
uint32_t port_enter_critical(void)
{
    uint32_t old = 0;
    __asm volatile("csrrc %0, mstatus, %1" : "=r"(old) : "r"(MIE_MASK) : "memory");

    return old;
}
void port_exit_critical(uint32_t old)
{
    if (old & MIE_MASK) {
        if (switch_pending) {
            switch_pending = false;
            __asm volatile("ecall" ::: "memory");
        }
        __asm volatile("csrs mstatus, %0" : : "r"(MIE_MASK) : "memory");
    }
}
bool port_in_isr(void)
{
    return in_trap;
}

uint8_t port_highest_priority(uint32_t mask)
{
    return 31 - __builtin_clz(mask);
}
