/* Fixed-block pools (O(1)) and a first-fit heap with coalescing (O(n)). */
#ifndef NEXOS_NX_MEM_H
#define NEXOS_NX_MEM_H

#include "nexos/nx_status.h"
#include "nexos/nx_types.h"
#include "nx_config.h"

typedef struct {
    uint8_t *base;
    void *free_list;
    size_t block_size;
    uint32_t count, free_count;
    uint32_t used[(NX_CONFIG_POOL_MAX_BLOCKS + 31u) / 32u];
} nx_pool_t;

/* buffer: 8-byte aligned, block_size * count bytes; block_size a multiple of 8. */
nx_status_t nx_pool_init(nx_pool_t *pool, void *buffer, size_t block_size, uint32_t count);
/* Never blocks; usable from kernel-aware ISRs. */
nx_status_t nx_pool_alloc(nx_pool_t *pool, void **block);
nx_status_t nx_pool_free(nx_pool_t *pool, void *block);

typedef struct nx_heap_block {
    size_t size; /* including this header */
    struct nx_heap_block *next;
} nx_heap_block_t;

typedef struct {
    uint8_t *start, *end;
    nx_heap_block_t *free_list; /* sorted by address */
    size_t free_bytes, min_free_bytes;
    uint32_t failed_allocations;
} nx_heap_t;

typedef struct {
    size_t free_bytes, min_free_bytes, largest_free_block;
    uint32_t free_blocks, failed_allocations;
} nx_heap_stats_t;

/* Thread context only: the heap is guarded by the scheduler lock. */
nx_status_t nx_heap_init(nx_heap_t *heap, void *buffer, size_t size);
void *nx_heap_alloc(nx_heap_t *heap, size_t size); /* 8-byte aligned, or NULL */
nx_status_t nx_heap_free(nx_heap_t *heap, void *ptr);
void nx_heap_stats(const nx_heap_t *heap, nx_heap_stats_t *out);

#endif
