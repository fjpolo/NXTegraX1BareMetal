.section .text.start, "ax"
.arm
.global _start

_start:
    /* Mask IRQ & FIQ, enter Supervisor mode */
    msr cpsr_c, #0xD3

    /* Zero .bss */
    ldr r0, =__bss_start
    ldr r1, =__bss_end
    mov r2, #0
1:
    cmp r0, r1
    strlo r2, [r0], #4
    blo 1b

    /* Stack in upper IRAM */
    ldr sp, =0x4003FFF0
    bl bpmp_main

hang:
    b hang

