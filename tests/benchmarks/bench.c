/*
 * One workload for both kernels. Results are SysTick counts per operation;
 * tools/benchmark converts them with the calibration line into instructions.
 */
#include "bench_os.h"
#include "bsp.h"
#include "nx_config.h"

#define N 1000u
#define RELOAD (NX_CONFIG_CPU_HZ / NX_CONFIG_TICK_HZ)
#define REG32(a) (*(volatile uint32_t *)(a))
#define SYST_CVR REG32(0xE000E018u)

static uint32_t stacks[8][256];
static os_sem_t wake_sem, isr_sem, plain_sem;
static os_mutex_t mutex;
static os_queue_t queue, wake_queue;
static volatile uint32_t woken_at, stop_partner;

static uint32_t now(void)
{
    uint32_t tick, value;
    do {
        tick = os_ticks();
        value = SYST_CVR;
    } while (tick != os_ticks());
    return tick * RELOAD + (value == 0u ? 0u : RELOAD - value);
}

static void emit(const char *name, uint32_t value)
{
    char text[11];
    int i = 10;
    text[i] = '\0';
    do {
        text[--i] = (char)('0' + value % 10u);
        value /= 10u;
    } while (value != 0u);
    bsp_puts("BENCH ");
    bsp_puts(name);
    bsp_puts(" ");
    bsp_puts(&text[i]);
    bsp_puts("\n");
}

void EXTI0_IRQHandler(void) { os_sem_give_isr(&isr_sem); }

static void partner(void *arg)
{
    (void)arg;
    while (stop_partner == 0u) {
        os_yield();
    }
    os_sleep_forever();
}

static void sem_waiter(void *arg)
{
    (void)arg;
    for (;;) {
        os_sem_take(&wake_sem);
        woken_at = now();
    }
}

static void isr_waiter(void *arg)
{
    (void)arg;
    for (;;) {
        os_sem_take(&isr_sem);
        woken_at = now();
    }
}

static void queue_waiter(void *arg)
{
    (void)arg;
    uint32_t item[4];
    for (;;) {
        os_queue_receive(&wake_queue, item);
        woken_at = now();
    }
}

#define LOOP(name, ops_per_iteration, ...)                                                         \
    do {                                                                                           \
        const uint32_t start_ = now();                                                             \
        for (uint32_t i = 0; i < N; ++i) {                                                         \
            __VA_ARGS__;                                                                           \
        }                                                                                          \
        emit(name, (now() - start_) / (N * (ops_per_iteration)));                                  \
    } while (0)

#define LATENCY(name, ...)                                                                         \
    do {                                                                                           \
        uint32_t total_ = 0;                                                                       \
        for (uint32_t i = 0; i < N; ++i) {                                                         \
            const uint32_t before_ = now();                                                        \
            __VA_ARGS__;                                                                           \
            total_ += woken_at - before_;                                                          \
        }                                                                                          \
        emit(name, total_ / N);                                                                    \
    } while (0)

static void driver(void *arg)
{
    (void)arg;
    /* Calibration: 100000 iterations of two instructions. */
    uint32_t n = 100000u;
    const uint32_t cal = now();
    __asm volatile("1: subs %0, #1\n bne 1b" : "+r"(n));
    emit("calibration_200000_instructions", now() - cal);

    os_spawn(partner, 3, stacks[1], 256);
    LOOP("yield_switch", 2u, os_yield());
    stop_partner = 1u;
    os_yield();

    os_sem_init(&plain_sem);
    LOOP("sem_give_take", 1u, os_sem_give(&plain_sem); os_sem_take(&plain_sem));
    os_mutex_init(&mutex);
    LOOP("mutex_lock_unlock", 1u, os_mutex_lock(&mutex); os_mutex_unlock(&mutex));
    os_queue_init(&queue);
    uint32_t item[4] = {1, 2, 3, 4};
    LOOP("queue_send_receive_16B", 1u, os_queue_send(&queue, item); os_queue_receive(&queue, item));
    os_heap_init();
    LOOP("heap_alloc_free_64B", 1u, os_free(os_alloc(64)));

    os_sem_init(&wake_sem);
    os_spawn(sem_waiter, 5, stacks[2], 256);
    LATENCY("sem_give_to_task", os_sem_give(&wake_sem));
    os_queue_init(&wake_queue);
    os_spawn(queue_waiter, 5, stacks[3], 256);
    LATENCY("queue_send_to_task", os_queue_send(&wake_queue, item));
    os_sem_init(&isr_sem);
    os_spawn(isr_waiter, 5, stacks[4], 256);
    REG32(0xE000E400u + 4u) = (REG32(0xE000E400u + 4u) & ~0x00FF0000u) | 0x00600000u; /* IRQ6 */
    REG32(0xE000E100u) = 1u << 6;
    LATENCY("irq_to_task", REG32(0xE000E200u) = 1u << 6; __asm volatile("dsb\n isb"));

    emit("tcb_bytes", OS_TCB_BYTES);
    bsp_puts("BENCH: DONE\n");
    for (;;) {
        os_sleep_forever();
    }
}

int main(void)
{
    bsp_console_init();
    os_init();
    os_spawn(driver, 3, stacks[0], 256);
    os_start();
    return 1;
}
