#include "host_port.h"
#include "nexos/nx_kernel.h"
#include "unity.h"

void setUp(void) {}
void tearDown(void) {}

/* One ordered walk: the kernel deliberately has no de-init. */
static void test_init_lifecycle(void)
{
    TEST_ASSERT_EQUAL(NX_KERNEL_UNINIT, nx_kernel_state());

    host_port_set_in_isr(true);
    TEST_ASSERT_EQUAL(NX_ERR_ISR, nx_kernel_init());
    host_port_set_in_isr(false);

    host_port_set_init_result(NX_ERR_PORT);
    TEST_ASSERT_EQUAL(NX_ERR_PORT, nx_kernel_init());
    TEST_ASSERT_EQUAL(NX_KERNEL_UNINIT, nx_kernel_state());
    TEST_ASSERT_FALSE(host_port_irqs_masked());

    host_port_set_init_result(NX_OK);
    TEST_ASSERT_EQUAL(NX_OK, nx_kernel_init());
    TEST_ASSERT_EQUAL(NX_KERNEL_READY, nx_kernel_state());
    TEST_ASSERT_FALSE(host_port_irqs_masked());

    TEST_ASSERT_EQUAL(NX_ERR_STATE, nx_kernel_init());
    TEST_ASSERT_EQUAL(NX_KERNEL_READY, nx_kernel_state());
}

static void test_init_keeps_callers_critical_section(void)
{
    const nx_irq_state_t outer = nx_port_irq_save();
    (void)nx_kernel_init();
    TEST_ASSERT_TRUE(host_port_irqs_masked());
    nx_port_irq_restore(outer);
    TEST_ASSERT_FALSE(host_port_irqs_masked());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_init_lifecycle);
    RUN_TEST(test_init_keeps_callers_critical_section);
    return UNITY_END();
}
