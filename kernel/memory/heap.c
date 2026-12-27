/*
 * First-fit heap over one caller-supplied arena. The free list is kept in
 * address order so neighbours merge on free. Allocation and free are O(free
 * blocks) and run under the scheduler lock, leaving interrupts enabled.
 */
#include "nexos/nx_mem.h"

#include "nexos/nx_kernel.h"
#include "nexos/nx_port.h"

#define ALIGN ((size_t)8u)
#define HEADER ((sizeof(nx_heap_block_t) + ALIGN - 1u) & ~(ALIGN - 1u))
#define ALLOCATED ((nx_heap_block_t *)(uintptr_t)0xA110CA7Eu)

nx_status_t nx_heap_init(nx_heap_t *heap, void *buffer, size_t size)
{
    if (heap == NULL || buffer == NULL || (uintptr_t)buffer % ALIGN != 0u || size < 4u * HEADER) {
        return NX_ERR_PARAM;
    }
    size &= ~(ALIGN - 1u);
    nx_heap_block_t *first = buffer;
    *first = (nx_heap_block_t){.size = size, .next = NULL};
    *heap = (nx_heap_t){.start = buffer,
                        .end = (uint8_t *)buffer + size,
                        .free_list = first,
                        .free_bytes = size,
                        .min_free_bytes = size};
    return NX_OK;
}

void *nx_heap_alloc(nx_heap_t *heap, size_t size)
{
    if (heap == NULL || size == 0u || nx_port_in_isr()) {
        return NULL;
    }
    nx_sched_lock();
    void *result = NULL;
    if (size <= (size_t)(heap->end - heap->start)) { /* also rules out overflow */
        const size_t need = HEADER + ((size + ALIGN - 1u) & ~(ALIGN - 1u));
        for (nx_heap_block_t **link = &heap->free_list; *link != NULL; link = &(*link)->next) {
            nx_heap_block_t *b = *link;
            if (b->size < need) {
                continue;
            }
            if (b->size - need >= HEADER + ALIGN) { /* split off the tail */
                nx_heap_block_t *rest = (nx_heap_block_t *)(void *)((uint8_t *)b + need);
                *rest = (nx_heap_block_t){.size = b->size - need, .next = b->next};
                *link = rest;
                b->size = need;
            } else {
                *link = b->next;
            }
            b->next = ALLOCATED;
            heap->free_bytes -= b->size;
            if (heap->free_bytes < heap->min_free_bytes) {
                heap->min_free_bytes = heap->free_bytes;
            }
            result = (uint8_t *)b + HEADER;
            break;
        }
    }
    if (result == NULL) {
        heap->failed_allocations++;
    }
    nx_sched_unlock();
    return result;
}

static bool touches(const nx_heap_block_t *a, const nx_heap_block_t *b)
{
    return (const uint8_t *)a + a->size == (const uint8_t *)b;
}

nx_status_t nx_heap_free(nx_heap_t *heap, void *ptr)
{
    if (heap == NULL || ptr == NULL) {
        return NX_ERR_PARAM;
    }
    if (nx_port_in_isr()) {
        return NX_ERR_ISR;
    }
    const uintptr_t p = (uintptr_t)ptr;
    if (p < (uintptr_t)heap->start + HEADER || p >= (uintptr_t)heap->end || p % ALIGN != 0u) {
        return NX_ERR_PARAM;
    }
    nx_heap_block_t *b = (nx_heap_block_t *)(void *)((uint8_t *)ptr - HEADER);
    nx_sched_lock();
    nx_status_t status = NX_ERR_PARAM;
    if (b->next == ALLOCATED) {
        heap->free_bytes += b->size;
        nx_heap_block_t *prev = NULL, *next = heap->free_list;
        while (next != NULL && next < b) {
            prev = next;
            next = next->next;
        }
        b->next = next;
        if (next != NULL && touches(b, next)) {
            b->size += next->size;
            b->next = next->next;
        }
        if (prev == NULL) {
            heap->free_list = b;
        } else if (touches(prev, b)) {
            prev->size += b->size;
            prev->next = b->next;
        } else {
            prev->next = b;
        }
        status = NX_OK;
    }
    nx_sched_unlock();
    return status;
}

void nx_heap_stats(const nx_heap_t *heap, nx_heap_stats_t *out)
{
    if (heap == NULL || out == NULL) {
        return;
    }
    nx_sched_lock();
    *out = (nx_heap_stats_t){.free_bytes = heap->free_bytes,
                             .min_free_bytes = heap->min_free_bytes,
                             .failed_allocations = heap->failed_allocations};
    for (const nx_heap_block_t *b = heap->free_list; b != NULL; b = b->next) {
        out->free_blocks++;
        if (b->size > out->largest_free_block) {
            out->largest_free_block = b->size;
        }
    }
    nx_sched_unlock();
}
