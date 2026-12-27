/* Trace ring, task and system statistics, deadlock and stuck-task reports. */
#include "nexos/nx_diag.h"

#include "nx_internal.h"

static nx_trace_record_t ring[NX_CONFIG_TRACE_DEPTH];
static uint32_t ring_next, ring_used;
static nx_deadlock_hook_t deadlock_hook;

void nx_trace(uint8_t event, const nx_task_t *t, uint8_t arg)
{
#if NX_CONFIG_TRACE
    const nx_irq_state_t irq = nx_port_irq_save();
    ring[ring_next] =
        (nx_trace_record_t){.tick = nx_tick_count, .event = event, .arg = arg, .task = t->id};
    ring_next = (ring_next + 1u) % NX_CONFIG_TRACE_DEPTH;
    if (ring_used < NX_CONFIG_TRACE_DEPTH) {
        ring_used++;
    }
    nx_port_irq_restore(irq);
#else
    (void)event;
    (void)t;
    (void)arg;
#endif
}

uint32_t nx_diag_trace_count(void) { return ring_used; }

bool nx_diag_trace_get(uint32_t index, nx_trace_record_t *out)
{
    const nx_irq_state_t irq = nx_port_irq_save();
    const bool ok = out != NULL && index < ring_used;
    if (ok) {
        *out =
            ring[(ring_next + NX_CONFIG_TRACE_DEPTH - ring_used + index) % NX_CONFIG_TRACE_DEPTH];
    }
    nx_port_irq_restore(irq);
    return ok;
}

void nx_diag_trace_reset(void)
{
    const nx_irq_state_t irq = nx_port_irq_save();
    ring_next = ring_used = 0u;
    nx_port_irq_restore(irq);
}

static bool alive(const nx_task_t *t) { return t->used && t->state != NX_TASK_TERMINATED; }

/* Fill words never written, counted from the bottom of the usable stack. */
static uint32_t untouched(const nx_task_t *t)
{
    const uint32_t *p = t->guard + NX_GUARD_WORDS;
    while (p < t->stack_end && *p == NX_STACK_FILL) {
        p++;
    }
    return (uint32_t)(p - (t->guard + NX_GUARD_WORDS));
}

nx_status_t nx_diag_task(uint32_t index, nx_task_info_t *out)
{
    if (index >= NX_CONFIG_MAX_TASKS || out == NULL) {
        return NX_ERR_PARAM;
    }
    nx_sched_lock(); /* the stack scan is long: keep interrupts enabled */
    nx_task_t *t = &nx_tasks[index];
    nx_status_t status = NX_ERR_STATE;
    if (alive(t)) {
        uint32_t held = 0u;
        for (const nx_list_node_t *n = t->held_mutexes.head.next; n != &t->held_mutexes.head;
             n = n->next) {
            held++;
        }
        *out =
            (nx_task_info_t){.id = t->id,
                             .name = t->name,
                             .state = t->state,
                             .base_priority = t->base_priority,
                             .priority = t->priority,
                             .stack_words = (uint32_t)(t->stack_end - (t->guard + NX_GUARD_WORDS)),
                             .stack_free_words = untouched(t),
                             .runtime_cycles = t->runtime,
                             .switch_count = t->switch_count,
                             .missed_deadlines = t->missed_deadlines,
                             .held_mutexes = held,
                             .wait_kind = (uint8_t)t->wait_kind};
        status = NX_OK;
    }
    nx_sched_unlock();
    return status;
}

void nx_diag_system(nx_system_info_t *out)
{
    if (out == NULL) {
        return;
    }
    const nx_irq_state_t irq = nx_port_irq_save();
    *out = (nx_system_info_t){.ticks = nx_time_ticks64(),
                              .context_switches = nx_sched_switches(),
                              .scheduler_cycles = nx_sched_overhead(),
                              .tcb_bytes = sizeof(nx_tasks),
                              .total_cycles = nx_retired_runtime};
    for (unsigned i = 0; i < NX_CONFIG_MAX_TASKS; ++i) {
        if (nx_tasks[i].used) {
            out->total_cycles += nx_tasks[i].runtime;
        }
        out->tasks += alive(&nx_tasks[i]) ? 1u : 0u;
    }
    out->idle_cycles = nx_idle_task != NULL ? nx_idle_task->runtime : 0u;
    if (out->total_cycles != 0u) {
        out->cpu_permille =
            (uint32_t)((out->total_cycles - out->idle_cycles) * 1000u / out->total_cycles);
    }
    nx_port_irq_restore(irq);
}

void nx_diag_set_deadlock_hook(nx_deadlock_hook_t hook) { deadlock_hook = hook; }

void nx_diag_report_deadlock(const nx_task_t *task)
{
    nx_trace(NX_TRACE_DEADLOCK, task, 0u);
    if (deadlock_hook != NULL) {
        deadlock_hook(task);
    }
}

static const nx_task_t *blocked_on(const nx_task_t *t)
{
    return alive(t) && t->wait_kind == NX_WAIT_MUTEX ? ((const nx_mutex_t *)t->wait_object)->owner
                                                     : NULL;
}

uint32_t nx_diag_find_deadlock(uint16_t *ids, uint32_t max)
{
    uint32_t length = 0u;
    nx_sched_lock();
    for (unsigned i = 0; i < NX_CONFIG_MAX_TASKS && length == 0u; ++i) {
        const nx_task_t *start = &nx_tasks[i];
        const nx_task_t *t = blocked_on(start);
        for (uint32_t steps = 1u; t != NULL && steps <= NX_CONFIG_MAX_TASKS; ++steps) {
            if (t == start) {
                length = steps;
                break;
            }
            t = blocked_on(t);
        }
        if (length != 0u && ids != NULL) {
            t = start;
            for (uint32_t k = 0; k < length && k < max; ++k, t = blocked_on(t)) {
                ids[k] = t->id;
            }
        }
    }
    nx_sched_unlock();
    return length;
}

const nx_task_t *nx_diag_find_stuck(nx_tick_t ticks)
{
    const nx_task_t *found = NULL;
    nx_sched_lock();
    for (unsigned i = 0; i < NX_CONFIG_MAX_TASKS && found == NULL; ++i) {
        const nx_task_t *t = &nx_tasks[i];
        if (alive(t) && !t->system && t->state == NX_TASK_BLOCKED &&
            t->wait_kind != NX_WAIT_DELAY && nx_tick_count - t->blocked_since > ticks) {
            found = t;
        }
    }
    nx_sched_unlock();
    return found;
}
