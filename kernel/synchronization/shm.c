#include "nexos/nx_sync.h"

#include <string.h>

nx_status_t nx_shm_init(nx_shm_t *shm, void *data, size_t size)
{
    if (shm == NULL || data == NULL || size == 0u) {
        return NX_ERR_PARAM;
    }
    shm->data = data;
    shm->size = size;
    return nx_mutex_init(&shm->lock, 0u);
}

static nx_status_t copy(nx_shm_t *shm, void *dst, const void *src, size_t len, nx_tick_t timeout)
{
    const nx_status_t status = nx_mutex_lock(&shm->lock, timeout);
    if (status != NX_OK) {
        return status;
    }
    memcpy(dst, src, len);
    return nx_mutex_unlock(&shm->lock);
}

static bool in_range(const nx_shm_t *shm, size_t offset, size_t len)
{
    return offset <= shm->size && len <= shm->size - offset;
}

nx_status_t nx_shm_write(nx_shm_t *shm, size_t offset, const void *src, size_t len,
                         nx_tick_t timeout)
{
    if (shm == NULL || src == NULL || !in_range(shm, offset, len)) {
        return NX_ERR_PARAM;
    }
    return copy(shm, shm->data + offset, src, len, timeout);
}

nx_status_t nx_shm_read(nx_shm_t *shm, size_t offset, void *dst, size_t len, nx_tick_t timeout)
{
    if (shm == NULL || dst == NULL || !in_range(shm, offset, len)) {
        return NX_ERR_PARAM;
    }
    return copy(shm, dst, shm->data + offset, len, timeout);
}
