#include <string.h>

#include "nexos/nx_status.h"
#include "unity.h"

void setUp(void) {}
void tearDown(void) {}

static void test_every_code_has_its_own_name(void)
{
    for (int a = NX_OK; a <= NX_ERR_ABORTED; ++a) {
        TEST_ASSERT_NOT_EQUAL(0, strcmp(nx_status_str((nx_status_t)a), "NX_UNKNOWN"));
        for (int b = a + 1; b <= NX_ERR_ABORTED; ++b) {
            TEST_ASSERT_NOT_EQUAL(
                0, strcmp(nx_status_str((nx_status_t)a), nx_status_str((nx_status_t)b)));
        }
    }
}

static void test_out_of_range_code_is_unknown(void)
{
    TEST_ASSERT_EQUAL_STRING("NX_UNKNOWN", nx_status_str((nx_status_t)99));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_every_code_has_its_own_name);
    RUN_TEST(test_out_of_range_code_is_unknown);
    return UNITY_END();
}
