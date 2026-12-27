/*
 * One image per fault, selected by FAULT_STACK_OVERFLOW or not. The test passes
 * only if the fault handler runs and reports the expected cause and task.
 */
#include <string.h>

#include "target_test.h"
#include "nx_fault.h"

static uint32_t victim_stack[256];

static void on_fault(const nx_fault_info_t *info)
{
    bsp_puts("fault cfsr=");
    bsp_put_hex(info->cfsr);
    bsp_puts(" task=");
    bsp_puts(info->task != NULL ? info->task : "-");
    bsp_puts("\n");
#ifdef FAULT_STACK_OVERFLOW
    const bool expected = (info->cfsr & 0x12u) != 0u; /* DACCVIOL or MSTKERR */
#else
    const bool expected = (info->cfsr & (1u << 16)) != 0u && info->frame_valid; /* UNDEFINSTR */
#endif
    bsp_puts(expected && info->task != NULL && strcmp(info->task, "victim") == 0 ? "NEXOS: PASS\n"
                                                                                 : "NEXOS: FAIL\n");
}

#ifdef FAULT_STACK_OVERFLOW
static uint32_t recurse(uint32_t depth)
{
    volatile uint32_t pad[8];
    pad[0] = depth;
    return depth == 0u ? pad[0] : recurse(depth - 1u) + pad[0];
}
#endif

static void victim(void *arg)
{
    (void)arg;
#ifdef FAULT_STACK_OVERFLOW
    (void)recurse(100000u);
#else
    __asm volatile("udf #0");
#endif
    bsp_puts("NEXOS: FAIL fault not raised\n");
}

static void tester(void *arg)
{
    (void)arg;
    nx_fault_set_hook(on_fault);
    (void)spawn("victim", victim, NULL, 9, victim_stack, 256);
    finish();
}

int main(void) { return run_test(tester, 5); }
