#include "nx_irq.h"

#include "nx_config.h"

#define REG32(a) (*(volatile uint32_t *)(a))
#define REG8(a) (*(volatile uint8_t *)(a))

static nx_status_t write_bit(uint32_t base, uint32_t irq)
{
    if (irq >= NX_IRQ_COUNT) {
        return NX_ERR_PARAM;
    }
    REG32(base + 4u * (irq / 32u)) = 1u << (irq % 32u);
    __asm volatile("dsb\n isb" ::: "memory");
    return NX_OK;
}

nx_status_t nx_irq_set_priority(uint32_t irq, uint8_t priority)
{
    if (irq >= NX_IRQ_COUNT || (priority & (0xFFu >> NX_CONFIG_PRIO_BITS)) != 0u) {
        return NX_ERR_PARAM;
    }
    REG8(0xE000E400u + irq) = priority;
    return NX_OK;
}

nx_status_t nx_irq_enable(uint32_t irq) { return write_bit(0xE000E100u, irq); }
nx_status_t nx_irq_disable(uint32_t irq) { return write_bit(0xE000E180u, irq); }
nx_status_t nx_irq_pend(uint32_t irq) { return write_bit(0xE000E200u, irq); }
