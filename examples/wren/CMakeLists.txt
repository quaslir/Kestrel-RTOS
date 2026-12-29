set(KESTREL_WREN_UART_DIV 0 CACHE STRING "UART divider set by the wren examples (0: keep the reset value, 115200 baud)")
set(KESTREL_WREN_STEP 500 CACHE STRING "Delay step in ticks for the wren_queue example")

kestrel_add_firmware(wren_tasks tasks/main.c)
target_compile_definitions(wren_tasks PRIVATE WREN_UART_DIV=${KESTREL_WREN_UART_DIV})

kestrel_add_firmware(wren_demo demo/main.c)
target_compile_definitions(wren_demo PRIVATE WREN_UART_DIV=${KESTREL_WREN_UART_DIV})

kestrel_add_firmware(wren_queue queue/main.c)
target_compile_definitions(wren_queue PRIVATE WREN_UART_DIV=${KESTREL_WREN_UART_DIV} STEP=${KESTREL_WREN_STEP})
