/* Build-time kernel configuration. Ranges are checked in kernel/core/kernel.c. */
#ifndef NX_CONFIG_H
#define NX_CONFIG_H

#define NX_CONFIG_MAX_PRIORITIES 32u /* 2..32: one bit each in the ready bitmap */
#define NX_CONFIG_MAX_TASKS 16u      /* including the idle and service tasks */
#define NX_CONFIG_TICK_HZ 1000u
#ifndef NX_CONFIG_CPU_HZ
#define NX_CONFIG_CPU_HZ 16000000u /* SysTick clock of an STM32F446 after reset */
#endif
#define NX_CONFIG_PRIO_BITS 4u /* NVIC priority bits on the STM32F446 */
/* No suffix: context_switch.S uses it too. */
#define NX_CONFIG_MAX_SYSCALL_PRIORITY 0x50

#define NX_CONFIG_EDF_PRIORITY 16u     /* this level is ordered by deadline */
#define NX_CONFIG_SERVICE_PRIORITY 31u /* timer and deferred-work task */
#define NX_CONFIG_MIN_STACK_WORDS 96u
#define NX_CONFIG_SERVICE_STACK_WORDS 256u
#define NX_CONFIG_DEFER_DEPTH 8u
#define NX_CONFIG_POOL_MAX_BLOCKS 256u
#define NX_CONFIG_TRACE_DEPTH 256u

/* Optional per-switch work. Each can be set to 0 to measure its cost. */
#ifndef NX_CONFIG_STACK_CHECK
#define NX_CONFIG_STACK_CHECK 1
#endif
#ifndef NX_CONFIG_MPU_GUARD
#define NX_CONFIG_MPU_GUARD 1
#endif
#ifndef NX_CONFIG_RUNTIME_STATS
#define NX_CONFIG_RUNTIME_STATS 1
#endif
#ifndef NX_CONFIG_TRACE
#define NX_CONFIG_TRACE 1
#endif

#endif
