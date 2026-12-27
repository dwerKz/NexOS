/* Mutexes, semaphores, event flags and mutex-guarded shared memory. */
#ifndef NEXOS_NX_SYNC_H
#define NEXOS_NX_SYNC_H

#include "nexos/nx_list.h"
#include "nexos/nx_status.h"

#define NX_MUTEX_RECURSIVE 1u
#define NX_MUTEX_NO_INHERIT 2u /* only for demonstrating priority inversion */

typedef struct {
    nx_task_t *owner;
    uint32_t count, flags;
    nx_list_t waiters;
    nx_list_node_t held_node;
} nx_mutex_t;

nx_status_t nx_mutex_init(nx_mutex_t *m, uint32_t flags);
nx_status_t nx_mutex_lock(nx_mutex_t *m, nx_tick_t timeout);
nx_status_t nx_mutex_unlock(nx_mutex_t *m);

typedef struct {
    uint32_t count, max;
    nx_list_t waiters;
} nx_sem_t;

/* max = 1 gives a binary semaphore. */
nx_status_t nx_sem_init(nx_sem_t *s, uint32_t initial, uint32_t max);
nx_status_t nx_sem_take(nx_sem_t *s, nx_tick_t timeout);
nx_status_t nx_sem_give(nx_sem_t *s); /* NX_ERR_STATE when already at max */
nx_status_t nx_sem_give_from_isr(nx_sem_t *s);

#define NX_EVENT_ANY 0u
#define NX_EVENT_ALL 1u
#define NX_EVENT_CLEAR 2u /* clear the waited bits on wake */

typedef struct {
    uint32_t flags;
    nx_list_t waiters;
} nx_event_t;

nx_status_t nx_event_init(nx_event_t *e);
nx_status_t nx_event_wait(nx_event_t *e, uint32_t mask, uint32_t mode, nx_tick_t timeout,
                          uint32_t *flags);
nx_status_t nx_event_set(nx_event_t *e, uint32_t bits);
nx_status_t nx_event_set_from_isr(nx_event_t *e, uint32_t bits);
nx_status_t nx_event_clear(nx_event_t *e, uint32_t bits);
uint32_t nx_event_get(const nx_event_t *e);

typedef struct {
    nx_mutex_t lock;
    uint8_t *data;
    size_t size;
} nx_shm_t;

nx_status_t nx_shm_init(nx_shm_t *shm, void *data, size_t size);
nx_status_t nx_shm_write(nx_shm_t *shm, size_t offset, const void *src, size_t len,
                         nx_tick_t timeout);
nx_status_t nx_shm_read(nx_shm_t *shm, size_t offset, void *dst, size_t len, nx_tick_t timeout);

#endif
