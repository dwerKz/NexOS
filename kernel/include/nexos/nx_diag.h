/* Statistics, trace and deadlock diagnostics. Nothing here tries to recover. */
#ifndef NEXOS_NX_DIAG_H
#define NEXOS_NX_DIAG_H

#include "nexos/nx_kernel.h"

enum {
    NX_TRACE_SWITCH = 1,
    NX_TRACE_BLOCK,
    NX_TRACE_WAKE,
    NX_TRACE_STOP,
    NX_TRACE_PRIORITY,
    NX_TRACE_MISS,
    NX_TRACE_DEADLOCK
};

typedef struct {
    nx_tick_t tick;
    uint8_t event, arg;
    uint16_t task;
} nx_trace_record_t;

uint32_t nx_diag_trace_count(void); /* records held, oldest overwritten first */
bool nx_diag_trace_get(uint32_t index, nx_trace_record_t *out);
void nx_diag_trace_reset(void);

typedef struct {
    uint16_t id;
    const char *name;
    nx_task_state_t state;
    nx_priority_t base_priority, priority;
    uint32_t stack_words, stack_free_words; /* high-water mark */
    uint64_t runtime_cycles;
    uint32_t switch_count, missed_deadlines;
    uint32_t held_mutexes;
    uint8_t wait_kind; /* 0 none, 1 delay, 2 mutex, 3 sem, 4 event, 5/6 queue, 7 notify */
} nx_task_info_t;

typedef struct {
    uint64_t ticks, total_cycles, idle_cycles, scheduler_cycles;
    uint32_t context_switches, tasks, cpu_permille;
    size_t tcb_bytes;
} nx_system_info_t;

/* index runs over the task table; NX_ERR_STATE marks an empty slot. */
nx_status_t nx_diag_task(uint32_t index, nx_task_info_t *out);
void nx_diag_system(nx_system_info_t *out);

/* Called from the locking task when a mutex wait would close a cycle. */
typedef void (*nx_deadlock_hook_t)(const nx_task_t *task);
void nx_diag_set_deadlock_hook(nx_deadlock_hook_t hook);
/* Writes the ids of one circular wait; returns its length, 0 if none. */
uint32_t nx_diag_find_deadlock(uint16_t *ids, uint32_t max);
/* First task blocked on a non-delay wait for more than `ticks`, or NULL. */
const nx_task_t *nx_diag_find_stuck(nx_tick_t ticks);

#endif
