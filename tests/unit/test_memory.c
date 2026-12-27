#include <stdlib.h>
#include <string.h>

#include "kernel_fixture.h"
#include "nexos/nx_mem.h"

static _Alignas(8) uint8_t arena[4096];

void setUp(void) { TEST_ASSERT_EQUAL(NX_OK, nx_kernel_init()); }
void tearDown(void) {}

static void pool_hands_out_every_block_once(void)
{
    nx_pool_t p;
    void *b[4], *extra;
    TEST_ASSERT_EQUAL(NX_ERR_PARAM, nx_pool_init(&p, arena, 12, 4));
    TEST_ASSERT_EQUAL(NX_ERR_PARAM, nx_pool_init(&p, arena + 1, 16, 4));
    TEST_ASSERT_EQUAL(NX_OK, nx_pool_init(&p, arena, 16, 4));
    for (int i = 0; i < 4; ++i) {
        TEST_ASSERT_EQUAL(NX_OK, nx_pool_alloc(&p, &b[i]));
        for (int j = 0; j < i; ++j) {
            TEST_ASSERT_TRUE(b[i] != b[j]);
        }
    }
    TEST_ASSERT_EQUAL(NX_ERR_NOMEM, nx_pool_alloc(&p, &extra));
    TEST_ASSERT_EQUAL(NX_OK, nx_pool_free(&p, b[2]));
    TEST_ASSERT_EQUAL(NX_ERR_PARAM, nx_pool_free(&p, b[2]));
    TEST_ASSERT_EQUAL(NX_ERR_PARAM, nx_pool_free(&p, (uint8_t *)b[1] + 8));
    TEST_ASSERT_EQUAL(NX_ERR_PARAM, nx_pool_free(&p, arena + 1024));
    TEST_ASSERT_EQUAL(NX_OK, nx_pool_alloc(&p, &extra));
    TEST_ASSERT_EQUAL_PTR(b[2], extra);
}

static void heap_coalesces_and_rejects_bad_frees(void)
{
    nx_heap_t h;
    nx_heap_stats_t s0, s;
    TEST_ASSERT_EQUAL(NX_OK, nx_heap_init(&h, arena, sizeof(arena)));
    nx_heap_stats(&h, &s0);
    void *a = nx_heap_alloc(&h, 1), *b = nx_heap_alloc(&h, 100), *c = nx_heap_alloc(&h, 200);
    TEST_ASSERT_EQUAL(0, (uintptr_t)a % 8);
    TEST_ASSERT_EQUAL(0, (uintptr_t)c % 8);
    TEST_ASSERT_EQUAL(NX_OK, nx_heap_free(&h, a));
    TEST_ASSERT_EQUAL(NX_OK, nx_heap_free(&h, c));
    nx_heap_stats(&h, &s);
    TEST_ASSERT_EQUAL_UINT32(2, s.free_blocks);
    TEST_ASSERT_EQUAL(NX_ERR_PARAM, nx_heap_free(&h, a));
    TEST_ASSERT_EQUAL(NX_ERR_PARAM, nx_heap_free(&h, (uint8_t *)b + 4));
    TEST_ASSERT_EQUAL(NX_OK, nx_heap_free(&h, b));
    nx_heap_stats(&h, &s);
    TEST_ASSERT_EQUAL_UINT32(1, s.free_blocks);
    TEST_ASSERT_EQUAL(s0.free_bytes, s.free_bytes);
    TEST_ASSERT_TRUE(s.min_free_bytes < s.free_bytes);
    TEST_ASSERT_NULL(nx_heap_alloc(&h, sizeof(arena)));
    TEST_ASSERT_NULL(nx_heap_alloc(&h, SIZE_MAX - 2));
    nx_heap_stats(&h, &s);
    TEST_ASSERT_EQUAL_UINT32(2, s.failed_allocations);
}

static void heap_survives_random_pressure(void)
{
    nx_heap_t h;
    nx_heap_stats_t s0, s;
    TEST_ASSERT_EQUAL(NX_OK, nx_heap_init(&h, arena, sizeof(arena)));
    nx_heap_stats(&h, &s0);
    uint8_t *ptr[32] = {0};
    size_t len[32] = {0};
    srand(1);
    for (int i = 0; i < 20000; ++i) {
        const int k = rand() % 32;
        if (ptr[k] != NULL) {
            for (size_t j = 0; j < len[k]; ++j) {
                TEST_ASSERT_EQUAL_UINT8(k, ptr[k][j]); /* no block overlaps another */
            }
            TEST_ASSERT_EQUAL(NX_OK, nx_heap_free(&h, ptr[k]));
            ptr[k] = NULL;
        } else {
            len[k] = (size_t)(rand() % 300) + 1u;
            ptr[k] = nx_heap_alloc(&h, len[k]);
            if (ptr[k] != NULL) {
                memset(ptr[k], k, len[k]);
            }
        }
    }
    for (int k = 0; k < 32; ++k) {
        if (ptr[k] != NULL) {
            TEST_ASSERT_EQUAL(NX_OK, nx_heap_free(&h, ptr[k]));
        }
    }
    nx_heap_stats(&h, &s);
    TEST_ASSERT_EQUAL(s0.free_bytes, s.largest_free_block);
    TEST_ASSERT_EQUAL_UINT32(1, s.free_blocks);
}

int main(void)
{
    ISOLATED(pool_hands_out_every_block_once);
    ISOLATED(heap_coalesces_and_rejects_bad_frees);
    ISOLATED(heap_survives_random_pressure);
    return isolated_failures;
}
