/*
 * Priority scheduler. Ready tasks sit in one list per priority; a bitmap finds
 * the highest non-empty level in O(1). The running task stays in its list, so a
 * preempted task resumes before its equal-priority peers. The EDF level is kept
 * sorted by absolute deadline (O(n) insert) and is not time sliced.
 */
#include "nx_internal.h"

#include "nexos/nx_assert.h"
#include "nexos/nx_diag.h"

struct nx_task *volatile nx_current;
volatile nx_tick_t nx_tick_count;

static nx_list_t ready[NX_CONFIG_MAX_PRIORITIES];
static uint32_t ready_bitmap;
static nx_list_t delayed; /* sorted by wake_tick */
static uint32_t tick_high, lock_count, switches;
static bool started;
static uint64_t overhead_cycles;
#if NX_CONFIG_RUNTIME_STATS
static uint64_t last_switch_cycles;
#endif

void nx_sched_reset(void)
{
    for (unsigned i = 0; i < NX_CONFIG_MAX_PRIORITIES; ++i) {
        nx_list_init(&ready[i]);
    }
    nx_list_init(&delayed);
    ready_bitmap = lock_count = switches = tick_high = 0u;
    nx_tick_count = 0u;
    nx_current = NULL;
    started = false;
}

void nx_sched_begin(void) { started = true; }
bool nx_sched_started(void) { return started; }
bool nx_sched_locked(void) { return lock_count != 0u; }
uint32_t nx_sched_switches(void) { return switches; }
uint64_t nx_sched_overhead(void) { return overhead_cycles; }

static nx_task_t *from_queue(nx_list_node_t *n) { return NX_CONTAINER(n, nx_task_t, queue_node); }

void nx_ready_add(nx_task_t *t)
{
    nx_list_t *level = &ready[t->priority];
    nx_list_node_t *pos = &level->head;
    if (t->priority == NX_CONFIG_EDF_PRIORITY) {
        for (pos = level->head.next; pos != &level->head; pos = pos->next) {
            if ((int32_t)(from_queue(pos)->abs_deadline - t->abs_deadline) > 0) {
                break;
            }
        }
    }
    nx_list_insert_before(pos, &t->queue_node);
    ready_bitmap |= 1u << t->priority;
}

void nx_ready_add_front(nx_task_t *t)
{
    if (t->priority == NX_CONFIG_EDF_PRIORITY) {
        nx_ready_add(t);
        return;
    }
    nx_list_insert_before(ready[t->priority].head.next, &t->queue_node);
    ready_bitmap |= 1u << t->priority;
}

void nx_ready_remove(nx_task_t *t)
{
    nx_list_remove(&t->queue_node);
    if (nx_list_empty(&ready[t->priority])) {
        ready_bitmap &= ~(1u << t->priority);
    }
}

static nx_task_t *ready_top(void)
{
    NX_ASSERT(ready_bitmap != 0u); /* the idle task is always ready */
    const unsigned level = 31u - (unsigned)__builtin_clz(ready_bitmap);
    return from_queue(ready[level].head.next);
}

void nx_sched_preempt(void)
{
    if (started && lock_count == 0u && ready_top() != nx_current) {
        nx_port_yield();
    }
}

static void check_stack(const nx_task_t *t)
{
#if NX_CONFIG_STACK_CHECK
    bool intact = true;
    for (unsigned i = 0; i < NX_CANARY_WORDS; ++i) {
        intact = intact && t->guard[NX_GUARD_WORDS + i] == NX_STACK_FILL;
    }
    NX_ASSERT(intact);
    NX_ASSERT(t->sp == NULL || t->sp >= t->guard + NX_GUARD_WORDS);
#else
    (void)t;
#endif
}

void nx_sched_select(void)
{
    nx_task_t *prev = nx_current;
#if NX_CONFIG_RUNTIME_STATS
    const uint64_t entered = nx_port_cycles();
    if (prev != NULL) {
        prev->runtime += entered - last_switch_cycles;
    }
    last_switch_cycles = entered;
#endif
    if (prev != NULL) {
        check_stack(prev);
    }
    if (lock_count != 0u && prev != NULL && prev->state == NX_TASK_RUNNING) {
        return;
    }

    nx_task_t *next = ready_top();
    if (prev != NULL && prev->state == NX_TASK_RUNNING) {
        prev->state = NX_TASK_READY;
    }
    next->state = NX_TASK_RUNNING;
    nx_current = next;
    if (next != prev) {
        next->switch_count++;
        switches++;
        nx_trace(NX_TRACE_SWITCH, next, next->priority);
#if NX_CONFIG_MPU_GUARD
        nx_port_stack_guard(next->guard);
#endif
    }
#if NX_CONFIG_RUNTIME_STATS
    overhead_cycles += nx_port_cycles() - entered;
#endif
}

static void delay_insert(nx_task_t *t)
{
    nx_list_node_t *pos = delayed.head.next;
    while (pos != &delayed.head &&
           (int32_t)(NX_CONTAINER(pos, nx_task_t, delay_node)->wake_tick - t->wake_tick) <= 0) {
        pos = pos->next;
    }
    nx_list_insert_before(pos, &t->delay_node);
}

/* ---- blocking ---------------------------------------------------------- */

