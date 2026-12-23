.section .text.start, "ax"
.arm
.global _start

_start:
    /* Disable IRQ & FIQ, enter Supervisor mode */
    msr cpsr_c, #0xD3

    /* Clear BSS */
    ldr r0, =__bss_start
    ldr r1, =__bss_end
    mov r2, #0
1:
    cmp r0, r1
    strlo r2, [r0], #4
    blo 1b

    /* Set BPMP stack in upper IRAM (safe below Hekate/payload area) */
    ldr sp, =0x4003FFF0

    bl bpmp_main

hang:
    b hang

