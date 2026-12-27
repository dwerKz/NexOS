/* Register capture for HardFault, MemManage, BusFault and UsageFault. */
#ifndef NX_FAULT_H
#define NX_FAULT_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t r0, r1, r2, r3, r12, lr, pc, xpsr; /* valid if frame_valid */
    uint32_t cfsr, hfsr, mmfar, bfar, exc_return;
    const char *task; /* NULL before the kernel starts */
    bool frame_valid;
} nx_fault_info_t;

/* Runs in the fault handler; the CPU is halted when it returns. */
typedef void (*nx_fault_hook_t)(const nx_fault_info_t *info);
void nx_fault_set_hook(nx_fault_hook_t hook);

#endif
