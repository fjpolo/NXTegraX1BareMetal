.section .text.boot, "ax"
.global _start
.arm

_start:
    msr cpsr_c, #0xD3
    ldr sp, =_stack_top

    ldr r0, =__bss_start
    ldr r1, =__bss_end
    mov r2, #0
1:
    cmp r0, r1
    bhs 2f
    str r2, [r0], #4
    b 1b
2:
    bl bpmp_main

3:
    b 3b

