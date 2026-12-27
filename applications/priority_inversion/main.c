/*
 * Low locks, High wants the lock, Medium needs no lock at all. Without
 * inheritance Medium delays High; with it Low borrows High's priority.
 * Each run dumps its switch/priority trace for tools/trace_analyzer.
 */
#include "app.h"
#include "nexos/nx_diag.h"
#include "nexos/nx_sync.h"
#include "nx_config.h"

static nx_mutex_t lock;
static uint32_t stacks[3][256];
static nx_task_t *tasks[3];
static volatile uint32_t high_waited;

static void low(void *arg)
{
    (void)arg;
    (void)nx_mutex_lock(&lock, NX_WAIT_FOREVER);
    work(10);
    (void)nx_mutex_unlock(&lock);
}

static void medium(void *arg)
{
    (void)arg;
    (void)nx_task_delay(3);
    work(30);
}

static void high(void *arg)
{
    (void)arg;
    (void)nx_task_delay(2);
    const nx_tick_t asked = nx_time_ticks();
    (void)nx_mutex_lock(&lock, NX_WAIT_FOREVER);
    high_waited = nx_time_ticks() - asked;
    (void)nx_mutex_unlock(&lock);
}

static void dump(const nx_tick_t origin)
{
    nx_trace_record_t r;
    for (uint32_t i = 0; nx_diag_trace_get(i, &r); ++i) {
        bsp_puts("TRACE ");
        put_dec(r.tick - origin);
        bsp_puts(" ");
        put_dec(r.event);
        bsp_puts(" ");
        put_dec(r.task);
        bsp_puts(" ");
        put_dec(r.arg);
        bsp_puts("\n");
    }
}

static uint32_t scenario(uint32_t flags, const char *title)
{
    static const char *const names[] = {"low", "medium", "high"};
    static const nx_task_fn_t entries[] = {low, medium, high};
    (void)nx_mutex_init(&lock, flags);
    bsp_puts("SCENARIO ");
    bsp_puts(title);
    bsp_puts("\n");
    nx_diag_trace_reset();
    const nx_tick_t origin = nx_time_ticks();
    nx_sched_lock();
    for (int i = 0; i < 3; ++i) {
        const nx_task_config_t config = {.name = names[i],
                                         .entry = entries[i],
                                         .priority = (nx_priority_t)(2 + i),
                                         .stack = stacks[i],
                                         .stack_words = 256};
        failures += nx_task_create(&config, &tasks[i]) == NX_OK ? 0u : 1u;
        nx_task_info_t info = {0};
        for (uint32_t k = 0; k < NX_CONFIG_MAX_TASKS; ++k) {
            if (nx_diag_task(k, &info) == NX_OK && info.name == names[i]) {
                break;
            }
        }
        bsp_puts("TASK ");
        put_dec(info.id);
        bsp_puts(" ");
        bsp_puts(names[i]);
        bsp_puts("\n");
    }
    nx_sched_unlock();
    (void)nx_task_delay(60);
    dump(origin);
    report("high_blocked_ticks=", high_waited);
    return high_waited;
}

static void supervisor(void *arg)
{
    (void)arg;
    const uint32_t inverted = scenario(NX_MUTEX_NO_INHERIT, "without-inheritance");
    const uint32_t inherited = scenario(0, "with-inheritance");
    check(inverted >= 35u, "medium delays high without inheritance");
    check(inherited <= 10u, "inheritance bounds the wait to the critical section");
    finish();
}

int main(void) { return run_test(supervisor, 10); }
