/*
 * Mutexes with transitive priority inheritance. Ownership is handed straight to
 * the best waiter on unlock, so a lock attempt never has to retry.
 */
#include "nexos/nx_sync.h"

#include "nexos/nx_diag.h"
#include "nx_internal.h"

static const nx_mutex_t *held(const nx_list_node_t *n)
{
    return (const nx_mutex_t *)(const void *)((const char *)n - offsetof(nx_mutex_t, held_node));
}

/* Base priority, raised to that of the best waiter on any mutex held. */
static nx_priority_t effective(const nx_task_t *t)
{
    nx_priority_t best = t->base_priority;
    for (const nx_list_node_t *n = t->held_mutexes.head.next; n != &t->held_mutexes.head;
         n = n->next) {
        const nx_mutex_t *m = held(n);
        const nx_task_t *w = nx_waitq_first(&m->waiters);
        if ((m->flags & NX_MUTEX_NO_INHERIT) == 0u && w != NULL && w->priority > best) {
            best = w->priority;
        }
    }
    return best;
}

/* Follows owner -> blocked-on -> owner. The bound ends the walk in a deadlock. */
void nx_mutex_update_priority(nx_task_t *t)
{
    for (unsigned i = 0; t != NULL && i < NX_CONFIG_MAX_TASKS; ++i) {
        const nx_priority_t p = effective(t);
        if (p == t->priority) {
            break;
        }
        nx_task_apply_priority(t, p);
        t = t->wait_kind == NX_WAIT_MUTEX ? ((nx_mutex_t *)t->wait_object)->owner : NULL;
    }
}

void nx_mutex_waiter_left(void *mutex)
{
    nx_mutex_t *m = mutex;
    if (m->owner != NULL) {
        nx_mutex_update_priority(m->owner);
    }
}

nx_status_t nx_mutex_init(nx_mutex_t *m, uint32_t flags)
{
    if (m == NULL || (flags & ~(NX_MUTEX_RECURSIVE | NX_MUTEX_NO_INHERIT)) != 0u) {
        return NX_ERR_PARAM;
    }
    *m = (nx_mutex_t){.flags = flags};
    nx_list_init(&m->waiters);
    return NX_OK;
}

static void take(nx_mutex_t *m, nx_task_t *t)
{
    m->owner = t;
    m->count = 1u;
    nx_list_insert_before(&t->held_mutexes.head, &m->held_node);
}

static bool closes_cycle(const nx_mutex_t *m, const nx_task_t *self)
{
    const nx_task_t *o = m->owner;
    for (unsigned i = 0; o != NULL && i < NX_CONFIG_MAX_TASKS; ++i) {
        if (o == self) {
            return true;
        }
        o = o->wait_kind == NX_WAIT_MUTEX ? ((const nx_mutex_t *)o->wait_object)->owner : NULL;
    }
    return false;
}

nx_status_t nx_mutex_lock(nx_mutex_t *m, nx_tick_t timeout)
{
    if (m == NULL || !nx_timeout_valid(timeout)) {
        return NX_ERR_PARAM;
    }
    if (nx_port_in_isr()) {
        return NX_ERR_ISR;
    }
    const nx_irq_state_t irq = nx_port_irq_save();
    nx_task_t *self = nx_current;
    nx_status_t status = NX_OK;
    bool blocked = false;
    if (self == NULL) { /* ownership needs a running task */
        nx_port_irq_restore(irq);
        return NX_ERR_STATE;
    }
    if (m->owner == NULL) {
        take(m, self);
    } else if (m->owner == self) {
        if ((m->flags & NX_MUTEX_RECURSIVE) != 0u) {
            m->count++;
        } else {
            status = NX_ERR_STATE;
        }
    } else if (timeout == NX_NO_WAIT) {
        status = NX_ERR_TIMEOUT;
    } else if (!nx_can_block(irq)) {
        status = NX_ERR_STATE;
    } else {
        const bool deadlock = closes_cycle(m, self);
        nx_wait_block(&m->waiters, timeout, NX_WAIT_MUTEX, m);
        nx_mutex_update_priority(m->owner);
        if (deadlock) {
            nx_diag_report_deadlock(self);
        }
        blocked = true;
    }
    nx_port_irq_restore(irq); /* the switch happens here */
    return blocked ? self->wait_result : status;
}

nx_status_t nx_mutex_unlock(nx_mutex_t *m)
{
    if (m == NULL) {
        return NX_ERR_PARAM;
    }
    if (nx_port_in_isr()) {
        return NX_ERR_ISR;
    }
    const nx_irq_state_t irq = nx_port_irq_save();
    nx_task_t *self = nx_current;
    nx_status_t status = NX_ERR_STATE;
    if (self != NULL && m->owner == self) {
        status = NX_OK;
        if (--m->count == 0u) {
            nx_list_remove(&m->held_node);
            m->owner = NULL;
            nx_task_t *next = nx_waitq_first(&m->waiters);
            if (next != NULL) {
                take(m, next);
                nx_wait_wake(next, NX_OK);
                nx_mutex_update_priority(next);
            }
            nx_mutex_update_priority(self);
            nx_sched_preempt();
        }
    }
    nx_port_irq_restore(irq);
    return status;
}
