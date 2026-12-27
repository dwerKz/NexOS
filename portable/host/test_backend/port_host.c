/* A switch request is honoured when interrupts are unmasked, as with PendSV. */
#include <stdlib.h>

#include "host_port.h"
#include "nx_internal.h"

static bool masked, in_isr, pending;
static bool isr_may_call = true;
static nx_status_t init_result = NX_OK;
static uint64_t cycles;

void host_port_set_in_isr(bool value) { in_isr = value; }
void host_port_set_isr_may_call(bool value) { isr_may_call = value; }
void host_port_set_init_result(nx_status_t result) { init_result = result; }
bool host_port_irqs_masked(void) { return masked; }

nx_status_t nx_port_init(void) { return init_result; }
bool nx_port_in_isr(void) { return in_isr; }
bool nx_port_isr_may_call_kernel(void) { return isr_may_call; }

nx_irq_state_t nx_port_irq_save(void)
{
    const nx_irq_state_t previous = masked ? 1u : 0u;
    masked = true;
    return previous;
}

void nx_port_irq_restore(nx_irq_state_t previous)
{
    masked = (previous != 0u);
    if (!masked && pending) {
        pending = false;
        masked = true;
        nx_sched_select();
        masked = false;
    }
}

_Noreturn void nx_port_halt(void) { abort(); }
void nx_port_yield(void) { pending = true; }

uint32_t *nx_port_stack_init(uint32_t *top, nx_task_fn_t entry, void *arg)
{
    (void)entry;
    (void)arg;
    return top;
}

void nx_port_start(void) {}
void nx_port_idle(void) {}
uint64_t nx_port_cycles(void) { return cycles += 10u; }
void nx_port_stack_guard(const uint32_t *guard) { (void)guard; }
