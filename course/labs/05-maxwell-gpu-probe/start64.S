.section .text.start64, "ax"
.global _start64

_start64:
    msr daifset, #0xf
    msr cptr_el3, xzr
    mov x0, #(3 << 20)
    msr cpacr_el1, x0
    ldr x0, =el3_vectors
    msr vbar_el3, x0
    isb

    ldr x0, =_stack64_top
    mov sp, x0

    ldr x0, =__bss64_start
    ldr x1, =__bss64_end
1:
    cmp x0, x1
    b.hs 2f
    str xzr, [x0], #8
    b 1b
2:
    ldr x0, =mmu_l1_table
    ldr x1, =0x0000000000000401
    str x1, [x0, #0]
    ldr x1, =0x0000000040000401
    str x1, [x0, #8]
    ldr x1, =0x0000000080000705
    str x1, [x0, #16]
    ldr x1, =0x00000000C0000705
    str x1, [x0, #24]
    dsb sy

    /* Enable Cortex-A57 hardware cache coherency (CPUECTLR_EL1.SMPEN = 1) */
    mrs x1, S3_1_c15_c2_1
    orr x1, x1, #(1 << 6)
    msr S3_1_c15_c2_1, x1
    isb

    ldr x1, =0x000000000000FF00
    msr mair_el3, x1
    ldr x1, =0x80803520
    msr tcr_el3, x1
    msr ttbr0_el3, x0
    dsb sy
    isb
    tlbi alle3
    ic iallu
    dsb sy
    isb
    mrs x1, sctlr_el3
    orr x1, x1, #(1 << 0)
    orr x1, x1, #(1 << 2)
    orr x1, x1, #(1 << 12)
    msr sctlr_el3, x1
    isb

    bl kernel64_main

3:
    wfe
    b 3b

.align 11
el3_vectors:
    .rept 16
    b el3_fault
    .space 124
    .endr

el3_fault:
    /* Paint fb0 RED (0xFFD32F2F) on any EL3 exception */
    ldr x0, =0x80080000
    ldr w1, [x0, #4]        /* h->fb0 */
    movz w2, #0x2F2F
    movk w2, #0xFFD3, lsl #16
    ldr w3, =(720 * 1280)
4:
    str w2, [x1]
    dc cvac, x1
    add x1, x1, #4
    subs w3, w3, #1
    b.ne 4b
    dsb sy
5:
    wfe
    b 5b

.section .bss
.align 12
mmu_l1_table:
    .space 4096

