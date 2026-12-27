/* Minimal assertions for firmware tests; results go to the console. */
#ifndef TARGET_TEST_H
#define TARGET_TEST_H

#include "bsp.h"
#include "nexos/nx_assert.h"
#include "nexos/nx_kernel.h"

static volatile uint32_t failures;

static inline void check(bool ok, const char *name)
{
    nx_sched_lock();
    bsp_puts(ok ? "ok   " : "FAIL ");
    bsp_puts(name);
    bsp_puts("\n");
    failures += ok ? 0u : 1u;
    nx_sched_unlock();
}

static inline void test_panic(const char *file, uint32_t line)
{
    bsp_puts("NEXOS: FAIL panic ");
    bsp_puts(file);
    bsp_put_hex(line);
    bsp_puts("\n");
}

static inline _Noreturn void finish(void)
{
    bsp_puts(failures == 0u ? "NEXOS: PASS\n" : "NEXOS: FAIL\n");
    nx_sched_lock();
    for (;;) {
    }
}

/* Creates a task and fails the run if that is refused. */
static inline nx_task_t *spawn(const char *name, nx_task_fn_t fn, void *arg, nx_priority_t prio,
                               uint32_t *stack, size_t words)
{
    const nx_task_config_t config = {.name = name,
                                     .entry = fn,
                                     .arg = arg,
                                     .priority = prio,
                                     .stack = stack,
                                     .stack_words = words};
    nx_task_t *task = NULL;
    check(nx_task_create(&config, &task) == NX_OK, name);
    return task;
}

/* Boots the kernel with one orchestrating task. */
static inline int run_test(nx_task_fn_t tester, nx_priority_t prio)
{
    static uint32_t stack[512];
    bsp_console_init();
    nx_panic_set_hook(test_panic);
    check(nx_kernel_init() == NX_OK, "kernel init");
    (void)spawn("tester", tester, NULL, prio, stack, 512);
    (void)nx_kernel_start();
    return 1;
}

#endif
