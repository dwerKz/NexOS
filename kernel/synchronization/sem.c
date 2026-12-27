#include "nexos/nx_sync.h"
#include "nx_internal.h"

nx_status_t nx_sem_init(nx_sem_t *s, uint32_t initial, uint32_t max)
{
    if (s == NULL || max == 0u || initial > max) {
        return NX_ERR_PARAM;
    }
    *s = (nx_sem_t){.count = initial, .max = max};
    nx_list_init(&s->waiters);
    return NX_OK;
}

nx_status_t nx_sem_take(nx_sem_t *s, nx_tick_t timeout)
{
    if (s == NULL || !nx_timeout_valid(timeout)) {
        return NX_ERR_PARAM;
    }
    if (nx_port_in_isr()) {
        return NX_ERR_ISR;
    }
    const nx_irq_state_t irq = nx_port_irq_save();
    nx_task_t *self = nx_current;
    nx_status_t status = NX_OK;
    bool blocked = false;
    if (s->count > 0u) {
        s->count--;
    } else if (timeout == NX_NO_WAIT) {
        status = NX_ERR_TIMEOUT;
    } else if (!nx_can_block(irq)) {
        status = NX_ERR_STATE;
    } else {
        nx_wait_block(&s->waiters, timeout, NX_WAIT_SEM, s);
        blocked = true;
    }
    nx_port_irq_restore(irq);
    return blocked ? self->wait_result : status;
}

static nx_status_t give(nx_sem_t *s)
{
    if (s == NULL) {
        return NX_ERR_PARAM;
    }
    const nx_irq_state_t irq = nx_port_irq_save();
    nx_status_t status = NX_OK;
    nx_task_t *w = nx_waitq_first(&s->waiters);
    if (w != NULL) {
        nx_wait_wake(w, NX_OK);
    } else if (s->count < s->max) {
        s->count++;
    } else {
        status = NX_ERR_STATE;
    }
    nx_port_irq_restore(irq);
    return status;
}

nx_status_t nx_sem_give(nx_sem_t *s) { return nx_port_in_isr() ? NX_ERR_ISR : give(s); }

nx_status_t nx_sem_give_from_isr(nx_sem_t *s)
{
    return nx_port_isr_may_call_kernel() ? give(s) : NX_ERR_ISR;
}
