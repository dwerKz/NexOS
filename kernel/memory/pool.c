#include "nexos/nx_mem.h"
#include "nexos/nx_port.h"

nx_status_t nx_pool_init(nx_pool_t *pool, void *buffer, size_t block_size, uint32_t count)
{
    if (pool == NULL || buffer == NULL || (uintptr_t)buffer % 8u != 0u || block_size < 8u ||
        block_size % 8u != 0u || count == 0u || count > NX_CONFIG_POOL_MAX_BLOCKS) {
        return NX_ERR_PARAM;
    }
    *pool =
        (nx_pool_t){.base = buffer, .block_size = block_size, .count = count, .free_count = count};
    for (uint32_t i = count; i-- > 0u;) {
        void *block = pool->base + (size_t)i * block_size;
        *(void **)block = pool->free_list;
        pool->free_list = block;
    }
    return NX_OK;
}

static bool may_call(void) { return !nx_port_in_isr() || nx_port_isr_may_call_kernel(); }

nx_status_t nx_pool_alloc(nx_pool_t *pool, void **block)
{
    if (pool == NULL || block == NULL) {
        return NX_ERR_PARAM;
    }
    if (!may_call()) {
        return NX_ERR_ISR;
    }
    const nx_irq_state_t irq = nx_port_irq_save();
    nx_status_t status = NX_ERR_NOMEM;
    if (pool->free_list != NULL) {
        uint8_t *p = pool->free_list;
        pool->free_list = *(void **)(void *)p;
        const uint32_t i = (uint32_t)((size_t)(p - pool->base) / pool->block_size);
        pool->used[i / 32u] |= 1u << (i % 32u);
        pool->free_count--;
        *block = p;
        status = NX_OK;
    }
    nx_port_irq_restore(irq);
    return status;
}

nx_status_t nx_pool_free(nx_pool_t *pool, void *block)
{
    if (pool == NULL || block == NULL) {
        return NX_ERR_PARAM;
    }
    if (!may_call()) {
        return NX_ERR_ISR;
    }
    const uintptr_t offset = (uintptr_t)block - (uintptr_t)pool->base;
    if (offset >= (uintptr_t)pool->count * pool->block_size || offset % pool->block_size != 0u) {
        return NX_ERR_PARAM;
    }
    const uint32_t i = (uint32_t)(offset / pool->block_size);
    const nx_irq_state_t irq = nx_port_irq_save();
    nx_status_t status = NX_ERR_PARAM; /* not currently allocated */
    if ((pool->used[i / 32u] & (1u << (i % 32u))) != 0u) {
        pool->used[i / 32u] &= ~(1u << (i % 32u));
        *(void **)block = pool->free_list;
        pool->free_list = block;
        pool->free_count++;
        status = NX_OK;
    }
    nx_port_irq_restore(irq);
    return status;
}
