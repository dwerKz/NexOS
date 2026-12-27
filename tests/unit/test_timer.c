#include "kernel_fixture.h"
#include "nexos/nx_diag.h"
#include "nexos/nx_timer.h"

static uint32_t fired, worked;
static nx_status_t block_in_callback;

void setUp(void) { TEST_ASSERT_EQUAL(NX_OK, nx_kernel_init()); }
void tearDown(void) {}

static void on_timer(void *arg)
{
    (void)arg;
    fired++;
    block_in_callback = nx_task_delay(1);
}
static void on_work(void *arg) { worked += (uint32_t)(uintptr_t)arg; }

static void step(int n)
{
    while (n-- > 0) {
        ticks(1);
        nx_service_run();
    }
}

static void one_shot_and_periodic_timers(void)
{
    nx_timer_t once, periodic;
    (void)spawn(3);
    start();
    nx_timer_init(&once, on_timer, NULL);
    nx_timer_init(&periodic, on_work, (void *)100);
    TEST_ASSERT_EQUAL(NX_ERR_PARAM, nx_timer_start(&once, 0, 0));
    nx_timer_start(&once, 3, 0);
    nx_timer_start(&periodic, 2, 2);
    step(2);
    TEST_ASSERT_EQUAL_UINT32(0, fired);
    TEST_ASSERT_EQUAL_UINT32(100, worked);
    step(8);
    TEST_ASSERT_EQUAL_UINT32(1, fired);
    TEST_ASSERT_EQUAL_UINT32(500, worked);
    TEST_ASSERT_EQUAL(NX_ERR_STATE, block_in_callback);
    nx_timer_stop(&periodic);
    step(10);
    TEST_ASSERT_EQUAL_UINT32(500, worked);
}

static void late_service_skips_periods_instead_of_bursting(void)
{
    nx_timer_t t;
    (void)spawn(3);
    start();
    nx_timer_init(&t, on_work, (void *)1);
    nx_timer_start(&t, 2, 2);
    ticks(11);
    nx_service_run();
    TEST_ASSERT_EQUAL_UINT32(1, worked);
    TEST_ASSERT_EQUAL_UINT32(4, t.overruns);
    TEST_ASSERT_EQUAL_UINT32(12, t.expiry); /* stays on the original phase */
}

static void deferred_work_runs_in_order_and_reports_overflow(void)
{
    (void)spawn(3);
    start();
    for (unsigned i = 0; i < NX_CONFIG_DEFER_DEPTH; ++i) {
        TEST_ASSERT_EQUAL(NX_OK, nx_defer_from_isr(on_work, (void *)1));
    }
    TEST_ASSERT_EQUAL(NX_ERR_NOMEM, nx_defer_from_isr(on_work, (void *)1));
    TEST_ASSERT_EQUAL_PTR_MESSAGE(nx_service_task, nx_task_current(), "service woken");
    nx_service_run();
    TEST_ASSERT_EQUAL_UINT32(NX_CONFIG_DEFER_DEPTH, worked);
}

static uint32_t slow_runs, runs_before_work;
static nx_timer_t fast;

static void on_slow(void *arg)
{
    (void)arg;
    if (++slow_runs == 1u) {
        (void)nx_defer_from_isr(on_work, (void *)1);
    }
    if (worked != 0u && runs_before_work == 0u) {
        runs_before_work = slow_runs;
    }
    if (slow_runs == 10u) {
        (void)nx_timer_stop(&fast);
    }
    ticks(1); /* the callback takes a whole period */
}

static void slow_timer_does_not_starve_deferred_work(void)
{
    (void)spawn(3);
    start();
    nx_timer_init(&fast, on_slow, NULL);
    nx_timer_start(&fast, 1, 1);
    ticks(1);
    nx_service_run();
    TEST_ASSERT_EQUAL_UINT32(1, worked);
    TEST_ASSERT_TRUE(runs_before_work != 0u && runs_before_work <= 3u);
}

static void cpu_time_of_a_deleted_task_is_not_forgotten(void)
{
    nx_task_t *t = spawn(3);
    start();
    for (int i = 0; i < 20; ++i) {
        nx_task_yield();
        (void)nx_task_delay(1);
        ticks(1);
    }
    nx_system_info_t before, after;
    nx_diag_system(&before);
    TEST_ASSERT_EQUAL(NX_OK, nx_task_delete(t));
    stacks_used = 0;
    (void)spawn(3); /* reuses the slot */
    nx_diag_system(&after);
    TEST_ASSERT_TRUE(after.total_cycles >= before.total_cycles);
}

static void diagnostics_report_tasks_and_high_water(void)
{
    nx_task_t *t = spawn(3);
    start();
    stacks[0][100] = 1u; /* pretend the task dug this deep */
    nx_task_info_t info;
    TEST_ASSERT_EQUAL(NX_OK, nx_diag_task(t->id, &info));
    TEST_ASSERT_EQUAL_STRING("t", info.name);
    TEST_ASSERT_EQUAL(NX_TASK_RUNNING, info.state);
    TEST_ASSERT_UINT32_WITHIN(8, 90, info.stack_free_words);
    TEST_ASSERT_EQUAL(NX_ERR_STATE, nx_diag_task(10, &info));
    TEST_ASSERT_EQUAL(NX_ERR_PARAM, nx_diag_task(NX_CONFIG_MAX_TASKS, &info));
    ticks(5);
    nx_system_info_t s;
    nx_diag_system(&s);
    TEST_ASSERT_EQUAL_UINT32(3, s.tasks);
    TEST_ASSERT_EQUAL_UINT32(5, (uint32_t)s.ticks);
    TEST_ASSERT_TRUE(s.context_switches > 0 && s.cpu_permille <= 1000);
    TEST_ASSERT_TRUE(nx_diag_trace_count() > 0);
    nx_diag_trace_reset();
    TEST_ASSERT_EQUAL_UINT32(0, nx_diag_trace_count());
}

static void time_conversion_rounds_up(void)
{
    TEST_ASSERT_EQUAL_UINT32(0, nx_time_ms_to_ticks(0));
    TEST_ASSERT_EQUAL_UINT32(7, nx_time_ms_to_ticks(7));
    TEST_ASSERT_EQUAL_UINT32(NX_MAX_TIMEOUT, nx_time_ms_to_ticks(UINT32_MAX));
}

int main(void)
{
    ISOLATED(one_shot_and_periodic_timers);
    ISOLATED(late_service_skips_periods_instead_of_bursting);
    ISOLATED(deferred_work_runs_in_order_and_reports_overflow);
    ISOLATED(slow_timer_does_not_starve_deferred_work);
    ISOLATED(cpu_time_of_a_deleted_task_is_not_forgotten);
    ISOLATED(diagnostics_report_tasks_and_high_water);
    ISOLATED(time_conversion_rounds_up);
    return isolated_failures;
}
