#include "nx_fault.h"

#include <stddef.h>

#include "nx_internal.h"

#define REG32(a) (*(volatile uint32_t *)(a))

static nx_fault_hook_t fault_hook;

void nx_fault_set_hook(nx_fault_hook_t hook) { fault_hook = hook; }

_Noreturn void nx_fault_entry(const uint32_t *frame, uint32_t exc_return);

_Noreturn void nx_fault_entry(const uint32_t *frame, uint32_t exc_return)
{
    REG32(0xE000ED94u) = 0u; /* MPU off: the frame may sit in a guard region */
    nx_fault_info_t info = {.cfsr = REG32(0xE000ED28u),
                            .hfsr = REG32(0xE000ED2Cu),
                            .mmfar = REG32(0xE000ED34u),
                            .bfar = REG32(0xE000ED38u),
                            .exc_return = exc_return,
                            .task = nx_current != NULL ? nx_current->name : NULL};
    const uintptr_t address = (uintptr_t)frame;
    if (address >= 0x20000000u && address <= 0x20020000u - 32u && address % 4u == 0u) {
        info.r0 = frame[0];
        info.r1 = frame[1];
        info.r2 = frame[2];
        info.r3 = frame[3];
        info.r12 = frame[4];
        info.lr = frame[5];
        info.pc = frame[6];
        info.xpsr = frame[7];
        info.frame_valid = true;
    }
    if (fault_hook != NULL) {
        fault_hook(&info);
    }
    nx_port_halt();
}
