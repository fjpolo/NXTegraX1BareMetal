.section .text.start64, "ax"
.global _start64

_start64:
    msr daifset, #0xf
    msr cptr_el3, xzr
    mov x0, #(3 << 20)
    msr cpacr_el1, x0
    isb

    /* Per-core 64 KiB stack */
    mrs x0, mpidr_el1
    and x0, x0, #3
    ldr x1, =_stack64_top
    lsl x2, x0, #16
    sub x1, x1, x2
    mov sp, x1

    cbnz x0, wait_mmu_ready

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

    bl enable_mmu_caches
    bl kernel64_main
    b 3f

wait_mmu_ready:
    wfe
    ldr x1, =g_smp_ready
    ldr w2, [x1]
    cbz w2, wait_mmu_ready
    bl enable_mmu_caches
    mrs x0, mpidr_el1
    and x0, x0, #3
    bl secondary_main

3:
    wfe
    b 3b

enable_mmu_caches:
    /* Enable Cortex-A57 hardware cache coherency (CPUECTLR_EL1.SMPEN = 1)
     * BEFORE enabling D-cache, so Cores 0..3 snoop each other's L1 caches */
    mrs x1, S3_1_c15_c2_1
    orr x1, x1, #(1 << 6)
    msr S3_1_c15_c2_1, x1
    isb

    ldr x0, =mmu_l1_table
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
    ret

.section .bss
.align 12
mmu_l1_table:
    .space 4096

