# Toolchain file: GCC for bare-metal RISC-V, target wren-rv32 (RV32I + Zicsr, no M/A/C)

set(CMAKE_SYSTEM_NAME      Generic)
set(CMAKE_SYSTEM_PROCESSOR riscv32)

if(NOT DEFINED KESTREL_RISCV_PREFIX)
    foreach(prefix IN ITEMS riscv64-elf- riscv64-unknown-elf- riscv32-unknown-elf- riscv-none-elf-)
        find_program(_kestrel_riscv_gcc ${prefix}gcc)
        if(_kestrel_riscv_gcc)
            set(KESTREL_RISCV_PREFIX ${prefix})
            break()
        endif()
        unset(_kestrel_riscv_gcc CACHE)
    endforeach()
endif()
if(NOT KESTREL_RISCV_PREFIX)
    message(FATAL_ERROR "No RISC-V GCC found; pass -DKESTREL_RISCV_PREFIX=<prefix>-")
endif()
set(KESTREL_RISCV_PREFIX ${KESTREL_RISCV_PREFIX} CACHE STRING "RISC-V toolchain prefix")

set(CMAKE_C_COMPILER   ${KESTREL_RISCV_PREFIX}gcc)
set(CMAKE_ASM_COMPILER ${KESTREL_RISCV_PREFIX}gcc)

find_program(CMAKE_OBJCOPY ${KESTREL_RISCV_PREFIX}objcopy REQUIRED)
find_program(CMAKE_SIZE    ${KESTREL_RISCV_PREFIX}size    REQUIRED)

set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

set(KESTREL_PORT rv32 CACHE STRING "Kestrel port (port/<name>)")

set(KESTREL_MCU_FLAGS "-march=rv32i_zicsr -mabi=ilp32")

set(CMAKE_C_FLAGS_INIT   "${KESTREL_MCU_FLAGS} -ffreestanding -ffunction-sections -fdata-sections -fno-common")
set(CMAKE_ASM_FLAGS_INIT "${KESTREL_MCU_FLAGS} -x assembler-with-cpp")

set(CMAKE_EXE_LINKER_FLAGS_INIT "${KESTREL_MCU_FLAGS} -nostdlib -nostartfiles -Wl,--gc-sections")
set(CMAKE_C_STANDARD_LIBRARIES "-lgcc")

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
