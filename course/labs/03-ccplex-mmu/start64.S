.section .text.start64, "ax"
.global _start64

_start64:
    msr daifset, #0xf
    msr cptr_el3, xzr
    mov x0, #(3 << 20)
    msr cpacr_el1, x0
    isb

    ldr x0, =_stack64_top
    mov sp, x0

    /* Clear BSS BEFORE populating MMU table */
    ldr x0, =__bss64_start
    ldr x1, =__bss64_end
1:
    cmp x0, x1
    b.hs 2f
    str xzr, [x0], #8
    b 1b
2:
    /* 4 x 1 GiB identity L1 block descriptors */
    ldr x0, =mmu_l1_table
    ldr x1, =0x0000000000000401   /* 0x00000000..0x3FFFFFFF: Device-nGnRnE */
    str x1, [x0, #0]
    ldr x1, =0x0000000040000401   /* 0x40000000..0x7FFFFFFF: Device-nGnRnE */
    str x1, [x0, #8]
    ldr x1, =0x0000000080000705   /* 0x80000000..0xBFFFFFFF: Normal WB Cacheable */
    str x1, [x0, #16]
    ldr x1, =0x00000000C0000705   /* 0xC0000000..0xFFFFFFFF: Normal WB Cacheable */
    str x1, [x0, #24]
    dsb sy

    /* Enable Cortex-A57 hardware cache coherency (CPUECTLR_EL1.SMPEN = 1)
     * BEFORE enabling D-cache */
    mrs x1, S3_1_c15_c2_1
    orr x1, x1, #(1 << 6)
    msr S3_1_c15_c2_1, x1
    isb

    /* Enable MMU + I-Cache + D-Cache in EL3 */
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
    orr x1, x1, #(1 << 0)         /* M: MMU enable */
    orr x1, x1, #(1 << 2)         /* C: D-cache enable */
    orr x1, x1, #(1 << 12)        /* I: I-cache enable */
    msr sctlr_el3, x1
    isb

    bl kernel64_main

3:
    wfe
    b 3b

.section .bss
.align 12
mmu_l1_table:
    .space 4096

