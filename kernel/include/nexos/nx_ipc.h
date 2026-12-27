/*
 * Message queues, mailboxes and task notifications. Thread functions may block;
 * *_from_isr functions never do and need an ISR at or below the syscall mask.
 */
#ifndef NEXOS_NX_IPC_H
#define NEXOS_NX_IPC_H

#include "nexos/nx_list.h"
#include "nexos/nx_status.h"

typedef struct {
    uint8_t *buffer; /* capacity * item_size bytes, owned by the caller */
    size_t item_size, capacity, head, count;
    nx_list_t senders, receivers;
} nx_queue_t;

nx_status_t nx_queue_init(nx_queue_t *q, void *buffer, size_t item_size, size_t capacity);
nx_status_t nx_queue_send(nx_queue_t *q, const void *item, nx_tick_t timeout);
nx_status_t nx_queue_receive(nx_queue_t *q, void *item, nx_tick_t timeout);
nx_status_t nx_queue_send_from_isr(nx_queue_t *q, const void *item);
nx_status_t nx_queue_receive_from_isr(nx_queue_t *q, void *item);
size_t nx_queue_count(const nx_queue_t *q);

/* A one-slot queue of words whose content can also be overwritten. */
typedef struct {
    nx_queue_t queue;
    uintptr_t slot;
} nx_mailbox_t;

nx_status_t nx_mailbox_init(nx_mailbox_t *m);
nx_status_t nx_mailbox_post(nx_mailbox_t *m, uintptr_t value, nx_tick_t timeout);
nx_status_t nx_mailbox_overwrite(nx_mailbox_t *m, uintptr_t value);
nx_status_t nx_mailbox_fetch(nx_mailbox_t *m, uintptr_t *value, nx_tick_t timeout);

/* Per-task 32-bit event word: no object needed, one waiter (the task itself). */
nx_status_t nx_notify_give(nx_task_t *task, uint32_t bits);
nx_status_t nx_notify_give_from_isr(nx_task_t *task, uint32_t bits);
nx_status_t nx_notify_wait(nx_tick_t timeout, uint32_t *bits);

#endif
