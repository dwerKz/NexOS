/* Everything the portable kernel needs from a CPU port. */
#ifndef NEXOS_NX_PORT_H
#define NEXOS_NX_PORT_H

#include "nexos/nx_status.h"
#include "nexos/nx_types.h"

nx_status_t nx_port_init(void);
bool nx_port_in_isr(void);
/* False in an ISR more urgent than the syscall mask: it must not touch the kernel. */
bool nx_port_isr_may_call_kernel(void);
/* Masks kernel-aware interrupts and returns the previous mask. Nestable. */
nx_irq_state_t nx_port_irq_save(void);
void nx_port_irq_restore(nx_irq_state_t previous);
_Noreturn void nx_port_halt(void);

/* Requests a context switch; it happens once interrupts are unmasked. */
void nx_port_yield(void);
/* Builds the first context on a stack and returns the initial stack pointer. */
uint32_t *nx_port_stack_init(uint32_t *top, nx_task_fn_t entry, void *arg);
/* Starts the tick and the current task. Returns only on the host test port. */
void nx_port_start(void);
void nx_port_idle(void);
/* Monotonic time in tick-timer counts. */
uint64_t nx_port_cycles(void);
/* Places the no-access guard region at the bottom of the incoming stack. */
void nx_port_stack_guard(const uint32_t *guard);

#endif
