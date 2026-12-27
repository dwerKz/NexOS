#include "kernel_fixture.h"

void setUp(void) { TEST_ASSERT_EQUAL(NX_OK, nx_kernel_init()); }
void tearDown(void) {}

static void create_rejects_bad_config(void)
{
    nx_task_config_t c = {.entry = nothing, .priority = 1, .stack = stacks[0], .stack_words = 128};
    TEST_ASSERT_EQUAL(NX_ERR_PARAM, nx_task_create(NULL, NULL));
    c.priority = 0;
    TEST_ASSERT_EQUAL(NX_ERR_PARAM, nx_task_create(&c, NULL));
    c.priority = NX_CONFIG_MAX_PRIORITIES;
    TEST_ASSERT_EQUAL(NX_ERR_PARAM, nx_task_create(&c, NULL));
    c.priority = 1;
    c.stack_words = NX_CONFIG_MIN_STACK_WORDS - 1;
    TEST_ASSERT_EQUAL(NX_ERR_PARAM, nx_task_create(&c, NULL));
    c.stack_words = 128;
    TEST_ASSERT_EQUAL(NX_OK, nx_task_create(&c, NULL));
    TEST_ASSERT_EQUAL_MESSAGE(NX_ERR_PARAM, nx_task_create(&c, NULL), "stack already in use");
}

static void task_table_fills_and_slots_are_reused(void)
{
    nx_task_t *last = NULL;
    for (unsigned i = 0; i < NX_CONFIG_MAX_TASKS - 2; ++i) {
        last = spawn(1);
    }
    nx_task_config_t c = {.entry = nothing, .priority = 1, .stack = stacks[15], .stack_words = 128};
    TEST_ASSERT_EQUAL(NX_ERR_NOMEM, nx_task_create(&c, NULL));
    TEST_ASSERT_EQUAL(NX_OK, nx_task_delete(last));
    TEST_ASSERT_EQUAL(NX_TASK_TERMINATED, nx_task_state(last));
    TEST_ASSERT_EQUAL(NX_ERR_STATE, nx_task_resume(last));
    TEST_ASSERT_EQUAL(NX_OK, nx_task_create(&c, NULL));
}

static void null_handle_means_the_caller_in_queries(void)
{
    TEST_ASSERT_EQUAL(NX_TASK_TERMINATED, nx_task_state(NULL)); /* no caller yet */
    TEST_ASSERT_EQUAL_UINT8(0, nx_task_priority(NULL));
    (void)spawn(6);
    start();
    TEST_ASSERT_EQUAL(NX_TASK_RUNNING, nx_task_state(NULL));
    TEST_ASSERT_EQUAL_UINT8(6, nx_task_priority(NULL));
    TEST_ASSERT_EQUAL_UINT32(0, nx_task_missed_deadlines(NULL));
}

static void highest_priority_runs_and_preempts(void)
{
    nx_task_t *low = spawn(2);
    start();
    TEST_ASSERT_EQUAL_PTR(low, nx_task_current());
    nx_task_t *high = spawn(5);
    TEST_ASSERT_EQUAL_PTR(high, nx_task_current());
    TEST_ASSERT_EQUAL(NX_TASK_READY, nx_task_state(low));
    TEST_ASSERT_EQUAL(NX_OK, nx_task_delete(NULL));
    TEST_ASSERT_EQUAL_PTR(low, nx_task_current());
}

static void equal_priorities_round_robin_each_tick(void)
{
    nx_task_t *a = spawn(3), *b = spawn(3), *c = spawn(3);
    start();
    TEST_ASSERT_EQUAL_PTR(a, nx_task_current());
    ticks(1);
    TEST_ASSERT_EQUAL_PTR(b, nx_task_current());
    ticks(1);
    TEST_ASSERT_EQUAL_PTR(c, nx_task_current());
    ticks(1);
    TEST_ASSERT_EQUAL_PTR(a, nx_task_current());
    nx_task_yield();
    TEST_ASSERT_EQUAL_PTR(b, nx_task_current());
}

static void preempted_task_resumes_before_its_peers(void)
{
    nx_task_t *a = spawn(3);
    (void)spawn(3);
    start();
    nx_task_t *high = spawn(7);
    TEST_ASSERT_EQUAL(NX_OK, nx_task_suspend(high));
    TEST_ASSERT_EQUAL_PTR(a, nx_task_current());
}

static void delay_wakes_on_the_exact_tick(void)
{
    nx_task_t *t = spawn(4);
    start();
    (void)nx_task_delay(3);
    TEST_ASSERT_EQUAL(NX_TASK_BLOCKED, nx_task_state(t));
    TEST_ASSERT_EQUAL_PTR(nx_idle_task, nx_task_current());
    ticks(2);
    TEST_ASSERT_EQUAL(NX_TASK_BLOCKED, nx_task_state(t));
    ticks(1);
    TEST_ASSERT_EQUAL_PTR(t, nx_task_current());
}

