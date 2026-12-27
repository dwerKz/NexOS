/*
 * Periodic ECU-style tasks with rate-monotonic priorities. Readings are shared
 * through mutex-guarded memory and reported over a queue that stands in for CAN.
 */
#include "app.h"
#include "nexos/nx_ipc.h"
#include "nexos/nx_sync.h"

#define RUN_TICKS 400u

typedef struct {
    uint32_t rpm, gear, wheel_speed;
} vehicle_t;

typedef struct {
    const char *name;
    nx_priority_t priority;
    nx_tick_t period;
    uint32_t cost; /* ticks of CPU per job; 0 = negligible */
    volatile uint32_t jobs;
    nx_task_t *task;
    uint32_t stack[256];
} ecu_t;

enum { ABS, ENGINE, TRANSMISSION, CAN, DIAG, COUNT };
static ecu_t ecu[COUNT] = {
    {.name = "abs", .priority = 9, .period = 5, .cost = 1},
    {.name = "engine", .priority = 8, .period = 10, .cost = 2},
    {.name = "transmission", .priority = 7, .period = 20, .cost = 3},
    {.name = "can", .priority = 6, .period = 40, .cost = 4},
    {.name = "diagnostics", .priority = 3, .period = 100, .cost = 5},
};

static vehicle_t vehicle;
static nx_shm_t shared;
static nx_queue_t can_bus;
static uint32_t can_store[32];
static volatile uint32_t frames_sent, frames_received, send_errors;

static void publish(size_t offset, uint32_t value)
{
    (void)nx_shm_write(&shared, offset, &value, sizeof(value), 5);
}

static void control(void *arg)
{
    ecu_t *self = arg;
    for (;;) {
        work(self->cost);
        const uint32_t n = ++self->jobs;
        if (self == &ecu[ENGINE]) {
            publish(offsetof(vehicle_t, rpm), 900u + (n * 37u) % 5000u);
        } else if (self == &ecu[TRANSMISSION]) {
            publish(offsetof(vehicle_t, gear), 1u + n % 6u);
        } else {
            publish(offsetof(vehicle_t, wheel_speed), 40u + n % 80u);
        }
        const uint32_t frame = (uint32_t)(self - ecu) << 24 | n;
        if (nx_queue_send(&can_bus, &frame, NX_NO_WAIT) == NX_OK) {
            frames_sent++;
        } else {
            send_errors++;
        }
        (void)nx_task_wait_next_period();
    }
}

static void can_task(void *arg)
{
    ecu_t *self = arg;
    for (;;) {
        uint32_t frame;
        work(self->cost);
        while (nx_queue_receive(&can_bus, &frame, NX_NO_WAIT) == NX_OK) {
            frames_received++;
        }
        self->jobs++;
        (void)nx_task_wait_next_period();
    }
}

static void diagnostics(void *arg)
{
    ecu_t *self = arg;
    for (;;) {
        vehicle_t snapshot;
        work(self->cost);
        (void)nx_shm_read(&shared, 0, &snapshot, sizeof(snapshot), 5);
        report("rpm=", snapshot.rpm);
        self->jobs++;
        (void)nx_task_wait_next_period();
    }
}

static void supervisor(void *arg)
{
    (void)arg;
    (void)nx_shm_init(&shared, &vehicle, sizeof(vehicle));
    (void)nx_queue_init(&can_bus, can_store, sizeof(uint32_t), 32);
    nx_sched_lock(); /* release all tasks on the same tick */
    for (int i = 0; i < COUNT; ++i) {
        const nx_task_fn_t fn = i == CAN ? can_task : i == DIAG ? diagnostics : control;
        const nx_task_config_t config = {.name = ecu[i].name,
                                         .entry = fn,
                                         .arg = &ecu[i],
                                         .priority = ecu[i].priority,
                                         .stack = ecu[i].stack,
                                         .stack_words = 256,
                                         .period = ecu[i].period};
        failures += nx_task_create(&config, &ecu[i].task) == NX_OK ? 0u : 1u;
    }
    nx_sched_unlock();
    (void)nx_task_delay(RUN_TICKS);

    for (int i = 0; i < COUNT; ++i) {
        const uint32_t expected = RUN_TICKS / ecu[i].period;
        bsp_puts(ecu[i].name);
        report(" jobs=", ecu[i].jobs);
        check(ecu[i].jobs >= expected - 1u && ecu[i].jobs <= expected + 1u, "job count");
        check(nx_task_missed_deadlines(ecu[i].task) == 0u, "no missed deadline");
    }
    report("can_frames=", frames_received);
    check(send_errors == 0u && frames_sent - frames_received <= 14u, "CAN kept up");
    finish();
}

int main(void) { return run_test(supervisor, 10); }