void nx_waitq_insert(nx_list_t *queue, nx_task_t *t)
{
    /* Highest priority first, FIFO among equals. */
    nx_list_node_t *pos = queue->head.next;
    while (pos != &queue->head && from_queue(pos)->priority >= t->priority) {
        pos = pos->next;
    }
    nx_list_insert_before(pos, &t->queue_node);
}

nx_task_t *nx_waitq_first(const nx_list_t *queue)
{
    return nx_list_empty(queue) ? NULL : from_queue(queue->head.next);
}

bool nx_timeout_valid(nx_tick_t timeout)
{
    return timeout <= NX_MAX_TIMEOUT || timeout == NX_WAIT_FOREVER;
}

bool nx_can_block(nx_irq_state_t irq_before)
{
    return started && irq_before == 0u && lock_count == 0u && !nx_port_in_isr() &&
           nx_current != NULL && nx_current != nx_idle_task && !nx_current->no_block;
}

void nx_wait_block(nx_list_t *queue, nx_tick_t timeout, nx_wait_kind_t kind, void *object)
{
    nx_task_t *t = nx_current;
    nx_ready_remove(t);
    t->state = NX_TASK_BLOCKED;
    t->wait_result = NX_ERR_TIMEOUT;
    t->wait_kind = kind;
    t->wait_object = object;
    t->blocked_since = nx_tick_count;
    t->wait_list = queue;
    if (queue != NULL) {
        nx_waitq_insert(queue, t);
    }
    if (timeout != NX_WAIT_FOREVER) {
        t->wake_tick = nx_tick_count + timeout;
        delay_insert(t);
    }
    nx_trace(NX_TRACE_BLOCK, t, (uint8_t)kind);
    nx_port_yield();
}

void nx_wait_wake(nx_task_t *t, nx_status_t result)
{
    if (t->wait_list != NULL) {
        nx_list_remove(&t->queue_node);
        t->wait_list = NULL;
    }
    nx_list_remove(&t->delay_node);
    const nx_wait_kind_t kind = t->wait_kind;
    void *const object = t->wait_object;
    t->wait_kind = NX_WAIT_NONE;
    t->wait_result = result;
    t->state = NX_TASK_READY;
    nx_ready_add(t);
    nx_trace(NX_TRACE_WAKE, t, (uint8_t)result);
    /* A waiter that gave up may no longer justify its owner's boost. */
    if (kind == NX_WAIT_MUTEX && result != NX_OK) {
        nx_mutex_waiter_left(object);
    }
    nx_sched_preempt();
}

/* ---- time -------------------------------------------------------------- */

void nx_sched_tick(void)
{
    const nx_tick_t now = nx_tick_count + 1u;
    nx_tick_count = now;
    // cppcheck-suppress knownConditionTrueFalse ; false positive: the counter wraps
    if (now == 0u) {
        tick_high++;
    }
    while (!nx_list_empty(&delayed)) {
        nx_task_t *t = NX_CONTAINER(delayed.head.next, nx_task_t, delay_node);
        if ((int32_t)(now - t->wake_tick) < 0) {
            break;
        }
        nx_wait_wake(t, NX_ERR_TIMEOUT);
    }

    /* Round robin: the running task goes behind its peers. */
    nx_task_t *cur = nx_current;
    if (started && lock_count == 0u && cur != NULL && cur->state == NX_TASK_RUNNING &&
        cur->priority != NX_CONFIG_EDF_PRIORITY &&
        ready[cur->priority].head.next == &cur->queue_node &&
        cur->queue_node.next != &ready[cur->priority].head) {
        nx_ready_remove(cur);
        nx_ready_add(cur);
    }
    nx_timer_tick(now);
    nx_sched_preempt();
}

void nx_task_yield(void)
{
    const nx_irq_state_t irq = nx_port_irq_save();
    nx_task_t *cur = nx_current;
    if (started && !nx_port_in_isr() && cur != NULL && cur->priority != NX_CONFIG_EDF_PRIORITY) {
        nx_ready_remove(cur);
        nx_ready_add(cur);
        nx_sched_preempt();
    }
    nx_port_irq_restore(irq);
}

void nx_sched_lock(void)
{
    const nx_irq_state_t irq = nx_port_irq_save();
    lock_count++;
    nx_port_irq_restore(irq);
}

void nx_sched_unlock(void)
{
    const nx_irq_state_t irq = nx_port_irq_save();
    NX_ASSERT(lock_count != 0u);
    if (--lock_count == 0u) {
        nx_sched_preempt();
    }
    nx_port_irq_restore(irq);
}

nx_tick_t nx_time_ticks(void) { return nx_tick_count; }

uint64_t nx_time_ticks64(void)
{
    const nx_irq_state_t irq = nx_port_irq_save();
    const uint64_t value = ((uint64_t)tick_high << 32) | nx_tick_count;
    nx_port_irq_restore(irq);
    return value;
}

nx_tick_t nx_time_ms_to_ticks(uint32_t ms)
{
    const uint64_t ticks = ((uint64_t)ms * NX_CONFIG_TICK_HZ + 999u) / 1000u;
    return ticks > NX_MAX_TIMEOUT ? NX_MAX_TIMEOUT : (nx_tick_t)ticks;
}
