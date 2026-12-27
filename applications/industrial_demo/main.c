/*
 * Sensor -> processing -> {alarm, communication, logging}. A software timer
 * paces acquisition; samples travel as pool blocks.
 */
#include "app.h"
#include "nexos/nx_ipc.h"
#include "nexos/nx_mem.h"
#include "nexos/nx_sync.h"
#include "nexos/nx_timer.h"

#define SAMPLES 100u
#define LIMIT 90u

typedef struct {
    uint32_t sequence, value;
} sample_t;

static _Alignas(8) uint8_t pool_memory[16 * 8];
static nx_pool_t pool;
static nx_queue_t raw, log_queue;
static nx_mailbox_t latest;
static nx_sem_t sample_due;
static nx_timer_t pace;
static nx_task_t *alarm_task;
static void *raw_store[8];
static uint32_t log_store[16];
static uint32_t stacks[5][256];
static volatile uint32_t processed, alarms, logged, sent, expected_alarms, out_of_order;

static void on_pace(void *arg)
{
    (void)arg;
    (void)nx_sem_give(&sample_due);
}

static void acquisition(void *arg)
{
    (void)arg;
    for (uint32_t i = 1; i <= SAMPLES; ++i) {
        (void)nx_sem_take(&sample_due, NX_WAIT_FOREVER);
        void *block = NULL;
        if (nx_pool_alloc(&pool, &block) != NX_OK) {
            continue;
        }
        sample_t *s = block;
        *s = (sample_t){.sequence = i, .value = (i * 29u) % 101u};
        expected_alarms += s->value > LIMIT ? 1u : 0u;
        (void)nx_queue_send(&raw, &block, NX_WAIT_FOREVER);
    }
    (void)nx_timer_stop(&pace);
}

static void processing(void *arg)
{
    (void)arg;
    for (;;) {
        sample_t *s = NULL;
        (void)nx_queue_receive(&raw, &s, NX_WAIT_FOREVER);
        const uint32_t value = s->value, sequence = s->sequence;
        out_of_order += sequence != processed + 1u ? 1u : 0u;
        (void)nx_pool_free(&pool, s);
        if (value > LIMIT) {
            (void)nx_notify_give(alarm_task, 1u);
        }
        (void)nx_mailbox_overwrite(&latest, value); /* only the newest matters */
        (void)nx_queue_send(&log_queue, &sequence, 10);
        processed++;
    }
}

static void alarm(void *arg)
{
    (void)arg;
    for (;;) {
        uint32_t bits;
        (void)nx_notify_wait(NX_WAIT_FOREVER, &bits);
        alarms++;
    }
}

static void communication(void *arg)
{
    (void)arg;
    for (;;) {
        uintptr_t value;
        (void)nx_mailbox_fetch(&latest, &value, NX_WAIT_FOREVER);
        sent++;
        (void)nx_task_delay(8); /* a slow link */
    }
}

static void logger(void *arg)
{
    (void)arg;
    for (;;) {
        uint32_t sequence;
        (void)nx_queue_receive(&log_queue, &sequence, NX_WAIT_FOREVER);
        logged++;
    }
}

static void supervisor(void *arg)
{
    (void)arg;
    (void)nx_pool_init(&pool, pool_memory, 16, 8);
    (void)nx_queue_init(&raw, raw_store, sizeof(void *), 8);
    (void)nx_queue_init(&log_queue, log_store, sizeof(uint32_t), 16);
    (void)nx_mailbox_init(&latest);
    (void)nx_sem_init(&sample_due, 0, SAMPLES);
    alarm_task = spawn("alarm", alarm, NULL, 9, stacks[0], 256);
    (void)spawn("acquire", acquisition, NULL, 8, stacks[1], 256);
    (void)spawn("process", processing, NULL, 7, stacks[2], 256);
    (void)spawn("comms", communication, NULL, 5, stacks[3], 256);
    (void)spawn("logger", logger, NULL, 2, stacks[4], 256);
    (void)nx_timer_init(&pace, on_pace, NULL);
    (void)nx_timer_start(&pace, 3, 3);
    (void)nx_task_delay(SAMPLES * 3u + 20u);

    report("processed=", processed);
    report("alarms=", alarms);
    report("transmitted=", sent);
    check(processed == SAMPLES && out_of_order == 0u, "every sample processed in order");
    check(alarms == expected_alarms && alarms > 0u, "one alarm per excursion");
    check(logged == SAMPLES, "log complete");
    check(sent > 0u && sent < SAMPLES, "slow link saw only fresh values");
    check(pool.free_count == 8u, "no sample block leaked");
    finish();
}

int main(void) { return run_test(supervisor, 10); }
