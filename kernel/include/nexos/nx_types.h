/* Types shared by the kernel and its ports. */
#ifndef NEXOS_NX_TYPES_H
#define NEXOS_NX_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef uint32_t nx_tick_t;
typedef uint8_t nx_priority_t;   /* higher number = more urgent, 0 = idle */
typedef uint32_t nx_irq_state_t; /* opaque: pass back to nx_port_irq_restore */
typedef struct nx_task nx_task_t;
typedef void (*nx_task_fn_t)(void *arg);

#define NX_NO_WAIT ((nx_tick_t)0)
#define NX_WAIT_FOREVER ((nx_tick_t)0xFFFFFFFFu)
#define NX_MAX_TIMEOUT ((nx_tick_t)0x7FFFFFFFu)

#endif
