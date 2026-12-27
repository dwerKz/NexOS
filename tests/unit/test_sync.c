/* Blocking calls only record a switch on the host; results are read from TCBs. */
#include "kernel_fixture.h"
#include "nexos/nx_diag.h"
#include "nexos/nx_sync.h"

static nx_mutex_t m1, m2;
static nx_sem_t sem;
static int deadlocks_reported;

void setUp(void) { TEST_ASSERT_EQUAL(NX_OK, nx_kernel_init()); }
void tearDown(void) {}

static void mutex_tracks_ownership_and_recursion(void)
{
    (void)spawn(3);
    start();
    TEST_ASSERT_EQUAL(NX_OK, nx_mutex_init(&m1, 0));
    TEST_ASSERT_EQUAL(NX_ERR_STATE, nx_mutex_unlock(&m1));
    TEST_ASSERT_EQUAL(NX_OK, nx_mutex_lock(&m1, NX_NO_WAIT));
    TEST_ASSERT_EQUAL(NX_ERR_STATE, nx_mutex_lock(&m1, NX_NO_WAIT));
    TEST_ASSERT_EQUAL_MESSAGE(NX_ERR_STATE, nx_task_delete(NULL), "would orphan the mutex");
    TEST_ASSERT_EQUAL(NX_OK, nx_mutex_unlock(&m1));
    TEST_ASSERT_EQUAL(NX_OK, nx_mutex_init(&m2, NX_MUTEX_RECURSIVE));
    TEST_ASSERT_EQUAL(NX_OK, nx_mutex_lock(&m2, NX_NO_WAIT));
    TEST_ASSERT_EQUAL(NX_OK, nx_mutex_lock(&m2, NX_NO_WAIT));
    TEST_ASSERT_EQUAL(NX_OK, nx_mutex_unlock(&m2));
    TEST_ASSERT_NOT_NULL(m2.owner);
    TEST_ASSERT_EQUAL(NX_OK, nx_mutex_unlock(&m2));
    TEST_ASSERT_NULL(m2.owner);
}

static void inheritance_boosts_along_a_chain_and_hands_over(void)
{
    nx_task_t *low = spawn(2);
    start();
    nx_mutex_init(&m1, 0);
    nx_mutex_init(&m2, 0);
    (void)nx_mutex_lock(&m1, NX_NO_WAIT);
    nx_task_t *mid = spawn(5);
    (void)nx_mutex_lock(&m2, NX_NO_WAIT);
    (void)nx_mutex_lock(&m1, NX_WAIT_FOREVER); /* mid waits for low */
    TEST_ASSERT_EQUAL_UINT8(5, nx_task_priority(low));
    nx_task_t *high = spawn(9);
    (void)nx_mutex_lock(&m2, NX_WAIT_FOREVER); /* high waits for mid */
    TEST_ASSERT_EQUAL_UINT8(9, nx_task_priority(mid));
    TEST_ASSERT_EQUAL_UINT8(9, nx_task_priority(low));
    TEST_ASSERT_EQUAL_PTR(low, nx_task_current());
    TEST_ASSERT_EQUAL(NX_OK, nx_mutex_unlock(&m1));
    TEST_ASSERT_EQUAL_UINT8(2, nx_task_priority(low));
    TEST_ASSERT_EQUAL_PTR(mid, nx_task_current());
    TEST_ASSERT_EQUAL(NX_OK, mid->wait_result);
    TEST_ASSERT_EQUAL(NX_OK, nx_mutex_unlock(&m2));
    TEST_ASSERT_EQUAL_PTR(high, nx_task_current());
    TEST_ASSERT_EQUAL_PTR(high, m2.owner);
    TEST_ASSERT_EQUAL_UINT8(5, nx_task_priority(mid));
}

static void changing_priority_reschedules_and_propagates(void)
{
    nx_task_t *a = spawn(5), *b = spawn(3);
    start();
    TEST_ASSERT_EQUAL(NX_OK, nx_task_set_priority(b, 8));
    TEST_ASSERT_EQUAL_PTR(b, nx_task_current());
    TEST_ASSERT_EQUAL(NX_OK, nx_task_set_priority(NULL, 2));
    TEST_ASSERT_EQUAL_PTR(a, nx_task_current());
    nx_mutex_init(&m1, 0);
    (void)nx_mutex_lock(&m1, NX_NO_WAIT); /* a owns it */
    nx_task_t *waiter = spawn(9);
    (void)nx_mutex_lock(&m1, NX_WAIT_FOREVER);
    TEST_ASSERT_EQUAL(NX_OK, nx_task_set_priority(waiter, 12));
    TEST_ASSERT_EQUAL_UINT8(12, nx_task_priority(a));
    TEST_ASSERT_EQUAL(NX_OK, nx_task_set_priority(a, 4)); /* base only: boost stays */
    TEST_ASSERT_EQUAL_UINT8(12, nx_task_priority(a));
    TEST_ASSERT_EQUAL(NX_OK, nx_mutex_unlock(&m1));
    TEST_ASSERT_EQUAL_UINT8(4, nx_task_priority(a));
}

