#include <setjmp.h>

#include "host_port.h"
#include "nexos/nx_assert.h"
#include "unity.h"

static jmp_buf escape;
static uint32_t seen_line, calls;
static bool masked_in_hook;

static void hook(const char *file, uint32_t line)
{
    (void)file;
    calls++;
    seen_line = line;
    masked_in_hook = host_port_irqs_masked();
    longjmp(escape, 1);
}

void setUp(void)
{
    calls = 0;
    nx_port_irq_restore(0u);
    nx_panic_set_hook(hook);
}
void tearDown(void) {}

static void test_true_assertion_does_nothing(void)
{
    NX_ASSERT(1 == 1);
    TEST_ASSERT_EQUAL_UINT32(0, calls);
}

static void test_false_assertion_reports_line_with_interrupts_masked(void)
{
    volatile uint32_t expected = 0;
    if (setjmp(escape) == 0) {
        expected = __LINE__ + 1;
        NX_ASSERT(1 == 2);
        TEST_FAIL_MESSAGE("assertion returned");
    }
    TEST_ASSERT_EQUAL_UINT32(1, calls);
    TEST_ASSERT_EQUAL_UINT32(expected, seen_line);
    TEST_ASSERT_TRUE(masked_in_hook);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_true_assertion_does_nothing);
    RUN_TEST(test_false_assertion_reports_line_with_interrupts_masked);
    return UNITY_END();
}
