.section .text.boot, "ax"
.global _start
.type _start, %function
_start:
    msr daifset, #0xf
    ldr x0, =__stack_top
    mov sp, x0
    mrs x0, CurrentEL
    cmp x0, #4
    b.ne unexpected_el

    adr x0, vectors
    msr vbar_el1, x0
    isb

    ldr x0, =__data_load
    ldr x1, =__data_start
    ldr x2, =__data_end
1:
    cmp x1, x2
    b.hs 2f
    ldrb w3, [x0], #1
    strb w3, [x1], #1
    b 1b
2:
    ldr x1, =__bss_start
    ldr x2, =__bss_end
3:
    cmp x1, x2
    b.hs 4f
    strb wzr, [x1], #1
    b 3b
4:
    bl bare_metal_main
halt:
    dsb sy
5:
    wfi
    b 5b

unexpected_el:
    bl bare_metal_bad_level
    b halt

.section .text.vectors, "ax"
.balign 2048
vectors:
.rept 16
    b fault
    .balign 128
.endr

.section .text, "ax"
fault:
    mrs x0, esr_el1
    mrs x1, elr_el1
    bl bare_metal_fault
    b halt
