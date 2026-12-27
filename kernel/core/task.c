/* Task lifecycle. Tasks live in a static table; callers own the stacks. */
#include "nx_internal.h"

#include "nexos/nx_diag.h"

struct nx_task nx_tasks[NX_CONFIG_MAX_TASKS];
uint64_t nx_retired_runtime;

static bool alive(const nx_task_t *t) { return t->used && t->state != NX_TASK_TERMINATED; }

static uint32_t *align_up(uint32_t *p, uintptr_t bytes)
{
    return (uint32_t *)(((uintptr_t)p + bytes - 1u) & ~(bytes - 1u));
}

static bool stack_in_use(const uint32_t *lo, const uint32_t *hi)
{
    for (unsigned i = 0; i < NX_CONFIG_MAX_TASKS; ++i) {
        if (alive(&nx_tasks[i]) && lo < nx_tasks[i].stack_end && hi > nx_tasks[i].guard) {
            return true;
        }
    }
    return false;
}

nx_status_t nx_task_create(const nx_task_config_t *config, nx_task_t **out)
{
    if (nx_port_in_isr()) {
        return NX_ERR_ISR;
    }
    if (nx_kernel_state() == NX_KERNEL_UNINIT) {
        return NX_ERR_STATE;
    }
    if (config == NULL || config->entry == NULL || config->stack == NULL ||
        config->priority == 0u || config->priority >= NX_CONFIG_MAX_PRIORITIES ||
        config->stack_words < NX_CONFIG_MIN_STACK_WORDS || config->period > NX_MAX_TIMEOUT ||
        config->deadline > NX_MAX_TIMEOUT ||
        /* Without a deadline a task would sort ahead of every real EDF job. */
        (config->priority == NX_CONFIG_EDF_PRIORITY && config->period == 0u &&
         config->deadline == 0u)) {
        return NX_ERR_PARAM;
    }

    const nx_irq_state_t irq = nx_port_irq_save();
    uint32_t *const lo = config->stack;
    uint32_t *const hi = config->stack + config->stack_words;
    nx_task_t *t = NULL;
    nx_status_t status = stack_in_use(lo, hi) ? NX_ERR_PARAM : NX_ERR_NOMEM;
    for (unsigned i = 0; status == NX_ERR_NOMEM && i < NX_CONFIG_MAX_TASKS; ++i) {
        if (!alive(&nx_tasks[i]) && &nx_tasks[i] != nx_current) {
            t = &nx_tasks[i];
            nx_retired_runtime += t->runtime; /* keep CPU statistics complete */
            *t = (struct nx_task){.used = true, .id = (uint16_t)i};
            status = NX_OK;
        }
    }
    if (status == NX_OK) {
        t->name = config->name != NULL ? config->name : "?";
        t->guard = align_up(lo, NX_GUARD_WORDS * sizeof(uint32_t));
        t->stack_end = hi;
        for (uint32_t *p = t->guard; p < hi; ++p) {
            *p = NX_STACK_FILL;
        }
        t->sp = nx_port_stack_init(hi, config->entry, config->arg);
        t->priority = t->base_priority = config->priority;
        t->period = config->period;
        t->rel_deadline = config->deadline != 0u ? config->deadline : config->period;
        t->release = nx_tick_count;
        t->abs_deadline = t->release + t->rel_deadline;
        nx_list_init(&t->held_mutexes);
        t->state = nx_sched_started() ? NX_TASK_READY : NX_TASK_CREATED;
        nx_ready_add(t);
        if (out != NULL) {
            *out = t;
        }
        nx_sched_preempt();
    }
    nx_port_irq_restore(irq);
    return status;
}

/* Resolves NULL to the caller and applies the checks every state change needs. */
static nx_status_t resolve(nx_task_t **task)
{
    if (nx_port_in_isr()) {
        return NX_ERR_ISR;
    }
    if (*task == NULL) {
        *task = nx_current;
    }
    if (*task == NULL || (*task)->system) {
        return NX_ERR_PARAM;
    }
    return alive(*task) ? NX_OK : NX_ERR_STATE;
}

/* Takes a task off the ready or wait structures. Caller holds the lock. */
static void detach(nx_task_t *t)
{
    if (t->state == NX_TASK_BLOCKED) {
        nx_wait_wake(t, NX_ERR_ABORTED);
    }
    if (t->state != NX_TASK_SUSPENDED) {
        nx_ready_remove(t);
    }
}

static nx_status_t stop_task(nx_task_t *task, nx_task_state_t target)
{
    nx_status_t status = resolve(&task);
    if (status != NX_OK) {
        return status;
    }
    const nx_irq_state_t irq = nx_port_irq_save();
    const bool self = task == nx_current;
    if ((self && nx_sched_started() && !nx_can_block(irq)) ||
        (target == NX_TASK_TERMINATED && !nx_list_empty(&task->held_mutexes))) {
        status = NX_ERR_STATE; /* would orphan a mutex, or cannot switch away */
    } else if (task->state != target) {
        /* The scheduler must not switch while the task is between lists. */
        nx_sched_lock();
        detach(task);
        task->state = target;
        nx_trace(NX_TRACE_STOP, task, (uint8_t)target);
        nx_sched_unlock();
        nx_sched_preempt();
    }
    nx_port_irq_restore(irq);
    return status;
}

nx_status_t nx_task_delete(nx_task_t *task) { return stop_task(task, NX_TASK_TERMINATED); }
nx_status_t nx_task_suspend(nx_task_t *task) { return stop_task(task, NX_TASK_SUSPENDED); }

