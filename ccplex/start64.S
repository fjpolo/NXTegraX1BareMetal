.section .text.start64, "ax"
.global _start64

_start64:
    /* Mask all interrupts */
    msr daifset, #0xf

    /* Enable FP/SIMD in EL3 (CPTR_EL3.TFP = 0) and EL1/EL2 (CPACR_EL1.FPEN = 3) */
    msr cptr_el3, xzr
    mov x0, #(3 << 20)
    msr cpacr_el1, x0
    isb

    /* Set per-core 64 KiB stack: sp = _stack64_top - core_id * 0x10000 */
    mrs x0, mpidr_el1
    and x0, x0, #3
    ldr x1, =_stack64_top
    lsl x2, x0, #16
    sub x1, x1, x2
    mov sp, x1

    /* Core 0 clears BSS and builds the identity MMU table BEFORE enabling MMU */
    cbnz x0, wait_mmu_ready

    ldr x0, =__bss64_start
    ldr x1, =__bss64_end
1:
    cmp x0, x1
    b.hs 2f
    str xzr, [x0], #8
    b 1b
2:
    /* Set up 4x 1GiB block identity MMU table (4 KiB granule, 32-bit PA):
     *   0x00000000..0x7FFFFFFF -> Device-nGnRnE (AttrIdx=0)
     *   0x80000000..0xFFFFFFFF -> Normal WB Cacheable (AttrIdx=1)
     */
    ldr x0, =mmu_l1_table
    ldr x1, =0x0000000000000401   /* 0x00000000: Device */
    str x1, [x0, #0]
    ldr x1, =0x0000000040000401   /* 0x40000000: Device (IRAM + MMIO) */
    str x1, [x0, #8]
    ldr x1, =0x0000000080000705   /* 0x80000000: Normal WB Cacheable */
    str x1, [x0, #16]
    ldr x1, =0x00000000C0000705   /* 0xC0000000: Normal WB Cacheable */
    str x1, [x0, #24]
    dsb sy

    /* Enable MMU + Caches on Core 0 */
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
    dsb sy
    isb
    ret

.section .bss
.align 12
mmu_l1_table:
    .space 4096