static void delays_survive_tick_wraparound(void)
{
    nx_tick_count = 0xFFFFFFFEu;
    nx_task_t *a = spawn(4), *b = spawn(3);
    start();
    (void)nx_task_delay(5); /* wakes at tick 3, after the wrap */
    (void)nx_task_delay(1); /* b wakes at 0xFFFFFFFF, before it */
    ticks(1);
    TEST_ASSERT_EQUAL_PTR(b, nx_task_current());
    TEST_ASSERT_EQUAL(NX_TASK_BLOCKED, nx_task_state(a));
    ticks(4);
    TEST_ASSERT_EQUAL_PTR(a, nx_task_current());
}

static void suspend_cancels_a_delay(void)
{
    nx_task_t *t = spawn(4);
    start();
    (void)nx_task_delay(10);
    TEST_ASSERT_EQUAL(NX_OK, nx_task_suspend(t));
    TEST_ASSERT_EQUAL(NX_ERR_ABORTED, t->wait_result);
    ticks(20);
    TEST_ASSERT_EQUAL(NX_TASK_SUSPENDED, nx_task_state(t));
    TEST_ASSERT_EQUAL(NX_OK, nx_task_resume(t));
    TEST_ASSERT_EQUAL_PTR(t, nx_task_current());
}

static void scheduler_lock_defers_preemption(void)
{
    nx_task_t *low = spawn(2);
    start();
    nx_sched_lock();
    nx_task_t *high = spawn(9);
    TEST_ASSERT_EQUAL_PTR(low, nx_task_current());
    TEST_ASSERT_EQUAL_MESSAGE(NX_ERR_STATE, nx_task_delay(1), "no blocking while locked");
    nx_sched_unlock();
    TEST_ASSERT_EQUAL_PTR(high, nx_task_current());
}

static void blocking_inside_a_critical_section_is_refused(void)
{
    (void)spawn(2);
    start();
    const nx_irq_state_t irq = nx_port_irq_save();
    TEST_ASSERT_EQUAL(NX_ERR_STATE, nx_task_delay(1));
    nx_port_irq_restore(irq);
}

static void thread_apis_reject_interrupt_context(void)
{
    nx_task_t *t = spawn(2);
    start();
    host_port_set_in_isr(true);
    TEST_ASSERT_EQUAL(NX_ERR_ISR, nx_task_delay(1));
    TEST_ASSERT_EQUAL(NX_ERR_ISR, nx_task_suspend(t));
    TEST_ASSERT_EQUAL(NX_ERR_ISR, nx_task_delete(t));
}

static void edf_level_requires_a_deadline(void)
{
    nx_task_t *plain = spawn(3);
    const nx_task_config_t c = {.entry = nothing,
                                .priority = NX_CONFIG_EDF_PRIORITY,
                                .stack = stacks[10],
                                .stack_words = 128};
    TEST_ASSERT_EQUAL(NX_ERR_PARAM, nx_task_create(&c, NULL));
    TEST_ASSERT_EQUAL(NX_ERR_PARAM, nx_task_set_priority(plain, NX_CONFIG_EDF_PRIORITY));
}

/* Runs a two-task periodic set for one hyperperiod, one work unit per tick. */
static uint32_t misses(nx_priority_t prio_a, nx_priority_t prio_b)
{
    nx_task_t *a = spawn_periodic(prio_a, 5), *b = spawn_periodic(prio_b, 7);
    int left_a = 2, left_b = 4;
    start();
    for (int t = 0; t < 70; ++t) {
        nx_task_t *cur = nx_task_current();
        int *left = cur == a ? &left_a : cur == b ? &left_b : NULL;
        if (left != NULL && --*left == 0) {
            *left = cur == a ? 2 : 4;
            (void)nx_task_wait_next_period();
        }
        ticks(1);
    }
    return nx_task_missed_deadlines(a) + nx_task_missed_deadlines(b);
}

static void fixed_priority_misses_at_97_percent_load(void)
{
    TEST_ASSERT_GREATER_THAN_UINT32(0, misses(8, 7));
}

static void edf_meets_the_same_load(void)
{
    TEST_ASSERT_EQUAL_UINT32(0, misses(NX_CONFIG_EDF_PRIORITY, NX_CONFIG_EDF_PRIORITY));
}

int main(void)
{
    ISOLATED(create_rejects_bad_config);
    ISOLATED(task_table_fills_and_slots_are_reused);
    ISOLATED(null_handle_means_the_caller_in_queries);
    ISOLATED(highest_priority_runs_and_preempts);
    ISOLATED(equal_priorities_round_robin_each_tick);
    ISOLATED(preempted_task_resumes_before_its_peers);
    ISOLATED(delay_wakes_on_the_exact_tick);
    ISOLATED(delays_survive_tick_wraparound);
    ISOLATED(suspend_cancels_a_delay);
    ISOLATED(scheduler_lock_defers_preemption);
    ISOLATED(blocking_inside_a_critical_section_is_refused);
    ISOLATED(thread_apis_reject_interrupt_context);
    ISOLATED(fixed_priority_misses_at_97_percent_load);
    ISOLATED(edf_meets_the_same_load);
    ISOLATED(edf_level_requires_a_deadline);
    printf("isolated failures: %d\n", isolated_failures);
    return isolated_failures;
}
