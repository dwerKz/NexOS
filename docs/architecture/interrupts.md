# Interrupts and critical sections

```mermaid
flowchart LR
  IRQ[device IRQ] --> PRI{priority value}
  PRI -- "0x00-0x40" --> U[never masked; no kernel calls]
  PRI -- "0x50-0xF0" --> K[may call *_from_isr]
  K --> W[wake a task] --> PSV[PendSV pended] --> SW[switch on exception return]
  K --> D[nx_defer_from_isr] --> SVC[service task runs the work]
```

`nx_port_irq_save` raises BASEPRI to 0x50 with `basepri_max`, so it never weakens a stricter mask, and
`nx_port_irq_restore` writes the old value back. Nesting is therefore safe.

**Callable from ISRs at 0x50 or lower urgency:** `nx_sem_give_from_isr`, `nx_event_set_from_isr`,
`nx_notify_give_from_isr`, `nx_queue_send_from_isr`, `nx_queue_receive_from_isr`, `nx_defer_from_isr`,
`nx_timer_start`, `nx_timer_stop`, `nx_pool_alloc`, `nx_pool_free`. A more urgent ISR gets `NX_ERR_ISR`.

NVIC control: `portable/arm/cortex_m4/nx_irq.h`. PendSV and SysTick run at 0xF0, SVC at 0.
