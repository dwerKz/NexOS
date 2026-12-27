/*
 * Software timers and deferred interrupt work. Callbacks run in the service
 * task, in thread context, and must not block.
 */
#ifndef NEXOS_NX_TIMER_H
#define NEXOS_NX_TIMER_H

#include "nexos/nx_list.h"
#include "nexos/nx_status.h"

typedef void (*nx_work_fn_t)(void *arg);

typedef struct {
    nx_list_node_t node;
    nx_tick_t expiry, period;
    nx_work_fn_t fn;
    void *arg;
    bool active;
    uint32_t overruns; /* periods skipped because the callback ran late */
} nx_timer_t;

nx_status_t nx_timer_init(nx_timer_t *t, nx_work_fn_t fn, void *arg);
/* period 0 = one shot. Restarts an active timer. Callable from kernel-aware ISRs. */
nx_status_t nx_timer_start(nx_timer_t *t, nx_tick_t delay, nx_tick_t period);
nx_status_t nx_timer_stop(nx_timer_t *t);
/* Runs fn(arg) in the service task. NX_ERR_NOMEM when the queue is full. */
nx_status_t nx_defer_from_isr(nx_work_fn_t fn, void *arg);

#endif
