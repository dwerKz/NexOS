/*
 * All task slots busy, interrupts pended continuously, a saturated queue, heap
 * churn and repeated create/delete. Passes if every invariant still holds.
 */
#include "app.h"
#include "nexos/nx_diag.h"
#include "nexos/nx_ipc.h"
#include "nexos/nx_mem.h"
#include "nexos/nx_sync.h"
#include "nx_irq.h"

#define WORKERS 11u /* 16 slots - idle, service, tester, sink and churn */

static nx_queue_t queue;
static nx_heap_t heap;
static _Alignas(8) uint8_t arena[6144];
static uint32_t store[4], stacks[WORKERS + 2][192];
static volatile uint32_t rounds[WORKERS], corrupt, sent, received, isr_count, isr_taken;
static volatile bool stop;
static nx_sem_t isr_sem;

void EXTI0_IRQHandler(void)
{
    isr_count++;
    (void)nx_sem_give_from_isr(&isr_sem);
}

static void worker(void *arg)
{
    const uint32_t id = (uint32_t)(uintptr_t)arg;
    uint32_t seed = id * 2654435761u + 1u;
    while (!stop) {
        seed = seed * 1103515245u + 12345u;
        const size_t size = 8u + (seed >> 8) % 200u;
        uint8_t *p = nx_heap_alloc(&heap, size);
        if (p != NULL) {
            for (size_t i = 0; i < size; ++i) {
                p[i] = (uint8_t)id;
            }
            (void)nx_irq_pend(6);
            nx_task_yield();
            for (size_t i = 0; i < size; ++i) {
                corrupt += p[i] != (uint8_t)id ? 1u : 0u;
            }
            corrupt += nx_heap_free(&heap, p) != NX_OK ? 1u : 0u;
        }
        if (nx_queue_send(&queue, &id, 1) == NX_OK) {
            nx_sched_lock();
            sent++;
            nx_sched_unlock();
        }
        rounds[id]++;
    }
}

static void sink(void *arg)
{
    (void)arg;
    for (;;) {
        uint32_t item;
        if (nx_queue_receive(&queue, &item, 5) == NX_OK) {
            corrupt += item >= WORKERS ? 1u : 0u;
            received++;
        }
        while (nx_sem_take(&isr_sem, NX_NO_WAIT) == NX_OK) {
            isr_taken++;
        }
    }
}

static void short_lived(void *arg) { (*(volatile uint32_t *)arg)++; }

static void supervisor(void *arg)
{
    (void)arg;
    (void)nx_queue_init(&queue, store, sizeof(uint32_t), 4);
    (void)nx_heap_init(&heap, arena, sizeof(arena));
    (void)nx_sem_init(&isr_sem, 0, 100000);
    (void)nx_irq_set_priority(6, 0x70);
    (void)nx_irq_enable(6);
    nx_heap_stats_t before, after;
    nx_heap_stats(&heap, &before);

    static volatile uint32_t lived;
    nx_sched_lock();
    for (uint32_t i = 0; i < WORKERS; ++i) {
        (void)spawn("worker", worker, (void *)(uintptr_t)i, 3, stacks[i], 192);
    }
    (void)spawn("sink", sink, NULL, 4, stacks[WORKERS], 192);
    nx_sched_unlock();
    for (uint32_t i = 0; i < 200u; ++i) {
        const nx_task_config_t config = {.name = "churn",
                                         .entry = short_lived,
                                         .arg = (void *)(uintptr_t)&lived,
                                         .priority = 12,
                                         .stack = stacks[WORKERS + 1],
                                         .stack_words = 192};
        corrupt += nx_task_create(&config, NULL) != NX_OK ? 1u : 0u;
        (void)nx_task_delay(1);
    }
    stop = true;
    (void)nx_task_delay(100);

    bool all_progressed = true;
    for (uint32_t i = 0; i < WORKERS; ++i) {
        all_progressed = all_progressed && rounds[i] > 0u;
    }
    nx_heap_stats(&heap, &after);
    nx_system_info_t info;
    nx_diag_system(&info);
    report("switches=", info.context_switches);
    report("interrupts=", isr_count);
    report("messages=", received);
    report("alloc_failures=", after.failed_allocations);
    check(all_progressed, "no worker starved");
    check(corrupt == 0u, "no corruption and no failed create");
    check(lived == 200u, "200 create/exit cycles");
    check(sent == received, "queue conserved messages");
    check(isr_count == isr_taken, "no interrupt signal lost");
    check(after.free_blocks == 1u && after.free_bytes == before.free_bytes, "heap fully recovered");
    finish();
}

int main(void) { return run_test(supervisor, 10); }
