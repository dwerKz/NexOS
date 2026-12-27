/* NVIC control for device interrupts 0..96 on the STM32F446. */
#ifndef NX_IRQ_H
#define NX_IRQ_H

#include "nexos/nx_status.h"
#include "nexos/nx_types.h"

#define NX_IRQ_COUNT 97u

/* priority is the raw register value: 0x00 (most urgent) .. 0xF0 in steps of 0x10. */
nx_status_t nx_irq_set_priority(uint32_t irq, uint8_t priority);
nx_status_t nx_irq_enable(uint32_t irq);
nx_status_t nx_irq_disable(uint32_t irq);
nx_status_t nx_irq_pend(uint32_t irq);

#endif