static void without_inheritance_the_owner_stays_low(void)
{
    nx_task_t *low = spawn(2);
    start();
    nx_mutex_init(&m1, NX_MUTEX_NO_INHERIT);
    (void)nx_mutex_lock(&m1, NX_NO_WAIT);
    (void)spawn(9);
    (void)nx_mutex_lock(&m1, NX_WAIT_FOREVER);
    TEST_ASSERT_EQUAL_UINT8(2, nx_task_priority(low));
}

static void timed_out_or_suspended_waiter_removes_its_boost(void)
{
    nx_task_t *low = spawn(2);
    start();
    nx_mutex_init(&m1, 0);
    (void)nx_mutex_lock(&m1, NX_NO_WAIT);
    nx_task_t *high = spawn(9);
    (void)nx_mutex_lock(&m1, 3);
    TEST_ASSERT_EQUAL_UINT8(9, nx_task_priority(low));
    ticks(3);
    TEST_ASSERT_EQUAL_UINT8(2, nx_task_priority(low));
    TEST_ASSERT_EQUAL(NX_ERR_TIMEOUT, high->wait_result);
    (void)nx_mutex_lock(&m1, 50);
    TEST_ASSERT_EQUAL(NX_OK, nx_task_suspend(high));
    TEST_ASSERT_EQUAL_UINT8(2, nx_task_priority(low));
}

static void count_deadlock(const nx_task_t *t)
{
    (void)t;
    deadlocks_reported++;
}

static void circular_wait_is_reported_not_broken(void)
{
    nx_task_t *a = spawn(2);
    start();
    nx_diag_set_deadlock_hook(count_deadlock);
    nx_mutex_init(&m1, 0);
    nx_mutex_init(&m2, 0);
    (void)nx_mutex_lock(&m1, NX_NO_WAIT);
    nx_task_t *b = spawn(5);
    (void)nx_mutex_lock(&m2, NX_NO_WAIT);
    (void)nx_mutex_lock(&m1, NX_WAIT_FOREVER);
    uint16_t ids[4];
    TEST_ASSERT_EQUAL_UINT32(0, nx_diag_find_deadlock(ids, 4));
    (void)nx_mutex_lock(&m2, NX_WAIT_FOREVER);
    TEST_ASSERT_EQUAL(1, deadlocks_reported);
    TEST_ASSERT_EQUAL_UINT32(2, nx_diag_find_deadlock(ids, 4));
    TEST_ASSERT_EQUAL(NX_TASK_BLOCKED, nx_task_state(a));
    TEST_ASSERT_EQUAL(NX_TASK_BLOCKED, nx_task_state(b));
    ticks(10);
    TEST_ASSERT_NOT_NULL(nx_diag_find_stuck(5));
}

static void semaphore_counts_times_out_and_wakes_by_priority(void)
{
    nx_task_t *low = spawn(2);
    start();
    TEST_ASSERT_EQUAL(NX_ERR_PARAM, nx_sem_init(&sem, 2, 1));
    nx_sem_init(&sem, 1, 2);
    TEST_ASSERT_EQUAL(NX_OK, nx_sem_take(&sem, NX_NO_WAIT));
    TEST_ASSERT_EQUAL(NX_ERR_TIMEOUT, nx_sem_take(&sem, NX_NO_WAIT));
    (void)nx_sem_take(&sem, NX_WAIT_FOREVER);
    nx_task_t *high = spawn(9);
    (void)nx_sem_take(&sem, 4);
    TEST_ASSERT_EQUAL(NX_OK, nx_sem_give(&sem));
    TEST_ASSERT_EQUAL_PTR(high, nx_task_current());
    TEST_ASSERT_EQUAL(NX_OK, high->wait_result);
    TEST_ASSERT_EQUAL(NX_TASK_BLOCKED, nx_task_state(low));
    TEST_ASSERT_EQUAL_UINT32(0, sem.count); /* the token was handed over */
    ticks(10);
    TEST_ASSERT_EQUAL(NX_OK, high->wait_result);
    nx_sem_give(&sem);
    nx_sem_give(&sem);
    nx_sem_give(&sem);
    TEST_ASSERT_EQUAL(NX_ERR_STATE, nx_sem_give(&sem));
}

static void event_any_and_all_with_clear(void)
{
    nx_event_t e;
    nx_task_t *a = spawn(8), *b = spawn(7);
    start();
    nx_event_init(&e);
    (void)nx_event_wait(&e, 0x3, NX_EVENT_ALL | NX_EVENT_CLEAR, NX_WAIT_FOREVER, NULL);
    (void)nx_event_wait(&e, 0x6, NX_EVENT_ANY, NX_WAIT_FOREVER, NULL);
    nx_event_set(&e, 0x2);
    TEST_ASSERT_EQUAL(NX_TASK_BLOCKED, nx_task_state(a));
    TEST_ASSERT_EQUAL_PTR(b, nx_task_current());
    (void)nx_event_wait(&e, 0x8, NX_EVENT_ANY, NX_WAIT_FOREVER, NULL);
    nx_event_set(&e, 0x9);
    TEST_ASSERT_EQUAL_PTR(a, nx_task_current());
    TEST_ASSERT_EQUAL_HEX32(0x8, nx_event_get(&e)); /* a cleared bits 0 and 1 */
}

