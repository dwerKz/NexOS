#include "nexos/nx_ipc.h"
#include "nexos/nx_port.h"

nx_status_t nx_mailbox_init(nx_mailbox_t *m)
{
    return m == NULL ? NX_ERR_PARAM : nx_queue_init(&m->queue, &m->slot, sizeof(m->slot), 1u);
}

nx_status_t nx_mailbox_post(nx_mailbox_t *m, uintptr_t value, nx_tick_t timeout)
{
    return m == NULL ? NX_ERR_PARAM : nx_queue_send(&m->queue, &value, timeout);
}

nx_status_t nx_mailbox_overwrite(nx_mailbox_t *m, uintptr_t value)
{
    if (m == NULL) {
        return NX_ERR_PARAM;
    }
    if (nx_port_in_isr()) {
        return NX_ERR_ISR;
    }
    const nx_irq_state_t irq = nx_port_irq_save();
    nx_status_t status = nx_queue_send(&m->queue, &value, NX_NO_WAIT);
    if (status == NX_ERR_TIMEOUT) { /* full: replace the content */
        m->slot = value;
        status = NX_OK;
    }
    nx_port_irq_restore(irq);
    return status;
}

nx_status_t nx_mailbox_fetch(nx_mailbox_t *m, uintptr_t *value, nx_tick_t timeout)
{
    return m == NULL ? NX_ERR_PARAM : nx_queue_receive(&m->queue, value, timeout);
}
