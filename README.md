# Kestrel RTOS

![CI](https://github.com/quaslir/Kestrel-RTOS/actions/workflows/ci.yml/badge.svg)

A preemptive real-time kernel written from scratch in C, with two ports:

- **ARM Cortex-M4F** — STM32F303RE (NUCLEO-F303RE), no HAL and no vendor drivers, only CMSIS register headers, a custom startup file and linker script.
- **RISC-V RV32I** — [wren-rv32](https://github.com/quaslir/wren-rv32), my own 5-stage pipelined RISC-V CPU in VHDL, running on a DE10-Lite FPGA.

The kernel (`kernel/`) is the same portable C on both; everything architecture-specific is in `port/<name>/`.

**Goal:** prove with measurements that a high-priority task meets a **1 ms hard deadline** while lower-priority tasks keep the CPU ~90% busy.

**Status:** v1.0 — feature-complete for this goal · [API reference](docs/API.md) · [Development log](docs/DEVLOG.md)

---

## Ports

| | `cm4f` | `rv32` |
|---|---|---|
| Target | STM32F303RE, Cortex-M4F @ 72 MHz | wren-rv32 (RV32I + Zicsr) on DE10-Lite @ 40 MHz |
| Toolchain | `arm-none-eabi-gcc` | `riscv64-unknown-elf-gcc` / `riscv64-elf-gcc` (`-march=rv32i_zicsr`) |
| Context switch | PendSV at the lowest exception priority | `ecall` / timer trap, full context saved in `trap.S` |
| Registers saved by software | R4–R11 + `EXC_RETURN`, S16–S31 only for FPU tasks | x1, x3–x31, `mepc`, `mstatus` (32-word frame) |
| Tick | SysTick | machine timer (`mtime` / `mtimecmp`) |
| Critical sections | `BASEPRI` — interrupts above the threshold keep running | `mstatus.MIE` cleared — all interrupts masked |
| Task selection | `CLZ` instruction | `__builtin_clz` (software, no Zbb) |
| FPU | lazy stacking | — (no F extension) |
| Interrupts that call the kernel | any peripheral IRQ below the threshold | timer only (see [Known limitations](#known-limitations)) |
| Program image | `.elf` / `.bin` / `.hex`, flashed with OpenOCD | runs from RAM at 0; `.bin` loaded over UART by the wren boot ROM, `.hex` for the RAM `INIT_FILE` |
| Examples | `examples/` | `examples/wren/` |
| Benchmarks | `bench/` | — |

---

## Results

### Cortex-M4F

STM32F303RE @ 72 MHz, `Release` build, measured with the DWT cycle counter by the firmware in [`bench/`](bench/README.md). The first 3 seconds after reset are discarded.

| Metric | Result |
|---|---|
| Context switch, task → task (`yield`) | **198 cycles · 2.75 µs** (min 178, max 352) |
| Context switch with FPU state | **261 cycles · 3.6 µs** (min 239, max 262) |
| Interrupt → waiting task | **416–422 cycles · 5.8 µs**, CPU 100% busy |
| 1 ms periodic task, wake-up latency, idle system | **429–489 cycles · 6.0–6.8 µs**, period jitter ±58 cycles (±0.8 µs) |
| 1 ms periodic task, CPU 100% busy with queue, mutex and 10 kHz ISR traffic | **520–950 cycles · 7.2–13.2 µs**, period jitter ±388 cycles (±5.4 µs), **0 missed deadlines** in 10 min |
| Kernel object code, all APIs compiled (kernel + port) | **2 318 B** (`-Os`) · 2 640 B (`-O2`) |
| Kernel RAM, fixed | **434 B** (incl. 256 B idle stack) |
| RAM per task | **36 B** TCB + stack (1 KB by default) |

Context-switch numbers include ~14 cycles of measurement overhead. Queue items are copied inside a critical section, so the item size bounds the worst-case latency of higher-priority tasks; the benchmark uses 16-byte items ([details](bench/README.md)).

### RISC-V (wren-rv32)

| Metric | Result |
|---|---|
| `wren_tasks` (two tasks, timer tick) | runs on the board and in simulation; tick interval within one cycle ([wren-rv32](https://github.com/quaslir/wren-rv32#performance)) |
| Kernel object code, all APIs compiled (kernel + port) | **5 036 B** (`-Os`) · 5 816 B (`-O2`) |
| Kernel RAM, fixed | **704 B** (incl. 512 B idle stack) |
| RAM per task | **40 B** TCB + stack (1 KB by default) |

The code is about twice the Cortex-M4F size because RV32I has no compressed instructions, no `CLZ` and no multi-register load/store. Timing benchmarks are not ported to this target yet.

### Compared with FreeRTOS (Cortex-M4F)

Same board, toolchain, compiler flags and test firmware, ported to FreeRTOS-Kernel V11.3.3 (ARM_CM4F port, static allocation, 32 priorities, same BASEPRI threshold, no timers/heap). Difference = FreeRTOS relative to Kestrel.

| Metric | Kestrel | FreeRTOS | Difference |
|---|---|---|---|
| Context switch (`yield`), avg | 198 cycles | 193 cycles | −3 % |
| Context switch with FPU state, avg | 261 cycles | 257 cycles | −2 % |
| Interrupt → waiting task | **416–422 cycles** | 496–526 cycles | +19–25 % |
| 1 ms task wake-up latency, idle | **429–489 cycles**, jitter 58 cycles | 459–535 cycles, jitter 76 cycles | +7–9 % |
| Kernel object code, all APIs compiled, `-Os` / `-O2`¹ | **2 318 / 2 640 B** | 6 719 / 7 776 B | +190 % / +195 % |
| Kernel RAM, fixed (incl. 256 B idle stack) | **434 B** | 1 096 B | +153 % |
| TCB | **36 B** | 84 B: adds a 16-byte task name, task-notification state, and two list items that each carry a pointer to their containing list | +133 % |

Under load both kernels met every deadline; the load mix differed between the two runs, so latencies under load are not compared.

Context switches cost the same within a few cycles: both kernels do essentially the same work in PendSV. Kestrel wakes a task from an interrupt ~20% faster because `give` hands the semaphore directly to the waiting task, while in FreeRTOS the woken task runs through `xQueueSemaphoreTake` again to take it. Kestrel is smaller mainly because it does less: no task names, task notifications or queue sets.

¹ Sum of the kernel object files; after `--gc-sections` FreeRTOS links 2.2–4.8 KB depending on the APIs used.

---

## Features

- Preemptive scheduler, 32 priority levels, round-robin within a priority
- O(1) task selection: per-priority ready rings + ready bitmap + count-leading-zeros
- `delay` and drift-free periodic `delay_until`, tick wraparound handled
- Semaphores, mutexes with priority inheritance, message queues — all with timeouts
- Wait lists ordered by priority; direct hand-off on release
- ISR-safe API: wake a task from an interrupt, switch on ISR exit
- Static allocation only, no heap
- Portable kernel, two ports: Cortex-M4F (with lazy FPU context switching and `BASEPRI` critical sections) and RISC-V RV32I
- Host unit tests for the scheduler core and wait lists (Unity, ASan/UBSan), run in CI on every push

**Out of scope:** dynamic memory, file system, networking, SMP, tickless idle.

---

## Architecture

```
kernel/        scheduler, time, wait lists, semaphore, mutex, queue     portable C
port/cm4f/     PendSV, SVC, SysTick, BASEPRI, CLZ, FPU                  Cortex-M4F
port/rv32/     trap entry/exit, ecall, machine timer, mstatus.MIE       RISC-V RV32I
drivers/       clock, GPIO, SysTick, UART                               STM32F303 only
startup/       vector table, reset handler, linker script               STM32F303
startup/wren/  _start, linker script (RAM at 0)                         wren-rv32
examples/      example firmware (examples/wren/ for RISC-V)
bench/         benchmark firmware behind the Results section            Cortex-M4F
test/          host unit tests (Unity)
```

### What a port provides

The kernel calls only the functions in `port/<name>/port.h`, so a new port means implementing these:

| Function | Purpose |
|---|---|
| `port_init()` | set up the switch mechanism and the tick |
| `port_init_stack()` | build the initial frame of a new task |
| `port_start_first_task()` | jump into the first task |
| `port_yield()` | request a context switch |
| `port_enter_critical()` / `port_exit_critical()` | nestable critical sections |
| `port_in_isr()` | is the caller an interrupt handler? |
| `port_highest_priority()` | index of the highest set bit of the ready mask |

The port's tick handler calls `kestrel_tick()`, which wakes sleeping tasks and timed-out waiters and says whether a switch is needed; the switch itself calls `kestrel_schedule()`.

### Context switch on Cortex-M4F

SysTick, a blocking call or an ISR pends PendSV, which runs at the lowest exception priority after all other interrupts. PendSV saves R4–R11, `EXC_RETURN` and — only for tasks that used the FPU — S16–S31 onto the task's stack, picks the next task with `31 − CLZ(ready_mask)`, and restores it. The hardware saves and restores the rest of the frame.

### Context switch on RISC-V

RISC-V has no hardware stacking and no PendSV. Every trap — the machine-timer interrupt or an `ecall` from `port_yield()` — enters `port_trap_entry` in `trap.S`, which saves all general-purpose registers, `mepc` and `mstatus` on the current task's stack and stores the stack pointer in its TCB. The C handler advances `mtimecmp` or skips the `ecall` (`mepc += 4`), runs the scheduler, and `trap.S` restores the context of whatever `kestrel_current` now points to and returns with `mret`. A switch requested while interrupts are masked is remembered and taken when the critical section ends. The trap handler runs on the interrupted task's stack, so every stack has room for one 128-byte frame plus the handler; this is why the idle stack defaults to 128 words on this port.

### Blocking

A task that cannot get a resource moves from its ready ring to the resource's wait list (sorted by priority) inside a critical section. On release the waker hands the resource directly to the most important waiter and writes its result, so the woken task cannot lose the resource to a third task.

### Key design decisions

| Decision | Reason |
|---|---|
| Portable kernel + small port interface | The same scheduler and primitives run on Cortex-M and on RISC-V; each port is 150–300 lines |
| PendSV at the lowest priority (cm4f) | A context switch never interrupts another ISR; requests coalesce |
| `BASEPRI` instead of `PRIMASK` (cm4f) | The most urgent interrupts are never delayed by the kernel |
| Ready bitmap + count-leading-zeros + one ring per priority | Selection time independent of task count; fair round-robin per priority |
| Tick switches only when needed | No useless switches every millisecond |
| Direct hand-off on release | No retry loops, no lost wake-ups |
| Priority inheritance via base + effective priority | Bounded blocking; switchable at build time |
| `EXC_RETURN` saved per task (cm4f) | Tasks with and without FPU state mix freely; non-FPU tasks pay nothing |
| One API for tasks and ISRs | Small API; a blocking call from an ISR returns `KESTREL_ERR_IN_ISR` |
| Pure logic (`ready.c`, `wait_list.c`) separated from hardware | Scheduler core is unit-tested on a PC |

---

## Building

Pick the port with the **toolchain file**; the port follows from it. Use a separate build directory per port.

| Port | Configure with | Builds |
|---|---|---|
| `cm4f` (default) | nothing, or `-DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake` | `examples/`, `bench/` |
| `rv32` | `-DCMAKE_TOOLCHAIN_FILE=cmake/riscv32-wren.cmake` | `examples/wren/` |

### Cortex-M4F (STM32F303RE)

Requires `arm-none-eabi-gcc` (newlib), CMake ≥ 3.20, OpenOCD. CMSIS headers are fetched at configure time.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
cmake --build build --target flash_example_blinky
picocom -b 115200 /dev/ttyACM0
```

Output: `build/examples/*.elf|bin|hex` and `build/bench/*.elf|bin|hex`.

### RISC-V (wren-rv32)

Requires a bare-metal RISC-V GCC (`riscv64-elf-gcc`, `riscv64-unknown-elf-gcc`, `riscv32-unknown-elf-gcc` or `riscv-none-elf-gcc`; found automatically, or set `-DKESTREL_RISCV_PREFIX=<prefix>-`) and CMake ≥ 3.20. The `wren.h` register header is fetched from [quaslir/wren-rv32](https://github.com/quaslir/wren-rv32) at configure time.

```bash
cmake -S . -B build-rv32 -DCMAKE_TOOLCHAIN_FILE=cmake/riscv32-wren.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-rv32 -j
```

Output: `build-rv32/examples/wren/wren_{tasks,queue,demo}.elf|bin|hex`.

Run on the board — the wren boot ROM waits for a program over the UART after reset:

```bash
python3 <wren-rv32>/tools/load.py /dev/ttyACM0 build-rv32/examples/wren/wren_demo.bin -t --max 32256
```

Run in simulation (GHDL) from a wren-rv32 checkout:

```bash
KESTREL_DIR=/path/to/Kestrel-RTOS scripts/kestrel.sh
EXAMPLE=wren_queue STEP=2 EXPECT='c 1p 1c 2p 2c 3p 3c 4p 4c 5.p 5' KESTREL_DIR=/path/to/Kestrel-RTOS scripts/kestrel.sh
```

| Example | What it shows |
|---|---|
| `wren_tasks` | two tasks with different priorities and delays printing over UART (`boot A1 B1 A2 A3 B2 A4 B3 .`) |
| `wren_queue` | producer/consumer over a queue; the consumer shows each value on the LEDs |
| `wren_demo` | several tasks on LEDs, switches and the 7-segment display, a mutex-protected UART and a small shell |

### Options

| Option | Default | Effect |
|---|---|---|
| `KESTREL_WARNINGS_AS_ERRORS` | `OFF` | Build Kestrel's code, examples and benchmarks with `-Werror` (CI uses `ON`) |
| `KESTREL_BUILD_EXAMPLES` | `ON` when top-level | Build the example firmware |
| `KESTREL_BUILD_BENCHMARKS` | `ON` when top-level | Build the firmware in `bench/` (cm4f) |
| `KESTREL_OPENOCD_ARGS` | `-f board/st_nucleo_f3.cfg` | OpenOCD arguments of the `flash_<name>` targets (cm4f) |
| `KESTREL_WREN_DIR` | empty | Use a local wren-rv32 checkout instead of fetching it (rv32) |
| `KESTREL_WREN_TAG` | `main` | wren-rv32 branch or tag to fetch (rv32) |
| `KESTREL_WREN_TICK_HZ` | `1000` | Tick rate on wren; `mtime` runs at 40 MHz (rv32) |
| `KESTREL_WREN_RAM_WORDS` | `8192` | wren RAM size in words, must match the CPU's `MEM_DEPTH` (rv32) |

Kernel configuration options are listed under [Using Kestrel in your project](#using-kestrel-in-your-project).

**Host tests** (no target needed):

```bash
cmake -S test -B build-test && cmake --build build-test -j
ctest --test-dir build-test --output-on-failure
```

**Debugging (cm4f):** `openocd -f board/st_nucleo_f3.cfg`, then `arm-none-eabi-gdb build/examples/example_blinky.elf` → `target extended-remote :3333`.

---

## Using Kestrel in your project

Add the repository as a subdirectory, choose the port with the toolchain file, and build your firmware with `kestrel_add_firmware()`. It links `Kestrel::kernel` (and `Kestrel::drivers` on cm4f), the startup file and the linker script; on cm4f it also adds a `flash_<name>` target.

```cmake
cmake_minimum_required(VERSION 3.20)
set(CMAKE_TOOLCHAIN_FILE ${CMAKE_CURRENT_SOURCE_DIR}/kestrel/cmake/arm-none-eabi.cmake)   # or riscv32-wren.cmake
project(my_app C ASM)

set(KESTREL_MAX_TASKS 4 CACHE STRING "")   # optional, see the table below
add_subdirectory(kestrel)
kestrel_add_firmware(my_app src/main.c)
```

To use your own startup code and linker script instead, link `Kestrel::kernel` into your own executable. Examples and benchmarks are not built when Kestrel is a subdirectory.

| Option | Default | Effect |
|---|---|---|
| `KESTREL_MAX_TASKS` | `8` | Maximum number of application tasks (idle task not counted) |
| `KESTREL_STACK_WORDS` | `256` | Stack of each task, in 32-bit words |
| `KESTREL_IDLE_STACK_WORDS` | `64` (cm4f) · `128` (rv32) | Stack of the idle task, in 32-bit words |
| `KESTREL_PRIORITY_INHERITANCE` | `ON` | Priority inheritance in mutexes |

The values reach the code through `kestrel/kestrel_config.h`; invalid values fail the build.

**On Cortex-M4F** the port provides `SVC_Handler`, `PendSV_Handler` and `SysTick_Handler` — do not define them in the application. The application starts the 1 kHz SysTick before `kestrel_start()` (`systick_init()` in the drivers does this). An interrupt that calls the kernel must have a priority numerically ≥ `PORT_MAX_SYSCALL_PRIO` (`0x50`), i.e. `NVIC_SetPriority(irq, 5)` or larger; more urgent interrupts are never masked by the kernel and must not call it. See [docs/API.md](docs/API.md#interrupts).

**On RISC-V** the port installs its own trap vector (`mtvec`) and programs the machine timer in `kestrel_start()`; the application only creates tasks.

```c
#include <stddef.h>
#include "stm32f3xx.h"
#include "clock.h"
#include "systick.h"
#include "kestrel/task.h"
#include "kestrel/time.h"

static void worker(void *arg)
{
    (void)arg;
    uint32_t last = kestrel_get_ticks();
    while (1) {
        kestrel_delay_until(&last, 10U); /* runs every 10 ms */
    }
}

int main(void)
{
    clock_setup_72MHz();
    systick_init(SystemCoreClock);
    kestrel_new_task(worker, NULL, 1U);
    kestrel_start(); /* never returns */
}
```

On wren the same program needs only `#include "wren.h"` and the last two lines of `main()`. More in [`examples/`](examples/) (blinky, mutex, queue, interrupt-to-task) and [`examples/wren/`](examples/wren/). Full API: [docs/API.md](docs/API.md).

---

## Roadmap

| | Milestone | Status |
|---|---|---|
| M0 | Bare-metal foundation: startup, linker script, clock, UART | ✅ |
| M1 | First context switch, cooperative `yield` | ✅ |
| M2 | Preemption, `BASEPRI` critical sections | ✅ |
| M3 | Priorities, `delay` / `delay_until`, idle task | ✅ |
| M4 | Semaphores, mutexes with priority inheritance, queues | ✅ |
| M5 | Lazy FPU context, ISR-safe API | ✅ |
| M6 | Benchmarks, jitter under load, FreeRTOS comparison · **v1.0** | ✅ |
| — | RISC-V port on the wren-rv32 CPU | ✅ |

Possible extensions: external interrupts and benchmarks on the RISC-V port, MPU isolation, HardFault reports, UART shell on the STM32.

---

## Known limitations

- Priority inheritance is single-level and assumes one mutex held at a time.
- If a waiter times out, the mutex owner keeps the raised priority until it unlocks.
- A task that returns while holding a mutex does not release it.
- Cortex-M4F: interrupts above `PORT_MAX_SYSCALL_PRIO` must not call the kernel (documented, not checked).
- RISC-V: only the machine-timer interrupt and `ecall` are handled; an external interrupt (GPIO, UART) stops the system, so peripherals cannot wake tasks yet. Critical sections mask all interrupts.
- No long-duration stress test yet.

---

## Reproducing the results

Every Cortex-M4F number in [Results](#results) comes from the firmware in [`bench/`](bench/). [bench/README.md](bench/README.md) explains what each benchmark measures, how to build, flash and read it, the expected output, and the measurement caveats. The RISC-V footprint numbers are `riscv64-unknown-elf-size` over the kernel and port object files of a `MinSizeRel` / `Release` build.

---

## References

- ARMv7-M Architecture Reference Manual; PM0214 (Cortex-M4 programming manual); RM0316 (STM32F303)
- ARM AN298 — Cortex-M4(F) lazy stacking and context switching
- *The RISC-V Instruction Set Manual*, Volume II: Privileged Architecture
- J. Yiu — *The Definitive Guide to ARM Cortex-M3 and Cortex-M4 Processors*
- J. Labrosse — *µC/OS-III: The Real-Time Kernel*

## License

MIT
