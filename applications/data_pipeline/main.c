/* Two producers, two consumers, one bounded queue, with deliberate saturation. */
#include "app.h"
#include "nexos/nx_ipc.h"
#include "nexos/nx_sync.h"

#define PER_PRODUCER 150u

static nx_queue_t queue;
static uint32_t store[8], stacks[4][256];
static nx_sem_t finished;
static volatile uint32_t accepted, dropped, consumed, accepted_sum, consumed_sum, timeouts;
static volatile uint32_t slow = 1u;

static void producer(void *arg)
{
    const uint32_t base = (uint32_t)(uintptr_t)arg;
    for (uint32_t i = 1; i <= PER_PRODUCER; ++i) {
        const uint32_t item = base + i;
        const bool ok = nx_queue_send(&queue, &item, 2) == NX_OK;
        nx_sched_lock();
        if (ok) {
            accepted++;
            accepted_sum += item;
        } else {
            dropped++; /* back-pressure: give up rather than stall the source */
        }
        nx_sched_unlock();
        (void)nx_task_delay(1);
    }
    (void)nx_sem_give(&finished);
}

static void consumer(void *arg)
{
    (void)arg;
    for (;;) {
        uint32_t item;
        if (nx_queue_receive(&queue, &item, 20) != NX_OK) {
            timeouts++;
            continue;
        }
        nx_sched_lock();
        consumed++;
        consumed_sum += item;
        nx_sched_unlock();
        if (slow != 0u) {
            (void)nx_task_delay(6);
        }
    }
}

static void supervisor(void *arg)
{
    (void)arg;
    (void)nx_queue_init(&queue, store, sizeof(uint32_t), 8);
    (void)nx_sem_init(&finished, 0, 2);
    (void)spawn("consumer1", consumer, NULL, 4, stacks[0], 256);
    (void)spawn("consumer2", consumer, NULL, 4, stacks[1], 256);
    (void)spawn("producer1", producer, (void *)1000u, 5, stacks[2], 256);
    (void)spawn("producer2", producer, (void *)2000u, 5, stacks[3], 256);
    (void)nx_task_delay(150);
    slow = 0u; /* consumers recover */
    (void)nx_sem_take(&finished, 2000);
    (void)nx_sem_take(&finished, 2000);
    (void)nx_task_delay(60);
    report("accepted=", accepted);
    report("dropped=", dropped);
    report("consumed=", consumed);
    check(accepted + dropped == 2u * PER_PRODUCER, "every item accounted for");
    check(consumed == accepted && consumed_sum == accepted_sum, "nothing lost or duplicated");
    check(dropped > 0u, "saturation was reached");
    check(timeouts > 0u, "idle consumers time out");
    finish();
}

int main(void) { return run_test(supervisor, 10); }
