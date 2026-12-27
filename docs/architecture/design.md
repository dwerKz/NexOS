# Architecture

```mermaid
flowchart TB
  APP[applications] --> API[kernel/include]
  API --> CORE[core: kernel, tasks, scheduler]
  API --> SYNC[synchronization]
  API --> IPC[ipc]
  API --> MEM[memory]
  API --> TIM[timers]
  API --> DIAG[diagnostics]
  CORE --> PORT{{nx_port.h}}
  SYNC --> CORE
  IPC --> CORE
  TIM --> CORE
  PORT --> ARM[portable/arm/cortex_m4]
  PORT --> HOST[portable/host/test_backend]
```

The kernel includes no device headers. The BSP (console) is separate from the CPU port.

## Task lifecycle

```mermaid
stateDiagram-v2
  [*] --> CREATED: create before start
  [*] --> READY: create while running
  CREATED --> READY: kernel start
  READY --> RUNNING: selected
  RUNNING --> READY: preempted or yield
  RUNNING --> BLOCKED: wait or delay
  BLOCKED --> READY: signalled or timeout
  READY --> SUSPENDED: suspend
  RUNNING --> SUSPENDED: suspend self
  BLOCKED --> SUSPENDED: suspend (wait returns NX_ERR_ABORTED)
  SUSPENDED --> READY: resume
  RUNNING --> TERMINATED: delete or return
  READY --> TERMINATED: delete
```

## Conventions

- Priority `1..31`, higher is more urgent; 0 is the idle task, 31 also hosts the service task.
- Ticks are 32-bit and compared wrap-safely; the longest finite timeout is 2^31-1.
- Callers own stacks, buffers and sync objects for as long as they are in use. TCBs are a static table.
- A task handle is invalid after deletion; its slot is reused.
- Blocking calls return `NX_ERR_STATE` inside a critical section, under `nx_sched_lock`, in the idle
  task or in a timer callback. Thread functions return `NX_ERR_ISR` from interrupts.

## Scheduler

```mermaid
flowchart LR
  EV[tick, wake, priority change] --> Q{top ready task != current?}
  Q -- no --> K[keep running]
  Q -- yes --> P[pend PendSV]
  P --> S[nx_sched_select]
  S --> B[highest bit of ready bitmap] --> H[head of that list]
```

| Operation | Cost |
|---|---|
| pick next, make ready, remove | O(1) |
| make ready at the EDF level (16) | O(n), sorted by absolute deadline |
| start a delay or timer | O(n), sorted list |
| tick with nothing expiring | O(1) |
| block on an object | O(n), waiters sorted by priority |
| event set | O(waiters) |
| priority inheritance | O(chain length x held mutexes) |

Equal priorities are time sliced every tick. EDF tasks are not sliced. **EDF is experimental:** there
is no admission control, so it gives no real-time guarantee. A task boosted into the EDF level by
inheritance is ordered by its own, possibly stale, deadline.
