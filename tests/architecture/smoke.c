/*
 * On-target checks: boot, kernel init, and that BASEPRI critical sections
 * really hold back kernel-level interrupts and let more urgent ones through.
 */
#include "bsp.h"
#include "nexos/nx_kernel.h"
#include "nexos/nx_port.h"

#define REG8(a) (*(volatile uint8_t *)(a))
#define REG32(a) (*(volatile uint32_t *)(a))
#define NVIC_ISER0 REG32(0xE000E100u)
#define NVIC_ISPR0 REG32(0xE000E200u)
#define NVIC_IPR(n) REG8(0xE000E400u + (n))

static volatile uint32_t urgent_hits, kernel_level_hits;
static volatile uint32_t data_initialised = 0x1234ABCDu;
static uint32_t failures;

void EXTI0_IRQHandler(void) { urgent_hits++; }
void EXTI1_IRQHandler(void) { kernel_level_hits++; }

static uint32_t basepri(void)
{
    uint32_t v;
    __asm volatile("mrs %0, basepri" : "=r"(v));
    return v;
}

static void sync(void) { __asm volatile("dsb\n isb" ::: "memory"); }

static void check(bool ok, const char *name)
{
    bsp_puts(ok ? "ok   " : "FAIL ");
    bsp_puts(name);
    bsp_puts("\n");
    failures += ok ? 0u : 1u;
}

int main(void)
{
    bsp_console_init();
    check(data_initialised == 0x1234ABCDu, ".data copied by startup");
    check(nx_kernel_init() == NX_OK, "kernel init");
    check(nx_kernel_init() == NX_ERR_STATE, "second init rejected");
    check(REG8(0xE000ED22u) == 0xF0u, "PendSV at lowest priority");
    check(REG8(0xE000ED23u) == 0xF0u, "SysTick at lowest priority");

    NVIC_IPR(6) = 0x40u; /* above the syscall mask */
    NVIC_IPR(7) = 0x60u; /* below it */
    NVIC_ISER0 = (1u << 6) | (1u << 7);
    sync();

    const nx_irq_state_t outer = nx_port_irq_save();
    check(basepri() == 0x50u, "save raises BASEPRI");
    const nx_irq_state_t inner = nx_port_irq_save();
    nx_port_irq_restore(inner);
    check(basepri() == 0x50u, "inner restore keeps mask");
    NVIC_ISPR0 = (1u << 6) | (1u << 7);
    sync();
    check(urgent_hits == 1u, "urgent IRQ runs inside critical section");
    check(kernel_level_hits == 0u, "kernel-level IRQ held");
    nx_port_irq_restore(outer);
    sync();
    check(basepri() == 0u, "outer restore unmasks");
    check(kernel_level_hits == 1u, "held IRQ delivered");

    __asm volatile("msr basepri, %0" ::"r"(0x30u) : "memory");
    const nx_irq_state_t strict = nx_port_irq_save();
    check(basepri() == 0x30u, "save never lowers a stricter mask");
    nx_port_irq_restore(strict);
    check(basepri() == 0x30u, "restore returns stricter mask");

    bsp_puts(failures == 0u ? "NEXOS: PASS\n" : "NEXOS: FAIL\n");
    for (;;) {
    }
}
