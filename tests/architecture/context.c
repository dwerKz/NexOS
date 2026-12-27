/* Context switch and interrupt checks that need a real Cortex-M instruction set. */
#include "target_test.h"
#include "nexos/nx_ipc.h"
#include "nx_irq.h"

extern uint32_t regs_hold(uint32_t seed, uint32_t rounds, uint32_t use_fpu);

typedef struct {
    uint32_t seed, use_fpu;
    volatile uint32_t done, corrupted, psp_outside;
    uint32_t stack[256];
} worker_t;

static worker_t workers[3] = {
    {.seed = 0x11110000u, .use_fpu = 1},
    {.seed = 0x22220000u, .use_fpu = 1},
    {.seed = 0x33330000u, .use_fpu = 0},
};
static uint32_t stack_a[256], stack_b[256];
static nx_task_t *high_task;
static volatile uint32_t high_runs, isr_status_urgent, nested_seen, inner_hits, returned;

static void worker(void *arg)
{
    worker_t *w = arg;
    for (int i = 0; i < 50; ++i) {
        w->corrupted += regs_hold(w->seed, 20, w->use_fpu);
        uint32_t psp;
        __asm volatile("mrs %0, psp" : "=r"(psp));
        w->psp_outside += (psp < (uintptr_t)w->stack || psp >= (uintptr_t)&w->stack[256]);
    }
    w->done = 1;
}

static void high(void *arg)
{
    (void)arg;
    for (;;) {
        uint32_t bits;
        (void)nx_notify_wait(NX_WAIT_FOREVER, &bits);
        high_runs++;
    }
}

static void returns_at_once(void *arg)
{
    (void)arg;
    returned++;
}

void EXTI0_IRQHandler(void)
{
    inner_hits++;
    (void)nx_notify_give_from_isr(high_task, 1u);
}
void EXTI1_IRQHandler(void)
{
    const uint32_t before = inner_hits;
    (void)nx_irq_pend(6); /* more urgent: must nest */
    nested_seen = inner_hits == before + 1u;
}
void EXTI2_IRQHandler(void)
{
    isr_status_urgent = (uint32_t)nx_notify_give_from_isr(high_task, 1u);
}

static void tester(void *arg)
{
    (void)arg;
    check(true, "first task started");

    for (int i = 0; i < 3; ++i) {
        (void)spawn("worker", worker, &workers[i], 4, workers[i].stack, 256);
    }
    const uint32_t deadline = nx_time_ticks() + 2000u;
    while (!(workers[0].done && workers[1].done && workers[2].done) && nx_time_ticks() < deadline) {
        (void)nx_task_delay(1); /* workers only run while the tester sleeps */
    }
    for (int i = 0; i < 3; ++i) {
        check(workers[i].done == 1u, "worker finished");
        check(workers[i].corrupted == 0u, "registers preserved across switches");
        check(workers[i].psp_outside == 0u, "PSP stayed in own stack");
    }

    const nx_tick_t before = nx_time_ticks();
    (void)nx_task_delay(5);
    check(nx_time_ticks() - before == 5u, "delay wakes on the requested tick");

    high_task = spawn("high", high, NULL, 9, stack_a, 256);
    check(nx_notify_give(high_task, 1u) == NX_OK && high_runs == 1u,
          "higher priority task preempts immediately");

    (void)nx_irq_set_priority(6, 0x60);
    (void)nx_irq_set_priority(7, 0x80);
    (void)nx_irq_set_priority(8, 0x40);
    (void)nx_irq_enable(6);
    (void)nx_irq_enable(7);
    (void)nx_irq_enable(8);
    (void)nx_irq_pend(6);
    check(high_runs == 2u, "ISR wakes a task, which runs on return");
    (void)nx_irq_pend(7);
    check(nested_seen == 1u && high_runs == 3u, "nested interrupt");
    (void)nx_irq_pend(8);
    check(isr_status_urgent == NX_ERR_ISR && high_runs == 3u, "too-urgent ISR is refused");

    (void)spawn("returns", returns_at_once, NULL, 9, stack_b, 256);
    check(returned == 1u, "returning task ran");
    (void)spawn("reuses", returns_at_once, NULL, 9, stack_b, 256);
    check(returned == 2u, "returned task was terminated and its stack reused");
    finish();
}

int main(void) { return run_test(tester, 5); }
