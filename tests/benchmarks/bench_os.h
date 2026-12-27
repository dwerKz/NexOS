/* The few operations the benchmark needs, mapped onto each kernel. */
#ifndef BENCH_OS_H
#define BENCH_OS_H

#include <stdint.h>

#ifdef BENCH_FREERTOS
#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"
#include "task.h"

typedef struct {
    StaticSemaphore_t mem;
    SemaphoreHandle_t h;
} os_sem_t;
typedef struct {
    StaticSemaphore_t mem;
    SemaphoreHandle_t h;
} os_mutex_t;
typedef struct {
    StaticQueue_t mem;
    QueueHandle_t h;
    uint8_t data[8 * 16];
} os_queue_t;

static inline void os_init(void) {}
static inline void os_start(void) { vTaskStartScheduler(); }
static inline void os_spawn(void (*fn)(void *), unsigned prio, uint32_t *stack, unsigned words)
{
    static StaticTask_t tcb[12];
    static unsigned used;
    (void)xTaskCreateStatic(fn, "b", words, 0, prio, (StackType_t *)stack, &tcb[used++]);
}
static inline uint32_t os_ticks(void) { return xTaskGetTickCount(); }
static inline void os_yield(void) { taskYIELD(); }
static inline void os_sleep_forever(void) { vTaskSuspend(0); }
static inline void os_sem_init(os_sem_t *s)
{
    s->h = xSemaphoreCreateCountingStatic(1000, 0, &s->mem);
}
static inline void os_sem_take(os_sem_t *s) { (void)xSemaphoreTake(s->h, portMAX_DELAY); }
static inline void os_sem_give(os_sem_t *s) { (void)xSemaphoreGive(s->h); }
static inline void os_sem_give_isr(os_sem_t *s)
{
    BaseType_t woken = pdFALSE;
    (void)xSemaphoreGiveFromISR(s->h, &woken);
    portYIELD_FROM_ISR(woken);
}
static inline void os_mutex_init(os_mutex_t *m) { m->h = xSemaphoreCreateMutexStatic(&m->mem); }
static inline void os_mutex_lock(os_mutex_t *m) { (void)xSemaphoreTake(m->h, portMAX_DELAY); }
static inline void os_mutex_unlock(os_mutex_t *m) { (void)xSemaphoreGive(m->h); }
static inline void os_queue_init(os_queue_t *q)
{
    q->h = xQueueCreateStatic(8, 16, q->data, &q->mem);
}
static inline void os_queue_send(os_queue_t *q, const void *item)
{
    (void)xQueueSend(q->h, item, portMAX_DELAY);
}
static inline void os_queue_receive(os_queue_t *q, void *item)
{
    (void)xQueueReceive(q->h, item, portMAX_DELAY);
}
static inline void os_heap_init(void) {}
static inline void *os_alloc(unsigned n) { return pvPortMalloc(n); }
static inline void os_free(void *p) { vPortFree(p); }
#define OS_TCB_BYTES ((uint32_t)sizeof(StaticTask_t))

#else
#include "nexos/nx_ipc.h"
#include "nexos/nx_kernel.h"
#include "nexos/nx_mem.h"
#include "nexos/nx_sync.h"
#include "nexos/nx_diag.h"

typedef struct {
    nx_sem_t s;
} os_sem_t;
typedef struct {
    nx_mutex_t m;
} os_mutex_t;
typedef struct {
    nx_queue_t q;
    uint8_t data[8 * 16];
} os_queue_t;

static inline void os_init(void) { (void)nx_kernel_init(); }
static inline void os_start(void) { (void)nx_kernel_start(); }
static inline void os_spawn(void (*fn)(void *), unsigned prio, uint32_t *stack, unsigned words)
{
    const nx_task_config_t c = {
        .entry = fn, .priority = (nx_priority_t)prio, .stack = stack, .stack_words = words};
    (void)nx_task_create(&c, 0);
}
static inline uint32_t os_ticks(void) { return nx_time_ticks(); }
static inline void os_yield(void) { nx_task_yield(); }
static inline void os_sleep_forever(void) { (void)nx_task_suspend(0); }
static inline void os_sem_init(os_sem_t *s) { (void)nx_sem_init(&s->s, 0, 1000); }
static inline void os_sem_take(os_sem_t *s) { (void)nx_sem_take(&s->s, NX_WAIT_FOREVER); }
static inline void os_sem_give(os_sem_t *s) { (void)nx_sem_give(&s->s); }
static inline void os_sem_give_isr(os_sem_t *s) { (void)nx_sem_give_from_isr(&s->s); }
static inline void os_mutex_init(os_mutex_t *m) { (void)nx_mutex_init(&m->m, 0); }
static inline void os_mutex_lock(os_mutex_t *m) { (void)nx_mutex_lock(&m->m, NX_WAIT_FOREVER); }
static inline void os_mutex_unlock(os_mutex_t *m) { (void)nx_mutex_unlock(&m->m); }
static inline void os_queue_init(os_queue_t *q) { (void)nx_queue_init(&q->q, q->data, 16, 8); }
static inline void os_queue_send(os_queue_t *q, const void *item)
{
    (void)nx_queue_send(&q->q, item, NX_WAIT_FOREVER);
}
static inline void os_queue_receive(os_queue_t *q, void *item)
{
    (void)nx_queue_receive(&q->q, item, NX_WAIT_FOREVER);
}
static nx_heap_t bench_heap;
static _Alignas(8) uint8_t bench_arena[8192];
static inline void os_heap_init(void)
{
    (void)nx_heap_init(&bench_heap, bench_arena, sizeof(bench_arena));
}
static inline void *os_alloc(unsigned n) { return nx_heap_alloc(&bench_heap, n); }
static inline void os_free(void *p) { (void)nx_heap_free(&bench_heap, p); }
#define OS_TCB_BYTES (bench_tcb_bytes())
static inline uint32_t bench_tcb_bytes(void)
{
    nx_system_info_t info;
    nx_diag_system(&info);
    return (uint32_t)(info.tcb_bytes / NX_CONFIG_MAX_TASKS);
}
#endif

#endif
