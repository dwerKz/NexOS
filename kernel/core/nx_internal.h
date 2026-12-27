/* Kernel-private state. Applications must not include this. */
#ifndef NX_INTERNAL_H
#define NX_INTERNAL_H

#include "nexos/nx_kernel.h"
#include "nexos/nx_sync.h"
#include "nexos/nx_list.h"
#include "nexos/nx_port.h"
#include "nx_config.h"

typedef enum {
    NX_WAIT_NONE = 0,
    NX_WAIT_DELAY,
    NX_WAIT_MUTEX,
    NX_WAIT_SEM,
    NX_WAIT_EVENT,
    NX_WAIT_QUEUE_SEND,
    NX_WAIT_QUEUE_RECV,
    NX_WAIT_NOTIFY
} nx_wait_kind_t;

#define NX_STACK_FILL 0xA5A5A5A5u
#define NX_GUARD_WORDS 8u  /* MPU region: 32 bytes, 32-byte aligned */
#define NX_CANARY_WORDS 4u /* software check just above the guard */

struct nx_task {
    uint32_t *sp; /* must stay first: PendSV reads it at offset 0 */
    nx_list_node_t queue_node;
    nx_list_node_t delay_node;
    uint32_t *guard; /* bottom of the usable stack region */
    uint32_t *stack_end;
    const char *name;
    uint16_t id;
    nx_task_state_t state;
    nx_priority_t base_priority, priority;
    bool used, system, no_block;

    nx_tick_t wake_tick, blocked_since;
    nx_status_t wait_result;
    nx_wait_kind_t wait_kind;
    nx_list_t *wait_list;
    void *wait_object;
    void *wait_buffer;
    uint32_t wait_mask, wait_mode, wait_value;

    uint32_t notify_value;
    bool notify_pending;
    nx_list_t held_mutexes;

    nx_tick_t period, rel_deadline, abs_deadline, release;
    uint32_t missed_deadlines;

    uint64_t runtime;
    uint32_t switch_count;
};

extern struct nx_task *volatile nx_current;
extern struct nx_task nx_tasks[NX_CONFIG_MAX_TASKS];
extern nx_task_t *nx_idle_task, *nx_service_task;
extern uint64_t nx_retired_runtime; /* CPU time of tasks whose slot was reused */

/* sched.c: callers hold the kernel critical section. */
void nx_sched_reset(void);
void nx_sched_begin(void);
bool nx_sched_started(void);
bool nx_sched_locked(void);
void nx_ready_add(nx_task_t *t);
void nx_ready_add_front(nx_task_t *t);
void nx_ready_remove(nx_task_t *t);
void nx_sched_preempt(void);
void nx_sched_select(void); /* called by the port with kernel interrupts masked */
void nx_sched_tick(void);
uint32_t nx_sched_switches(void);
uint64_t nx_sched_overhead(void);
extern volatile nx_tick_t nx_tick_count;

/* wait.c */
bool nx_can_block(nx_irq_state_t irq_before);
bool nx_timeout_valid(nx_tick_t timeout);
void nx_wait_block(nx_list_t *queue, nx_tick_t timeout, nx_wait_kind_t kind, void *object);
void nx_wait_wake(nx_task_t *t, nx_status_t result);
void nx_waitq_insert(nx_list_t *queue, nx_task_t *t);
nx_task_t *nx_waitq_first(const nx_list_t *queue);

/* Cross-module calls. */
void nx_task_apply_priority(nx_task_t *t, nx_priority_t priority);
void nx_mutex_update_priority(nx_task_t *t);
void nx_mutex_waiter_left(void *mutex);
void nx_timer_tick(nx_tick_t now);
void nx_timer_reset(void);
void nx_service_run(void); /* expired timers and deferred work */
void nx_trace(uint8_t event, const nx_task_t *t, uint8_t arg);
void nx_diag_report_deadlock(const nx_task_t *task);

#endif
