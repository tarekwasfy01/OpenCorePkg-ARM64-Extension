ENTRY(_start)

MEMORY {
    FLASH (rx) : ORIGIN = 0x00000000, LENGTH = 64M
    RAM (rw)   : ORIGIN = 0x40000000, LENGTH = 128M
}

SECTIONS {
    .text : {
        KEEP(*(.text.boot))
        KEEP(*(.text.vectors))
        *(.text .text.*)
    } > FLASH
    .rodata : { *(.rodata .rodata.*) } > FLASH
    .data : {
        __data_start = .;
        *(.data .data.*)
        *(.got .got.*)
        __data_end = .;
    } > RAM AT > FLASH
    __data_load = LOADADDR(.data);
    .bss (NOLOAD) : {
        __bss_start = .;
        *(.bss .bss.* COMMON)
        __bss_end = .;
    } > RAM
    .stack (NOLOAD) : ALIGN(16) {
        . += 0x4000;
        __stack_top = .;
    } > RAM
    /DISCARD/ : { *(.comment .note.GNU-stack .eh_frame .eh_frame_hdr) }
}

ASSERT(_start == ORIGIN(FLASH), "The first instruction must be the reset entry")
