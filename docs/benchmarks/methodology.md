# Benchmark methodology

`tests/benchmarks/bench.c` is one workload compiled against NexOS and FreeRTOS 11.1.0, with the same
compiler, `-Os`, clock, tick rate, priority count, interrupt mask and emulator. Each value is the mean
of 1000 operations read from SysTick and converted to instructions with a loop of known length.

- `NexOS`: stack check, MPU guard, runtime statistics and trace enabled.
- `NexOS minimal`: all four disabled, the closest match to the FreeRTOS configuration
  (no stack check, no run-time stats).

Limits: emulators ignore pipeline, flash wait states and bus timing, so these are **instruction counts,
not latency**. The loop overhead is included. FreeRTOS was not tuned beyond its config file, and
NexOS was not optimised. Scheduler selection time is not measured on its own.
Image sizes include the benchmark itself and only the kernel code it pulls in.
