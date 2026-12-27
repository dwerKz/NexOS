/* Direct-to-task notifications: the lightest signalling primitive. */
#include "nexos/nx_ipc.h"
#include "nx_internal.h"

static nx_status_t give(nx_task_t *task, uint32_t bits)
{
    if (task == NULL) {
        return NX_ERR_PARAM;
    }
    const nx_irq_state_t irq = nx_port_irq_save();
    nx_status_t status = NX_ERR_STATE;
    if (task->used && task->state != NX_TASK_TERMINATED) {
        status = NX_OK;
        task->notify_value |= bits;
        task->notify_pending = true;
        if (task->state == NX_TASK_BLOCKED && task->wait_kind == NX_WAIT_NOTIFY) {
            nx_wait_wake(task, NX_OK);
        }
    }
    nx_port_irq_restore(irq);
    return status;
}

nx_status_t nx_notify_give(nx_task_t *task, uint32_t bits)
{
    return nx_port_in_isr() ? NX_ERR_ISR : give(task, bits);
}

nx_status_t nx_notify_give_from_isr(nx_task_t *task, uint32_t bits)
{
    return nx_port_isr_may_call_kernel() ? give(task, bits) : NX_ERR_ISR;
}

static void collect(nx_task_t *self, uint32_t *bits)
{
    *bits = self->notify_value;
    self->notify_value = 0u;
    self->notify_pending = false;
}

nx_status_t nx_notify_wait(nx_tick_t timeout, uint32_t *bits)
{
    if (bits == NULL || !nx_timeout_valid(timeout)) {
        return NX_ERR_PARAM;
    }
    if (nx_port_in_isr()) {
        return NX_ERR_ISR;
    }
    nx_irq_state_t irq = nx_port_irq_save();
    nx_task_t *self = nx_current;
    nx_status_t status = NX_ERR_TIMEOUT;
    if (self != NULL && self->notify_pending) {
        collect(self, bits);
        status = NX_OK;
    } else if (timeout != NX_NO_WAIT) {
        if (self == NULL || !nx_can_block(irq)) {
            status = NX_ERR_STATE;
        } else {
            nx_wait_block(NULL, timeout, NX_WAIT_NOTIFY, NULL);
            nx_port_irq_restore(irq); /* the switch happens here */
            irq = nx_port_irq_save();
            status = self->wait_result;
            if (status == NX_OK) {
                collect(self, bits);
            }
        }
    }
    nx_port_irq_restore(irq);
    return status;
}
