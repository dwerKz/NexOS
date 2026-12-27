#include "nexos/nx_sync.h"
#include "nx_internal.h"

static bool satisfied(uint32_t flags, uint32_t mask, uint32_t mode)
{
    return (mode & NX_EVENT_ALL) != 0u ? (flags & mask) == mask : (flags & mask) != 0u;
}

nx_status_t nx_event_init(nx_event_t *e)
{
    if (e == NULL) {
        return NX_ERR_PARAM;
    }
    e->flags = 0u;
    nx_list_init(&e->waiters);
    return NX_OK;
}

nx_status_t nx_event_wait(nx_event_t *e, uint32_t mask, uint32_t mode, nx_tick_t timeout,
                          uint32_t *flags)
{
    if (e == NULL || mask == 0u || !nx_timeout_valid(timeout)) {
        return NX_ERR_PARAM;
    }
    if (nx_port_in_isr()) {
        return NX_ERR_ISR;
    }
    const nx_irq_state_t irq = nx_port_irq_save();
    nx_task_t *self = nx_current;
    nx_status_t status = NX_OK;
    bool blocked = false;
    if (satisfied(e->flags, mask, mode)) {
        if (flags != NULL) {
            *flags = e->flags;
        }
        if ((mode & NX_EVENT_CLEAR) != 0u) {
            e->flags &= ~mask;
        }
    } else if (timeout == NX_NO_WAIT) {
        status = NX_ERR_TIMEOUT;
    } else if (!nx_can_block(irq)) {
        status = NX_ERR_STATE;
    } else {
        self->wait_mask = mask;
        self->wait_mode = mode;
        nx_wait_block(&e->waiters, timeout, NX_WAIT_EVENT, e);
        blocked = true;
    }
    nx_port_irq_restore(irq);
    if (blocked) {
        status = self->wait_result;
        if (status == NX_OK && flags != NULL) {
            *flags = self->wait_value;
        }
    }
    return status;
}

/* O(waiters). Every satisfied waiter sees the bits before any are cleared. */
static nx_status_t set(nx_event_t *e, uint32_t bits)
{
    if (e == NULL) {
        return NX_ERR_PARAM;
    }
    const nx_irq_state_t irq = nx_port_irq_save();
    e->flags |= bits;
    uint32_t clear = 0u;
    nx_list_node_t *n = e->waiters.head.next;
    while (n != &e->waiters.head) {
        nx_task_t *t = NX_CONTAINER(n, nx_task_t, queue_node);
        n = n->next; /* waking unlinks t */
        if (satisfied(e->flags, t->wait_mask, t->wait_mode)) {
            t->wait_value = e->flags;
            if ((t->wait_mode & NX_EVENT_CLEAR) != 0u) {
                clear |= t->wait_mask;
            }
            nx_wait_wake(t, NX_OK);
        }
    }
    e->flags &= ~clear;
    nx_port_irq_restore(irq);
    return NX_OK;
}

nx_status_t nx_event_set(nx_event_t *e, uint32_t bits)
{
    return nx_port_in_isr() ? NX_ERR_ISR : set(e, bits);
}

nx_status_t nx_event_set_from_isr(nx_event_t *e, uint32_t bits)
{
    return nx_port_isr_may_call_kernel() ? set(e, bits) : NX_ERR_ISR;
}

nx_status_t nx_event_clear(nx_event_t *e, uint32_t bits)
{
    if (e == NULL) {
        return NX_ERR_PARAM;
    }
    const nx_irq_state_t irq = nx_port_irq_save();
    e->flags &= ~bits;
    nx_port_irq_restore(irq);
    return NX_OK;
}

uint32_t nx_event_get(const nx_event_t *e) { return e != NULL ? e->flags : 0u; }
