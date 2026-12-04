set(KESTREL_WREN_UART_DIV 0 CACHE STRING "UART divider set by the wren examples (0: keep the reset value, 115200 baud)")

kestrel_add_firmware(wren_tasks tasks/main.c)
target_compile_definitions(wren_tasks PRIVATE WREN_UART_DIV=${KESTREL_WREN_UART_DIV})
