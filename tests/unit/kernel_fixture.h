/* Each test runs in a forked process, so the kernel always starts fresh. */
#ifndef KERNEL_FIXTURE_H
#define KERNEL_FIXTURE_H

#include <sys/wait.h>
#include <unistd.h>

#include "host_port.h"
#include "nexos/nx_kernel.h"
#include "nexos/nx_ipc.h"
#include "nx_config.h"
#include "nx_internal.h"
#include "unity.h"

static int isolated_failures;

#define ISOLATED(fn)                                                                               \
    do {                                                                                           \
        fflush(stdout);                                                                            \
        const pid_t pid_ = fork();                                                                 \
        if (pid_ == 0) {                                                                           \
            UnityBegin(__FILE__);                                                                  \
            RUN_TEST(fn);                                                                          \
            const int rc_ = UnityEnd();                                                            \
            fflush(stdout);                                                                        \
            _exit(rc_ != 0);                                                                       \
        }                                                                                          \
        int st_ = 0;                                                                               \
        (void)waitpid(pid_, &st_, 0);                                                              \
        if (!WIFEXITED(st_) || WEXITSTATUS(st_) != 0) {                                            \
            isolated_failures++;                                                                   \
        }                                                                                          \
    } while (0)

static uint32_t stacks[NX_CONFIG_MAX_TASKS][128];
static int stacks_used;

static void nothing(void *arg) { (void)arg; }

static inline nx_task_t *spawn_periodic(nx_priority_t prio, nx_tick_t period)
{
    const nx_task_config_t c = {.name = "t",
                                .entry = nothing,
                                .priority = prio,
                                .stack = stacks[stacks_used++],
                                .stack_words = 128,
                                .period = period};
    nx_task_t *t = NULL;
    TEST_ASSERT_EQUAL(NX_OK, nx_task_create(&c, &t));
    return t;
}
static inline nx_task_t *spawn(nx_priority_t prio) { return spawn_periodic(prio, 0); }

/* Starts the kernel and parks the service task the way it parks itself. */
static inline void start(void)
{
    TEST_ASSERT_EQUAL(NX_OK, nx_kernel_start());
    uint32_t bits = 0;
    (void)nx_notify_wait(NX_WAIT_FOREVER, &bits);
}

static inline void ticks(int n)
{
    while (n-- > 0) {
        const nx_irq_state_t irq = nx_port_irq_save();
        nx_sched_tick();
        nx_port_irq_restore(irq);
    }
}

#endif
