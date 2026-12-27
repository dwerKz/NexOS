# Timing services

SysTick drives a 32-bit tick at `NX_CONFIG_TICK_HZ` (1 kHz); `nx_time_ticks64` never wraps in practice.
There is no wall clock. Comparisons are wrap-safe (tested by starting the counter near its maximum).

| Need | Use |
|---|---|
| relative sleep | `nx_task_delay` |
| fixed-rate loop without drift | `nx_task_delay_until` |
| periodic job with deadline and miss counter | `period` in the task config + `nx_task_wait_next_period` |
| callback later or repeatedly | `nx_timer_start` (runs in the service task, must not block) |
| bounded wait | the `timeout` argument of every blocking call |

A delay of `n` ticks ends on the `n`th tick after the call, so the real time is between `n-1` and `n`
tick periods, plus scheduling latency. Tests check tick counts, not wall time.

A late service task skips missed timer periods (counted in `overruns`) and keeps the original phase.
Deadline misses are detected when a job finishes, so a job that never finishes is not reported.
`nx_time_ms_to_ticks` rounds up.
