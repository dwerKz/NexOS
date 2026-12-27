/*
 * Timers sit in a list sorted by expiry (O(n) start, O(1) tick check). The tick
 * only wakes the service task; callbacks and deferred work run there.
 */
#include "nexos/nx_timer.h"

#include "nexos/nx_ipc.h"
#include "nx_internal.h"

static nx_list_t timers;
static struct {
    nx_work_fn_t fn;
    void *arg;
} deferred[NX_CONFIG_DEFER_DEPTH];
static uint32_t defer_head, defer_count;

static nx_timer_t *of(nx_list_node_t *n) { return NX_CONTAINER(n, nx_timer_t, node); }

void nx_timer_reset(void)
{
    nx_list_init(&timers);
    defer_head = defer_count = 0u;
}

static void insert(nx_timer_t *t)
{
    nx_list_node_t *pos = timers.head.next;
    while (pos != &timers.head && (int32_t)(of(pos)->expiry - t->expiry) <= 0) {
        pos = pos->next;
    }
    nx_list_insert_before(pos, &t->node);
}

static bool expired(nx_tick_t now)
{
    return !nx_list_empty(&timers) && (int32_t)(now - of(timers.head.next)->expiry) >= 0;
}

void nx_timer_tick(nx_tick_t now)
{
    if (expired(now) && nx_service_task != NULL) {
        (void)nx_notify_give_from_isr(nx_service_task, 1u);
    }
}

nx_status_t nx_timer_init(nx_timer_t *t, nx_work_fn_t fn, void *arg)
{
    if (t == NULL || fn == NULL) {
        return NX_ERR_PARAM;
    }
    *t = (nx_timer_t){.fn = fn, .arg = arg};
    return NX_OK;
}

static bool may_call(void) { return !nx_port_in_isr() || nx_port_isr_may_call_kernel(); }

nx_status_t nx_timer_start(nx_timer_t *t, nx_tick_t delay, nx_tick_t period)
{
    if (t == NULL || t->fn == NULL || delay == 0u || delay > NX_MAX_TIMEOUT ||
        period > NX_MAX_TIMEOUT) {
        return NX_ERR_PARAM;
    }
    if (!may_call()) {
        return NX_ERR_ISR;
    }
    const nx_irq_state_t irq = nx_port_irq_save();
    nx_list_remove(&t->node);
    t->expiry = nx_tick_count + delay;
    t->period = period;
    t->active = true;
    insert(t);
    nx_port_irq_restore(irq);
    return NX_OK;
}

nx_status_t nx_timer_stop(nx_timer_t *t)
{
    if (t == NULL) {
        return NX_ERR_PARAM;
    }
    if (!may_call()) {
        return NX_ERR_ISR;
    }
    const nx_irq_state_t irq = nx_port_irq_save();
    nx_list_remove(&t->node);
    t->active = false;
    nx_port_irq_restore(irq);
    return NX_OK;
}

nx_status_t nx_defer_from_isr(nx_work_fn_t fn, void *arg)
{
    if (fn == NULL || nx_service_task == NULL) {
        return NX_ERR_PARAM;
    }
    if (!may_call()) {
        return NX_ERR_ISR;
    }
    const nx_irq_state_t irq = nx_port_irq_save();
    nx_status_t status = NX_ERR_NOMEM;
    if (defer_count < NX_CONFIG_DEFER_DEPTH) {
        const uint32_t i = (defer_head + defer_count) % NX_CONFIG_DEFER_DEPTH;
        deferred[i].fn = fn;
        deferred[i].arg = arg;
        defer_count++;
        status = nx_notify_give_from_isr(nx_service_task, 1u);
    }
    nx_port_irq_restore(irq);
    return status;
}

/* Removes the first expired timer and re-arms it if periodic. */
static bool next_timer(nx_tick_t now, nx_work_fn_t *fn, void **arg)
{
    if (!expired(now)) {
        return false;
    }
    nx_timer_t *t = of(timers.head.next);
    nx_list_remove(&t->node);
    if (t->period != 0u) {
        t->expiry += t->period;
        while ((int32_t)(now - t->expiry) >= 0) {
            t->expiry += t->period;
            t->overruns++;
        }
        insert(t);
    } else {
        t->active = false;
    }
    *fn = t->fn;
    *arg = t->arg;
    return true;
}

static bool next_deferred(nx_work_fn_t *fn, void **arg)
{
    if (defer_count == 0u) {
        return false;
    }
    *fn = deferred[defer_head].fn;
    *arg = deferred[defer_head].arg;
    defer_head = (defer_head + 1u) % NX_CONFIG_DEFER_DEPTH;
    defer_count--;
    return true;
}

/* Caller holds the lock. Alternating keeps either source from starving the other. */
static bool next_job(nx_work_fn_t *fn, void **arg)
{
    static bool deferred_first;
    const nx_tick_t now = nx_tick_count;
    deferred_first = !deferred_first;
    if (deferred_first) {
        return next_deferred(fn, arg) || next_timer(now, fn, arg);
    }
    return next_timer(now, fn, arg) || next_deferred(fn, arg);
}

void nx_service_run(void)
{
    nx_task_t *self = nx_current;
    for (;;) {
        nx_work_fn_t fn = NULL;
        void *arg = NULL;
        const nx_irq_state_t irq = nx_port_irq_save();
        const bool found = next_job(&fn, &arg);
        nx_port_irq_restore(irq);
        if (!found) {
            return;
        }
        if (self != NULL) {
            self->no_block = true; /* a blocking callback would stall every timer */
        }
        fn(arg);
        if (self != NULL) {
            self->no_block = false;
        }
    }
}
