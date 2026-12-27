/*
 * Saved context from tcb->sp upwards: R4-R11, EXC_RETURN, [S16-S31],
 * then the hardware frame. See docs/architecture/context-switching.md.
 */
#include "nx_config.h"

    .syntax unified
    .cpu cortex-m4
    .fpu fpv4-sp-d16
    .thumb

    .section .text.PendSV_Handler, "ax", %progbits
    .global PendSV_Handler
    .type PendSV_Handler, %function
PendSV_Handler:
    mrs     r0, psp
    isb
    tst     lr, #0x10               /* bit 4 clear: task has FP context */
    it      eq
    vstmdbeq r0!, {s16-s31}         /* also triggers the lazy S0-S15 save */
    stmdb   r0!, {r4-r11, lr}
    ldr     r1, =nx_current
    ldr     r2, [r1]
    str     r0, [r2]                /* prev->sp */

    mov     r0, #NX_CONFIG_MAX_SYSCALL_PRIORITY
    msr     basepri, r0
    dsb
    isb
    bl      nx_sched_select
    movs    r0, #0                  /* PendSV only runs with BASEPRI 0 */
    msr     basepri, r0

    ldr     r1, =nx_current
    ldr     r2, [r1]
    ldr     r0, [r2]                /* next->sp */
    ldmia   r0!, {r4-r11, lr}
    tst     lr, #0x10
    it      eq
    vldmiaeq r0!, {s16-s31}
    msr     psp, r0
    isb
    bx      lr
    .size PendSV_Handler, . - PendSV_Handler

/* Drops the boot stack and FP state, then enters the first task through SVC. */
    .section .text.nx_port_start_first, "ax", %progbits
    .global nx_port_start_first
    .type nx_port_start_first, %function
nx_port_start_first:
    ldr     r0, =0xE000ED08         /* VTOR */
    ldr     r0, [r0]
    ldr     r0, [r0]                /* initial MSP */
    msr     msp, r0
    movs    r0, #0
    msr     control, r0             /* clears FPCA */
    isb
    msr     basepri, r0
    cpsie   i
    dsb
    isb
    svc     #0
    b       .
    .size nx_port_start_first, . - nx_port_start_first

    .section .text.SVC_Handler, "ax", %progbits
    .global SVC_Handler
    .type SVC_Handler, %function
SVC_Handler:
    ldr     r1, =nx_current
    ldr     r2, [r1]
    ldr     r0, [r2]
    ldmia   r0!, {r4-r11, lr}
    msr     psp, r0
    isb
    bx      lr
    .size SVC_Handler, . - SVC_Handler

/* Passes the stacked frame and EXC_RETURN to C; runs on MSP. */
    .section .text.nx_fault_vectors, "ax", %progbits
    .global HardFault_Handler
    .global MemManage_Handler
    .global BusFault_Handler
    .global UsageFault_Handler
    .type HardFault_Handler, %function
    .type MemManage_Handler, %function
    .type BusFault_Handler, %function
    .type UsageFault_Handler, %function
HardFault_Handler:
MemManage_Handler:
BusFault_Handler:
UsageFault_Handler:
    tst     lr, #4
    ite     eq
    mrseq   r0, msp
    mrsne   r0, psp
    mov     r1, lr
    b       nx_fault_entry