nx_status_t nx_task_resume(nx_task_t *task)
{
    nx_status_t status = resolve(&task);
    if (status != NX_OK) {
        return status;
    }
    const nx_irq_state_t irq = nx_port_irq_save();
    if (task->state != NX_TASK_SUSPENDED) {
        status = NX_ERR_STATE;
    } else {
        task->state = nx_sched_started() ? NX_TASK_READY : NX_TASK_CREATED;
        nx_ready_add(task);
        nx_sched_preempt();
    }
    nx_port_irq_restore(irq);
    return status;
}

void nx_task_apply_priority(nx_task_t *t, nx_priority_t priority)
{
    if (t->state == NX_TASK_READY || t->state == NX_TASK_RUNNING || t->state == NX_TASK_CREATED) {
        nx_ready_remove(t);
        t->priority = priority;
        if (t == nx_current) {
            nx_ready_add_front(t);
        } else {
            nx_ready_add(t);
        }
    } else {
        t->priority = priority;
        if (t->wait_list != NULL) {
            nx_list_remove(&t->queue_node);
            nx_waitq_insert(t->wait_list, t);
        }
    }
    nx_trace(NX_TRACE_PRIORITY, t, priority);
}

nx_status_t nx_task_set_priority(nx_task_t *task, nx_priority_t priority)
{
    nx_status_t status = resolve(&task);
    if (status != NX_OK) {
        return status;
    }
    if (priority == 0u || priority >= NX_CONFIG_MAX_PRIORITIES ||
        (priority == NX_CONFIG_EDF_PRIORITY && task->rel_deadline == 0u)) {
        return NX_ERR_PARAM;
    }
    const nx_irq_state_t irq = nx_port_irq_save();
    task->base_priority = priority;
    nx_mutex_update_priority(task);
    nx_sched_preempt();
    nx_port_irq_restore(irq);
    return NX_OK;
}

nx_task_t *nx_task_current(void) { return nx_current; }
/* NULL means the caller; before the kernel starts there is none. */
static const nx_task_t *target(const nx_task_t *task) { return task != NULL ? task : nx_current; }

nx_task_state_t nx_task_state(const nx_task_t *task)
{
    task = target(task);
    return task != NULL ? task->state : NX_TASK_TERMINATED;
}

nx_priority_t nx_task_priority(const nx_task_t *task)
{
    task = target(task);
    return task != NULL ? task->priority : 0u;
}

uint32_t nx_task_missed_deadlines(const nx_task_t *task)
{
    task = target(task);
    return task != NULL ? task->missed_deadlines : 0u;
}

/* Blocks the caller for `ticks`. Caller holds the lock and has checked. */
static nx_task_t *sleep_locked(nx_tick_t ticks)
{
    nx_task_t *self = nx_current;
    nx_wait_block(NULL, ticks, NX_WAIT_DELAY, NULL);
    return self;
}

static nx_status_t delay_result(const nx_task_t *self)
{
    return self->wait_result == NX_ERR_TIMEOUT ? NX_OK : self->wait_result;
}

nx_status_t nx_task_delay(nx_tick_t ticks)
{
    if (nx_port_in_isr()) {
        return NX_ERR_ISR;
    }
    if (ticks > NX_MAX_TIMEOUT) {
        return NX_ERR_PARAM;
    }
    if (ticks == 0u) {
        nx_task_yield();
        return NX_OK;
    }
    const nx_irq_state_t irq = nx_port_irq_save();
    if (!nx_can_block(irq)) {
        nx_port_irq_restore(irq);
        return NX_ERR_STATE;
    }
    const nx_task_t *self = sleep_locked(ticks);
    nx_port_irq_restore(irq); /* the switch happens here */
    return delay_result(self);
}

nx_status_t nx_task_delay_until(nx_tick_t *previous, nx_tick_t period)
{
    if (nx_port_in_isr()) {
        return NX_ERR_ISR;
    }
    if (previous == NULL || period == 0u || period > NX_MAX_TIMEOUT) {
        return NX_ERR_PARAM;
    }
    const nx_irq_state_t irq = nx_port_irq_save();
    if (!nx_can_block(irq)) {
        nx_port_irq_restore(irq);
        return NX_ERR_STATE;
    }
    *previous += period;
    const int32_t remaining = (int32_t)(*previous - nx_tick_count);
    const nx_task_t *self = remaining > 0 ? sleep_locked((nx_tick_t)remaining) : NULL;
    nx_port_irq_restore(irq);
    return self != NULL ? delay_result(self) : NX_OK;
}

nx_status_t nx_task_wait_next_period(void)
{
    if (nx_port_in_isr()) {
        return NX_ERR_ISR;
    }
    const nx_irq_state_t irq = nx_port_irq_save();
    nx_task_t *self = nx_current;
    if (!nx_can_block(irq) || self->period == 0u) {
        nx_port_irq_restore(irq);
        return NX_ERR_STATE;
    }
    /* Tick t covers [t, t+1): finishing during tick `deadline` is late. */
    if ((int32_t)(nx_tick_count - self->abs_deadline) >= 0) {
        self->missed_deadlines++;
        nx_trace(NX_TRACE_MISS, self, 0u);
    }
    self->release += self->period;
    self->abs_deadline = self->release + self->rel_deadline;
    const int32_t remaining = (int32_t)(self->release - nx_tick_count);
    bool slept = false;
    if (remaining > 0) {
        (void)sleep_locked((nx_tick_t)remaining);
        slept = true;
    } else {
        nx_ready_remove(self); /* overrun: re-sort by the new deadline */
        nx_ready_add(self);
        nx_sched_preempt();
    }
    nx_port_irq_restore(irq);
    return slept ? delay_result(self) : NX_OK;
}
