/*
 * uint32_t regs_hold(uint32_t seed, uint32_t rounds, uint32_t use_fpu)
 * Fills R4-R11 and R12 (and S0-S3, S16-S31 when use_fpu) with seeded values,
 * forces a context switch with them live, and verifies them. Returns 0 if intact.
 */
    .syntax unified
    .cpu cortex-m4
    .fpu fpv4-sp-d16
    .thumb
    .section .text.regs_hold, "ax", %progbits
    .global regs_hold
    .type regs_hold, %function
regs_hold:
    push    {r4-r11, lr}
    sub     sp, #4
    .irp n, 4,5,6,7,8,9,10,11,12
    add     r\n, r0, #\n
    .endr
    cmp     r2, #0
    beq     1f
    .irp n, 0,1,2,3,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
    add     r3, r0, #(64 + \n)
    vmov    s\n, r3
    .endr
1:
    ldr     r3, =0xE000ED04         /* ICSR */
    mov     lr, #0x10000000         /* PENDSVSET */
    str     lr, [r3]
    dsb
    isb                             /* switched out and back here */
    .irp n, 4,5,6,7,8,9,10,11,12
    add     r3, r0, #\n
    cmp     r\n, r3
    bne     9f
    .endr
    cmp     r2, #0
    beq     2f
    .irp n, 0,1,2,3,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
    vmov    r3, s\n
    sub     r3, r3, r0
    cmp     r3, #(64 + \n)
    bne     9f
    .endr
2:
    subs    r1, #1
    bne     1b
    movs    r0, #0
    b       10f
9:
    movs    r0, #1
10:
    add     sp, #4
    pop     {r4-r11, pc}
    .size regs_hold, . - regs_hold