static void queue_is_fifo_and_hands_over_to_waiters(void)
{
    static int store[2];
    static int got, pending = 30;
    nx_queue_t q;
    nx_task_t *low = spawn(2);
    start();
    nx_queue_init(&q, store, sizeof(int), 2);
    int v = 10, out = 0;
    TEST_ASSERT_EQUAL(NX_OK, nx_queue_send(&q, &v, NX_NO_WAIT));
    v = 20;
    TEST_ASSERT_EQUAL(NX_OK, nx_queue_send(&q, &v, NX_NO_WAIT));
    TEST_ASSERT_EQUAL(NX_ERR_TIMEOUT, nx_queue_send(&q, &v, NX_NO_WAIT));
    nx_task_t *high = spawn(9);
    (void)nx_queue_send(&q, &pending, NX_WAIT_FOREVER); /* blocks: full */
    TEST_ASSERT_EQUAL_PTR(low, nx_task_current());
    TEST_ASSERT_EQUAL(NX_OK, nx_queue_receive(&q, &out, NX_NO_WAIT));
    TEST_ASSERT_EQUAL(10, out);
    TEST_ASSERT_EQUAL_PTR(high, nx_task_current());
    TEST_ASSERT_EQUAL(NX_OK, nx_queue_receive(&q, &out, NX_NO_WAIT));
    TEST_ASSERT_EQUAL(20, out);
    TEST_ASSERT_EQUAL(NX_OK, nx_queue_receive(&q, &out, NX_NO_WAIT));
    TEST_ASSERT_EQUAL(30, out);
    (void)nx_queue_receive(&q, &got, NX_WAIT_FOREVER); /* blocks: empty */
    v = 40;
    TEST_ASSERT_EQUAL(NX_OK, nx_queue_send(&q, &v, NX_NO_WAIT));
    TEST_ASSERT_EQUAL(40, got);
    TEST_ASSERT_EQUAL_UINT32(0, nx_queue_count(&q));
}

static void mailbox_shared_memory_and_isr_rules(void)
{
    static uint8_t block[16];
    nx_mailbox_t mb;
    nx_shm_t shm;
    uintptr_t value = 0;
    char out[6] = {0};
    (void)spawn(3);
    start();
    nx_mailbox_init(&mb);
    TEST_ASSERT_EQUAL(NX_OK, nx_mailbox_post(&mb, 1, NX_NO_WAIT));
    TEST_ASSERT_EQUAL(NX_ERR_TIMEOUT, nx_mailbox_post(&mb, 2, NX_NO_WAIT));
    TEST_ASSERT_EQUAL(NX_OK, nx_mailbox_overwrite(&mb, 3));
    TEST_ASSERT_EQUAL(NX_OK, nx_mailbox_fetch(&mb, &value, NX_NO_WAIT));
    TEST_ASSERT_EQUAL(3, value);
    nx_shm_init(&shm, block, sizeof(block));
    TEST_ASSERT_EQUAL(NX_OK, nx_shm_write(&shm, 4, "hello", 6, NX_NO_WAIT));
    TEST_ASSERT_EQUAL(NX_OK, nx_shm_read(&shm, 4, out, 6, NX_NO_WAIT));
    TEST_ASSERT_EQUAL_STRING("hello", out);
    TEST_ASSERT_EQUAL(NX_ERR_PARAM, nx_shm_write(&shm, 12, "hello", 6, NX_NO_WAIT));
    nx_sem_init(&sem, 0, 1);
    host_port_set_in_isr(true);
    TEST_ASSERT_EQUAL(NX_ERR_ISR, nx_sem_give(&sem));
    TEST_ASSERT_EQUAL(NX_OK, nx_sem_give_from_isr(&sem));
    host_port_set_isr_may_call(false);
    TEST_ASSERT_EQUAL(NX_ERR_ISR, nx_sem_give_from_isr(&sem));
}

int main(void)
{
    ISOLATED(mutex_tracks_ownership_and_recursion);
    ISOLATED(inheritance_boosts_along_a_chain_and_hands_over);
    ISOLATED(changing_priority_reschedules_and_propagates);
    ISOLATED(without_inheritance_the_owner_stays_low);
    ISOLATED(timed_out_or_suspended_waiter_removes_its_boost);
    ISOLATED(circular_wait_is_reported_not_broken);
    ISOLATED(semaphore_counts_times_out_and_wakes_by_priority);
    ISOLATED(event_any_and_all_with_clear);
    ISOLATED(queue_is_fifo_and_hands_over_to_waiters);
    ISOLATED(mailbox_shared_memory_and_isr_rules);
    return isolated_failures;
}
