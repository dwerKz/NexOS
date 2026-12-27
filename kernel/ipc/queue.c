/*
 * FIFO of fixed-size items. A waiting peer is served directly, so wake and
 * timeout cannot both claim an item. Copies run with interrupts masked:
 * latency grows with item_size.
 */
#include "nexos/nx_ipc.h"

#include <string.h>

#include "nx_internal.h"

nx_status_t nx_queue_init(nx_queue_t *q, void *buffer, size_t item_size, size_t capacity)
{
    if (q == NULL || buffer == NULL || item_size == 0u || capacity == 0u) {
        return NX_ERR_PARAM;
    }
    *q = (nx_queue_t){.buffer = buffer, .item_size = item_size, .capacity = capacity};
    nx_list_init(&q->senders);
    nx_list_init(&q->receivers);
    return NX_OK;
}

static void push(nx_queue_t *q, const void *item)
{
    const size_t tail = (q->head + q->count) % q->capacity;
    memcpy(q->buffer + tail * q->item_size, item, q->item_size);
    q->count++;
}

/* Both return true when done without blocking. Caller holds the lock. */
static bool try_send(nx_queue_t *q, const void *item)
{
    nx_task_t *w = nx_waitq_first(&q->receivers);
    if (w != NULL) {
        memcpy(w->wait_buffer, item, q->item_size);
        nx_wait_wake(w, NX_OK);
        return true;
    }
    if (q->count == q->capacity) {
        return false;
    }
    push(q, item);
    return true;
}

static bool try_receive(nx_queue_t *q, void *item)
{
    if (q->count == 0u) {
        return false;
    }
    memcpy(item, q->buffer + q->head * q->item_size, q->item_size);
    q->head = (q->head + 1u) % q->capacity;
    q->count--;
    nx_task_t *w = nx_waitq_first(&q->senders);
    if (w != NULL) {
        push(q, w->wait_buffer);
        nx_wait_wake(w, NX_OK);
    }
    return true;
}

static nx_status_t transfer(nx_queue_t *q, void *item, nx_tick_t timeout, bool sending)
{
    if (q == NULL || item == NULL || !nx_timeout_valid(timeout)) {
        return NX_ERR_PARAM;
    }
    const nx_irq_state_t irq = nx_port_irq_save();
    nx_task_t *self = nx_current;
    nx_status_t status = NX_OK;
    bool blocked = false;
    if (!(sending ? try_send(q, item) : try_receive(q, item))) {
        if (timeout == NX_NO_WAIT) {
            status = NX_ERR_TIMEOUT;
        } else if (!nx_can_block(irq)) {
            status = NX_ERR_STATE;
        } else {
            self->wait_buffer = item;
            nx_wait_block(sending ? &q->senders : &q->receivers, timeout,
                          sending ? NX_WAIT_QUEUE_SEND : NX_WAIT_QUEUE_RECV, q);
            blocked = true;
        }
    }
    nx_port_irq_restore(irq);
    return blocked ? self->wait_result : status;
}

nx_status_t nx_queue_send(nx_queue_t *q, const void *item, nx_tick_t timeout)
{
    /* The sender's buffer is only ever read. */
    return nx_port_in_isr() ? NX_ERR_ISR : transfer(q, (void *)(uintptr_t)item, timeout, true);
}

nx_status_t nx_queue_receive(nx_queue_t *q, void *item, nx_tick_t timeout)
{
    return nx_port_in_isr() ? NX_ERR_ISR : transfer(q, item, timeout, false);
}

nx_status_t nx_queue_send_from_isr(nx_queue_t *q, const void *item)
{
    return nx_port_isr_may_call_kernel() ? transfer(q, (void *)(uintptr_t)item, NX_NO_WAIT, true)
                                         : NX_ERR_ISR;
}

nx_status_t nx_queue_receive_from_isr(nx_queue_t *q, void *item)
{
    return nx_port_isr_may_call_kernel() ? transfer(q, item, NX_NO_WAIT, false) : NX_ERR_ISR;
}

size_t nx_queue_count(const nx_queue_t *q) { return q != NULL ? q->count : 0u; }
