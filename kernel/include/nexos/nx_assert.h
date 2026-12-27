/* Kernel assertions and the controlled panic path. */
#ifndef NEXOS_NX_ASSERT_H
#define NEXOS_NX_ASSERT_H

#include <stdint.h>

typedef void (*nx_panic_hook_t)(const char *file, uint32_t line);

/* The hook runs with kernel interrupts masked, before the CPU is halted. */
void nx_panic_set_hook(nx_panic_hook_t hook);
_Noreturn void nx_panic(const char *file, uint32_t line);

#define NX_ASSERT(cond) ((cond) ? (void)0 : nx_panic(__FILE__, (uint32_t)__LINE__))

#endif
