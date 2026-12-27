#include "nx_internal.h"

#include "nexos/nx_ipc.h"

_Static_assert(NX_CONFIG_MAX_PRIORITIES >= 2u && NX_CONFIG_MAX_PRIORITIES <= 32u,
               "priorities must fit the 32-bit ready bitmap");
_Static_assert(NX_CONFIG_MAX_TASKS >= 3u, "idle, service and one application task");
_Static_assert(NX_CONFIG_TICK_HZ > 0u, "tick rate must be non-zero");
_Static_assert(NX_CONFIG_PRIO_BITS >= 1 && NX_CONFIG_PRIO_BITS <= 8, "NVIC has 1..8 bits");
_Static_assert(NX_CONFIG_MAX_SYSCALL_PRIORITY != 0, "BASEPRI 0 would mask nothing");
_Static_assert(NX_CONFIG_MAX_SYSCALL_PRIORITY < (0xFF & (0xFF << (8 - NX_CONFIG_PRIO_BITS))),
               "syscall priority must be above PendSV");
_Static_assert((NX_CONFIG_MAX_SYSCALL_PRIORITY & (0xFF >> NX_CONFIG_PRIO_BITS)) == 0,
               "syscall priority uses unimplemented bits");

static nx_kernel_state_t kernel_state = NX_KERNEL_UNINIT;
nx_task_t *nx_idle_task, *nx_service_task;

static uint32_t idle_stack[NX_CONFIG_MIN_STACK_WORDS + 32u];
static uint32_t service_stack[NX_CONFIG_SERVICE_STACK_WORDS];

static void idle_entry(void *arg)
{
    (void)arg;
    for (;;) {
        nx_port_idle();
    }
}

static void service_entry(void *arg)
{
    (void)arg;
    for (;;) {
        uint32_t bits = 0u;
        (void)nx_notify_wait(NX_WAIT_FOREVER, &bits);
        nx_service_run();
    }
}

static nx_status_t create_system_tasks(void)
{
    nx_task_config_t config = {.name = "idle",
                               .entry = idle_entry,
                               .priority = 1u,
                               .stack = idle_stack,
                               .stack_words = sizeof(idle_stack) / sizeof(idle_stack[0])};
    nx_status_t status = nx_task_create(&config, &nx_idle_task);
    if (status != NX_OK) {
        return status;
    }
    /* Only the idle task may sit at priority 0. */
    nx_task_apply_priority(nx_idle_task, 0u);
    nx_idle_task->base_priority = 0u;
    nx_idle_task->system = true;

    config = (nx_task_config_t){.name = "service",
                                .entry = service_entry,
                                .priority = NX_CONFIG_SERVICE_PRIORITY,
                                .stack = service_stack,
                                .stack_words = NX_CONFIG_SERVICE_STACK_WORDS};
    status = nx_task_create(&config, &nx_service_task);
    if (status == NX_OK) {
        nx_service_task->system = true;
    }
    return status;
}

nx_status_t nx_kernel_init(void)
{
    if (nx_port_in_isr()) {
        return NX_ERR_ISR;
    }

    const nx_irq_state_t irq = nx_port_irq_save();
    nx_status_t status = NX_ERR_STATE;
    if (kernel_state == NX_KERNEL_UNINIT) {
        status = nx_port_init();
        if (status == NX_OK) {
            nx_sched_reset();
            nx_timer_reset();
            kernel_state = NX_KERNEL_READY;
            status = create_system_tasks();
        }
    }
    nx_port_irq_restore(irq);
    return status;
}

nx_status_t nx_kernel_start(void)
{
    if (nx_port_in_isr()) {
        return NX_ERR_ISR;
    }
    if (kernel_state != NX_KERNEL_READY) {
        return NX_ERR_STATE;
    }
    (void)nx_port_irq_save();
    for (unsigned i = 0; i < NX_CONFIG_MAX_TASKS; ++i) {
        if (nx_tasks[i].used && nx_tasks[i].state == NX_TASK_CREATED) {
            nx_tasks[i].state = NX_TASK_READY;
        }
    }
    kernel_state = NX_KERNEL_RUNNING;
    nx_sched_begin();
    nx_sched_select();
    nx_port_start(); /* unmasks; returns only on the host port */
    nx_port_irq_restore(0u);
    return NX_OK;
}

nx_kernel_state_t nx_kernel_state(void) { return kernel_state; }
