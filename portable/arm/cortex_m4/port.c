/* Cortex-M4F port: priorities, critical sections, tick, stack guard, context. */
#include "nexos/nx_kernel.h"
#include "nexos/nx_assert.h"
#include "nx_internal.h"

#define REG32(a) (*(volatile uint32_t *)(a))
#define REG8(a) (*(volatile uint8_t *)(a))
#define ICSR REG32(0xE000ED04u)
#define ICSR_PENDSVSET (1u << 28)
#define ICSR_PENDSTSET (1u << 26)
#define SCB_AIRCR REG32(0xE000ED0Cu)
#define SCB_SHCSR REG32(0xE000ED24u)
#define SCB_SVC_PRIO REG8(0xE000ED1Fu)
#define SCB_PENDSV_PRIO REG8(0xE000ED22u)
#define SCB_SYSTICK_PRIO REG8(0xE000ED23u)
#define SYST_CSR REG32(0xE000E010u)
#define SYST_RVR REG32(0xE000E014u)
#define SYST_CVR REG32(0xE000E018u)
#define MPU_CTRL REG32(0xE000ED94u)
#define MPU_RBAR REG32(0xE000ED9Cu)
#define MPU_RASR REG32(0xE000EDA0u)

#define LOWEST_PRIO ((uint8_t)(0xFFu << (8 - NX_CONFIG_PRIO_BITS)))
#define TICK_RELOAD (NX_CONFIG_CPU_HZ / NX_CONFIG_TICK_HZ)
_Static_assert(TICK_RELOAD - 1u <= 0xFFFFFFu, "SysTick reload is 24 bits");

extern _Noreturn void nx_port_start_first(void);
void SysTick_Handler(void);

nx_status_t nx_port_init(void)
{
    SCB_AIRCR = 0x05FA0000u; /* PRIGROUP 0: all implemented bits preempt */

    /* Unimplemented priority bits read back as zero, so count what sticks. */
    SCB_PENDSV_PRIO = 0xFFu;
    uint32_t implemented = 0u;
    for (uint32_t v = SCB_PENDSV_PRIO; v != 0u; v = (v << 1) & 0xFFu) {
        implemented++;
    }
    if (implemented < NX_CONFIG_PRIO_BITS) {
        return NX_ERR_PORT;
    }

    SCB_PENDSV_PRIO = LOWEST_PRIO;
    SCB_SYSTICK_PRIO = LOWEST_PRIO;
    SCB_SVC_PRIO = 0u;
    SCB_SHCSR |= (1u << 16) | (1u << 17) | (1u << 18); /* mem, bus, usage faults */
    return NX_OK;
}

static uint32_t ipsr(void)
{
    uint32_t value;
    __asm volatile("mrs %0, ipsr" : "=r"(value));
    return value;
}

bool nx_port_in_isr(void) { return ipsr() != 0u; }

bool nx_port_isr_may_call_kernel(void)
{
    const uint32_t n = ipsr();
    if (n == 0u) {
        return true;
    }
    if (n < 4u) {
        return false; /* NMI and HardFault preempt everything */
    }
    const uint8_t priority = n >= 16u ? REG8(0xE000E400u + n - 16u) : REG8(0xE000ED18u + n - 4u);
    return priority >= NX_CONFIG_MAX_SYSCALL_PRIORITY;
}

nx_irq_state_t nx_port_irq_save(void)
{
    uint32_t previous;
    __asm volatile("mrs %0, basepri" : "=r"(previous));
    /* basepri_max only ever raises the mask, so a stricter caller keeps it. */
    __asm volatile("msr basepri_max, %0\n dsb\n isb"
                   :
                   : "r"((uint32_t)NX_CONFIG_MAX_SYSCALL_PRIORITY)
                   : "memory");
    return previous;
}

void nx_port_irq_restore(nx_irq_state_t previous)
{
    /* The isb makes a pending PendSV run before the next instruction. */
    __asm volatile("msr basepri, %0\n isb" : : "r"(previous) : "memory");
}

_Noreturn void nx_port_halt(void)
{
    __asm volatile("cpsid i" ::: "memory");
    for (;;) {
    }
}

void nx_port_yield(void)
{
    ICSR = ICSR_PENDSVSET;
    __asm volatile("dsb\n isb" ::: "memory");
}

static void task_exit_trap(void)
{
    /* Reached when a task function returns. */
    NX_ASSERT(nx_task_delete(NULL) == NX_OK);
    for (;;) {
    }
}

uint32_t *nx_port_stack_init(uint32_t *top, nx_task_fn_t entry, void *arg)
{
    uint32_t *sp = (uint32_t *)((uintptr_t)top & ~(uintptr_t)7u);
    *--sp = 0x01000000u; /* xPSR: Thumb */
    *--sp = (uint32_t)(uintptr_t)entry & ~1u;
    *--sp = (uint32_t)(uintptr_t)task_exit_trap;
    *--sp = 0u; /* R12 */
    *--sp = 0u; /* R3 */
    *--sp = 0u; /* R2 */
    *--sp = 0u; /* R1 */
    *--sp = (uint32_t)(uintptr_t)arg;
    *--sp = 0xFFFFFFFDu; /* EXC_RETURN: thread mode, PSP, no FP frame */
    for (int i = 0; i < 8; ++i) {
        *--sp = 0u; /* R11..R4 */
    }
    return sp;
}

void nx_port_stack_guard(const uint32_t *guard)
{
    /* Region 7, 32 bytes, execute-never, no access even when privileged. */
    MPU_RBAR = (uint32_t)(uintptr_t)guard | (1u << 4) | 7u;
    MPU_RASR = (1u << 28) | (4u << 1) | 1u;
    __asm volatile("dsb\n isb" ::: "memory");
}

void nx_port_start(void)
{
#if NX_CONFIG_MPU_GUARD
    MPU_CTRL = (1u << 2) | 1u; /* enable, default map for privileged code */
#endif
    SYST_RVR = TICK_RELOAD - 1u;
    SYST_CVR = 0u;
    SYST_CSR = 7u;
    nx_port_start_first();
}

void nx_port_idle(void) { __asm volatile("wfi"); }

uint64_t nx_port_cycles(void)
{
    /* VAL is UNKNOWN until the timer is configured (Renode returns > reload). */
    if ((SYST_CSR & 1u) == 0u) {
        return 0u;
    }
    const nx_irq_state_t irq = nx_port_irq_save();
    uint64_t ticks = nx_time_ticks64();
    uint32_t value = SYST_CVR;
    if ((ICSR & ICSR_PENDSTSET) != 0u) { /* wrapped, tick not yet counted */
        value = SYST_CVR;
        ticks++;
    }
    nx_port_irq_restore(irq);
    /*
     * The tick pends on the 1 -> 0 step, so 0 is the first count of the new
     * period. This also gives 0 before the timer has been started.
     */
    return ticks * TICK_RELOAD + (value == 0u ? 0u : TICK_RELOAD - value);
}

void SysTick_Handler(void)
{
    const nx_irq_state_t irq = nx_port_irq_save();
    nx_sched_tick();
    nx_port_irq_restore(irq);
}
