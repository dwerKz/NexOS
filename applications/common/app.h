/* Shared by the demos: console output, simulated CPU work and task creation. */
#ifndef APP_H
#define APP_H

#include "target_test.h"

/* Busy for `ticks` of this task's own running time (preempted time excluded). */
static inline void work(uint32_t ticks)
{
    nx_tick_t last = nx_time_ticks();
    while (ticks > 0u) {
        const nx_tick_t now = nx_time_ticks();
        if (now != last) {
            last = now;
            ticks--;
        }
    }
}

static inline void put_dec(uint32_t v)
{
    char text[11];
    int i = 10;
    text[i] = '\0';
    do {
        text[--i] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v != 0u);
    bsp_puts(&text[i]);
}

static inline void report(const char *key, uint32_t v)
{
    nx_sched_lock();
    bsp_puts(key);
    put_dec(v);
    bsp_puts("\n");
    nx_sched_unlock();
}

static inline nx_task_t *spawn_periodic(const char *name, nx_task_fn_t fn, void *arg,
                                        nx_priority_t prio, nx_tick_t period, uint32_t *stack,
                                        size_t words)
{
    const nx_task_config_t config = {.name = name,
                                     .entry = fn,
                                     .arg = arg,
                                     .priority = prio,
                                     .stack = stack,
                                     .stack_words = words,
                                     .period = period};
    nx_task_t *task = NULL;
    check(nx_task_create(&config, &task) == NX_OK, name);
    return task;
}

#endif
