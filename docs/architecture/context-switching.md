# Cortex-M4F context switching

Tasks run in Thread mode on PSP. Exceptions run on MSP. SysTick only updates time and sets
`ICSR.PENDSVSET`; all switching happens in PendSV at the lowest priority, after other ISRs finish.

## Saved context, from the TCB's `sp` toward higher addresses

| Words | Content | Saved by |
|---|---|---|
| 8 | R4-R11 | PendSV |
| 1 | EXC_RETURN | PendSV |
| 16 | S16-S31, only if EXC_RETURN bit 4 = 0 | PendSV |
| 8 | R0, R1, R2, R3, R12, LR, PC, xPSR | hardware |
| 18 | S0-S15, FPSCR, reserved, only if bit 4 = 0 | hardware (lazy) |
| 0-1 | alignment padding, flagged by stacked xPSR bit 9 | hardware |

Without FPU use: 17 words (68 B), plus padding. With FPU: 51 words (204 B), plus padding.

## Initial frame (17 words, stack top aligned to 8)

xPSR = 0x01000000 (Thumb bit) · PC = entry with bit 0 cleared · LR = task-exit trap · R12, R3-R1 = 0 ·
R0 = argument · EXC_RETURN = 0xFFFFFFFD (Thread, PSP, basic frame) · R11-R4 = 0.

## First task

`nx_kernel_start` resets MSP, clears CONTROL.FPCA, enables interrupts and executes `svc 0`.
`SVC_Handler` pops R4-R11 and EXC_RETURN from the first task, loads PSP, and returns with `bx lr`.
SVC stays at a priority BASEPRI does not mask.

## PendSV

```
mrs   r0, psp
isb
tst   lr, #0x10
it    eq
vstmdbeq r0!, {s16-s31}
stmdb r0!, {r4-r11, lr}
store r0 -> current->sp
basepri = 0x50 ; dsb ; isb
bl    nx_sched_select          @ changes current
basepri = 0
r0 = current->sp
ldmia r0!, {r4-r11, lr}
tst   lr, #0x10
it    eq
vldmiaeq r0!, {s16-s31}
msr   psp, r0
isb
bx    lr
```

## Sequence

```mermaid
sequenceDiagram
  participant A as Task A
  participant CPU
  participant P as PendSV
  participant B as Task B
  A->>CPU: blocks, or tick preempts
  CPU->>P: stack R0-R3, R12, LR, PC, xPSR on PSP
  P->>P: save R4-R11, EXC_RETURN, S16-S31
  P->>P: nx_sched_select
  P->>CPU: restore B, set PSP
  CPU->>B: unstack and resume
```

## Verified by `tests/architecture/context.c` (QEMU and Renode)

First task start; R4-R12, S0-S3 and S16-S31 preserved across switches in FPU and non-FPU tasks; each
PSP inside its own stack; immediate preemption; ISR wake-up; nested interrupts; task return.
S4-S15 and FPSCR are not checked individually.
