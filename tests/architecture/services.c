/* Blocking services end to end: return values and timing in ticks. */
#include "target_test.h"
#include "nexos/nx_diag.h"
#include "nexos/nx_ipc.h"
#include "nexos/nx_mem.h"
#include "nexos/nx_sync.h"
#include "nexos/nx_timer.h"
#include "nx_irq.h"
#include "nx_config.h"

#define ITEMS 500u

static nx_sem_t sem, done;
static nx_queue_t queue, isr_queue;
static nx_mutex_t mutex;
static nx_event_t event;
static nx_pool_t pool;
static nx_heap_t heap;
static nx_timer_t periodic;
static uint32_t queue_store[4], isr_store[8], stacks[4][256];
static _Alignas(8) uint8_t pool_memory[8 * 32], heap_memory[2048];
static volatile uint32_t shared, timer_ticks[8], timer_count, deferred_value;
static nx_tick_t isr_tick;

static void producer(void *arg)
{
    (void)arg;
    for (uint32_t i = 1; i <= ITEMS; ++i) {
        (void)nx_queue_send(&queue, &i, NX_WAIT_FOREVER);
    }
    (void)nx_sem_give(&done);
}

static void contender(void *arg)
{
    (void)arg;
    for (int i = 0; i < 100; ++i) {
        (void)nx_mutex_lock(&mutex, NX_WAIT_FOREVER);
        const uint32_t v = shared;
        nx_task_yield(); /* without the mutex this loses updates */
        shared = v + 1u;
        (void)nx_mutex_unlock(&mutex);
    }
    (void)nx_sem_give(&done);
}

static void signaller(void *arg)
{
    (void)nx_task_delay((nx_tick_t)(uintptr_t)arg);
    (void)nx_sem_give(&sem);
    (void)nx_event_set(&event, 0x5u);
}

static void on_timer(void *arg)
{
    (void)arg;
    if (timer_count < 8u) {
        timer_ticks[timer_count++] = nx_time_ticks();
    }
}
static void on_deferred(void *arg) { deferred_value = (uint32_t)(uintptr_t)arg; }

void EXTI0_IRQHandler(void)
{
    const uint32_t value = 77u;
    isr_tick = nx_time_ticks();
    (void)nx_queue_send_from_isr(&isr_queue, &value);
    (void)nx_defer_from_isr(on_deferred, (void *)(uintptr_t)88u);
}

static void tester(void *arg)
{
    (void)arg;
    (void)nx_sem_init(&sem, 0, 1);
    (void)nx_sem_init(&done, 0, 4);
    (void)nx_queue_init(&queue, queue_store, 4, 4);
    (void)nx_queue_init(&isr_queue, isr_store, 4, 8);
    (void)nx_mutex_init(&mutex, 0);
    (void)nx_event_init(&event);

    nx_tick_t t0 = nx_time_ticks();
    check(nx_sem_take(&sem, 7) == NX_ERR_TIMEOUT && nx_time_ticks() - t0 == 7u,
          "semaphore times out on the exact tick");

    (void)spawn("signal", signaller, (void *)3u, 6, stacks[0], 256);
    t0 = nx_time_ticks();
    check(nx_sem_take(&sem, 100) == NX_OK && nx_time_ticks() - t0 <= 3u, "semaphore signalled");
    uint32_t flags = 0;
    check(nx_event_wait(&event, 0x5u, NX_EVENT_ALL | NX_EVENT_CLEAR, 100, &flags) == NX_OK &&
              flags == 0x5u && nx_event_get(&event) == 0u,
          "event flags");

    /* Signal and timeout due on the same tick: exactly one side gets the token. */
    bool consistent = true;
    for (int i = 0; i < 20; ++i) {
        (void)spawn("race", signaller, (void *)2u, 6, stacks[0], 256);
        const nx_status_t got = nx_sem_take(&sem, 2);
        (void)nx_task_delay(2);
        const nx_status_t left = nx_sem_take(&sem, NX_NO_WAIT);
        consistent = consistent && ((got == NX_OK) != (left == NX_OK));
    }
    check(consistent, "timeout and signal race never loses or duplicates");

    (void)spawn("producer", producer, NULL, 4, stacks[0], 256);
    uint32_t sum = 0, value = 0, expected = 1;
    bool ordered = true;
    for (uint32_t i = 0; i < ITEMS; ++i) {
        ordered = ordered && nx_queue_receive(&queue, &value, 100) == NX_OK && value == expected++;
        sum += value;
    }
    check(ordered && sum == ITEMS * (ITEMS + 1u) / 2u, "queue keeps order under back-pressure");
    check(nx_queue_receive(&queue, &value, 3) == NX_ERR_TIMEOUT, "queue receive timeout");
    (void)nx_sem_take(&done, 100);

    (void)spawn("c1", contender, NULL, 4, stacks[1], 256);
    (void)spawn("c2", contender, NULL, 4, stacks[2], 256);
    (void)nx_sem_take(&done, 1000);
    (void)nx_sem_take(&done, 1000);
    check(shared == 200u, "mutex gives mutual exclusion");

    (void)nx_timer_init(&periodic, on_timer, NULL);
    t0 = nx_time_ticks();
    (void)nx_timer_start(&periodic, 4, 4);
    (void)nx_task_delay(34);
    (void)nx_timer_stop(&periodic);
    bool exact = timer_count == 8u;
    for (uint32_t i = 0; i < timer_count; ++i) {
        exact = exact && timer_ticks[i] == t0 + 4u * (i + 1u);
    }
    check(exact, "periodic timer has no drift in ticks");

    nx_tick_t release = nx_time_ticks();
    t0 = release;
    for (int i = 0; i < 5; ++i) {
        for (volatile int spin = 0; spin < 2000 * i; ++spin) {
        }
        (void)nx_task_delay_until(&release, 10);
    }
    check(nx_time_ticks() - t0 == 50u, "delay_until ignores execution time");

    (void)nx_irq_set_priority(6, 0x60);
    (void)nx_irq_enable(6);
    (void)nx_irq_pend(6);
    check(nx_queue_receive(&isr_queue, &value, 10) == NX_OK && value == 77u, "ISR to queue");
    check(deferred_value == 88u && nx_time_ticks() == isr_tick, "deferred work ran at once");

    void *block = NULL;
    check(nx_pool_init(&pool, pool_memory, 32, 8) == NX_OK &&
              nx_pool_alloc(&pool, &block) == NX_OK && nx_pool_free(&pool, block) == NX_OK,
          "pool");
    check(nx_heap_init(&heap, heap_memory, sizeof(heap_memory)) == NX_OK, "heap init");
    void *p = nx_heap_alloc(&heap, 100);
    check(p != NULL && ((uintptr_t)p % 8u) == 0u && nx_heap_free(&heap, p) == NX_OK, "heap");

    nx_system_info_t info;
    nx_diag_system(&info);
    check(info.cpu_permille > 0u && info.cpu_permille < 1000u && info.context_switches > 100u,
          "CPU usage accounted");
    check(info.total_cycles < (info.ticks + 1u) * (NX_CONFIG_CPU_HZ / NX_CONFIG_TICK_HZ),
          "task run times never exceed elapsed time");
    finish();
}

int main(void) { return run_test(tester, 5); }
