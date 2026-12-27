/* Kernel lifecycle, tasks, scheduling and time. */
#ifndef NEXOS_NX_KERNEL_H
#define NEXOS_NX_KERNEL_H

#include "nexos/nx_status.h"
#include "nexos/nx_types.h"

typedef enum { NX_KERNEL_UNINIT = 0, NX_KERNEL_READY, NX_KERNEL_RUNNING } nx_kernel_state_t;

typedef enum {
    NX_TASK_CREATED = 0,
    NX_TASK_READY,
    NX_TASK_RUNNING,
    NX_TASK_BLOCKED,
    NX_TASK_SUSPENDED,
    NX_TASK_TERMINATED
} nx_task_state_t;

typedef struct {
    const char *name;
    nx_task_fn_t entry;
    void *arg;
    nx_priority_t priority; /* 1..NX_CONFIG_MAX_PRIORITIES-1 */
    uint32_t *stack;        /* owned by the caller until the task is deleted */
    size_t stack_words;
    nx_tick_t period;   /* 0 = not periodic */
    nx_tick_t deadline; /* relative; 0 = same as period */
} nx_task_config_t;

/* Call once from thread context before any other kernel function. */
nx_status_t nx_kernel_init(void);
/* Does not return on hardware. */
nx_status_t nx_kernel_start(void);
nx_kernel_state_t nx_kernel_state(void);

/* A NULL task means the caller. Handles are invalid after deletion. */
nx_status_t nx_task_create(const nx_task_config_t *config, nx_task_t **out);
nx_status_t nx_task_delete(nx_task_t *task);
nx_status_t nx_task_suspend(nx_task_t *task);
nx_status_t nx_task_resume(nx_task_t *task);
nx_status_t nx_task_set_priority(nx_task_t *task, nx_priority_t priority);
nx_task_t *nx_task_current(void);
nx_task_state_t nx_task_state(const nx_task_t *task);
nx_priority_t nx_task_priority(const nx_task_t *task);
uint32_t nx_task_missed_deadlines(const nx_task_t *task);
void nx_task_yield(void);
nx_status_t nx_task_delay(nx_tick_t ticks);
/* Fixed-rate loop: wakes at *previous + period and advances *previous. */
nx_status_t nx_task_delay_until(nx_tick_t *previous, nx_tick_t period);
/* For periodic tasks: ends the current job, counts a miss if it was late. */
nx_status_t nx_task_wait_next_period(void);

/* Stops task switching; interrupts stay enabled. Nestable. */
void nx_sched_lock(void);
void nx_sched_unlock(void);

nx_tick_t nx_time_ticks(void);
uint64_t nx_time_ticks64(void);
/* Rounds up, so a delay is never shorter than requested (in ticks). */
nx_tick_t nx_time_ms_to_ticks(uint32_t ms);

#endif
