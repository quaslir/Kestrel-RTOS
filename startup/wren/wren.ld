ENTRY(_start)

MEMORY {
    RAM (rwx) : ORIGIN = 0x00000000, LENGTH = WREN_RAM_BYTES
}

SECTIONS {
    .text : {
        KEEP(*(.text.start))
        *(.text) *(.text.*)
    } > RAM

    .rodata : ALIGN(4) {
        *(.rodata) *(.rodata.*) *(.srodata) *(.srodata.*)
    } > RAM

    .data : ALIGN(4) {
        *(.data) *(.data.*) *(.sdata) *(.sdata.*)
    } > RAM

    .bss (NOLOAD) : ALIGN(16) {
        __bss_start = .;
        *(.bss) *(.bss.*) *(.sbss) *(.sbss.*) *(COMMON)
        . = ALIGN(4);
        __bss_end = .;
    } > RAM

    __stack_top = ORIGIN(RAM) + LENGTH(RAM);
    ASSERT(__bss_end + 1024 <= __stack_top, "wren: less than 1 KiB left for the startup stack")

    /DISCARD/ : { *(.comment) *(.riscv.attributes) *(.note*) *(.eh_frame*) }
}
