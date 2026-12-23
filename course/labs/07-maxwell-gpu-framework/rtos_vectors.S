.section .text.vectors, "ax"
.global rtos_vectors
.global rtos_start_first_task
.global rtos_yield_trap

.macro SAVE_CONTEXT
    sub sp, sp, #272
    stp x0,  x1,  [sp, #(0 * 16)]
    stp x2,  x3,  [sp, #(1 * 16)]
    stp x4,  x5,  [sp, #(2 * 16)]
    stp x6,  x7,  [sp, #(3 * 16)]
    stp x8,  x9,  [sp, #(4 * 16)]
    stp x10, x11, [sp, #(5 * 16)]
    stp x12, x13, [sp, #(6 * 16)]
    stp x14, x15, [sp, #(7 * 16)]
    stp x16, x17, [sp, #(8 * 16)]
    stp x18, x19, [sp, #(9 * 16)]
    stp x20, x21, [sp, #(10 * 16)]
    stp x22, x23, [sp, #(11 * 16)]
    stp x24, x25, [sp, #(12 * 16)]
    stp x26, x27, [sp, #(13 * 16)]
    stp x28, x29, [sp, #(14 * 16)]
    mrs x0, elr_el3
    mrs x1, spsr_el3
    str x30, [sp, #(15 * 16 + 0)]
    str x0,  [sp, #(15 * 16 + 8)]
    str x1,  [sp, #(16 * 16 + 0)]
.endm

.macro RESTORE_CONTEXT
    ldr x1,  [sp, #(16 * 16 + 0)]
    ldr x0,  [sp, #(15 * 16 + 8)]
    ldr x30, [sp, #(15 * 16 + 0)]
    msr spsr_el3, x1
    msr elr_el3,  x0
    ldp x28, x29, [sp, #(14 * 16)]
    ldp x26, x27, [sp, #(13 * 16)]
    ldp x24, x25, [sp, #(12 * 16)]
    ldp x22, x23, [sp, #(11 * 16)]
    ldp x20, x21, [sp, #(10 * 16)]
    ldp x18, x19, [sp, #(9 * 16)]
    ldp x16, x17, [sp, #(8 * 16)]
    ldp x14, x15, [sp, #(7 * 16)]
    ldp x12, x13, [sp, #(6 * 16)]
    ldp x10, x11, [sp, #(5 * 16)]
    ldp x8,  x9,  [sp, #(4 * 16)]
    ldp x6,  x7,  [sp, #(3 * 16)]
    ldp x4,  x5,  [sp, #(2 * 16)]
    ldp x2,  x3,  [sp, #(1 * 16)]
    ldp x0,  x1,  [sp, #(0 * 16)]
    add sp, sp, #272
    eret
.endm

.balign 2048
rtos_vectors:
    /* Current EL with SP0 */
    .balign 0x80
    b .
    .balign 0x80
    b .
    .balign 0x80
    b .
    .balign 0x80
    b .

    /* Current EL with SPx */
    .balign 0x80
    b rtos_sync_handler
    .balign 0x80
    b rtos_irq_handler
    .balign 0x80
    b rtos_irq_handler
    .balign 0x80
    b .

    /* Lower EL AArch64 */
    .balign 0x80
    b .
    .balign 0x80
    b .
    .balign 0x80
    b .
    .balign 0x80
    b .

    /* Lower EL AArch32 */
    .balign 0x80
    b .
    .balign 0x80
    b .
    .balign 0x80
    b .
    .balign 0x80
    b .

rtos_sync_handler:
    SAVE_CONTEXT
    mov x0, sp
    bl rtos_on_yield
    mov sp, x0
    RESTORE_CONTEXT

rtos_irq_handler:
    SAVE_CONTEXT
    mov x0, sp
    bl rtos_on_irq
    mov sp, x0
    RESTORE_CONTEXT

rtos_start_first_task:
    mov sp, x0
    RESTORE_CONTEXT

rtos_yield_trap:
    svc #0
    ret

