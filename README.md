# NexOS

A preemptive real-time kernel for ARM Cortex-M4, written from scratch in C11 and Thumb assembly.

**v1.0.0, verified on QEMU and Renode only. Not yet run on physical hardware.**

## Features

- Preemptive priority scheduler with round robin; experimental EDF and deadline-miss counting
- Cortex-M4F context switching (PendSV, PSP/MSP, lazy FPU)
- Mutexes with transitive priority inheritance, semaphores, event flags
- Queues, mailboxes, task notifications, guarded shared memory
- Fixed pools and a coalescing heap; MPU stack guard and high-water marks
- Software timers, deferred interrupt work, delays
- CPU usage, trace, deadlock reports, fault register capture

## Screenshots

Rendered from real QEMU console output by `tools/scripts/screenshots.py`.

Priority inversion, without and with priority inheritance:

![Priority inversion timeline](docs/images/priority_inversion.svg)

Industrial monitoring demo:

![Industrial demo output](docs/images/industrial_demo.svg)

Context switching and interrupt tests:

![Context switch test output](docs/images/context.svg)

## Run a demo

No board needed. After building the `arm` preset:

```sh
python3 tools/scripts/run_emulator.py qemu build/arm/automotive_demo.elf
```

Other demos: `industrial_demo`, `priority_inversion`, `data_pipeline`.

## Build and test (Ubuntu 24.04)

```sh
sudo apt install gcc-arm-none-eabi libnewlib-arm-none-eabi cmake ninja-build qemu-system-arm \
                 cppcheck clang-tidy clang-format python3-pytest
```

Renode 1.17.1: unpack the Linux portable archive from https://github.com/renode/renode/releases
into `/opt/renode` (or put `renode` on `PATH`).

```sh
cmake --preset host && cmake --build --preset host && ctest --preset host   # logic, with ASan/UBSan
cmake --preset arm  && cmake --build --preset arm  && ctest --preset arm    # QEMU and Renode
tools/scripts/check.sh                                                      # all of it plus analysis
```

Host tests check portable logic only. They say nothing about ARM behaviour.

## Documentation

- [Architecture, task lifecycle, scheduler](docs/architecture/design.md)
- [Context switching and the exception model](docs/architecture/context-switching.md)
- [Interrupts](docs/architecture/interrupts.md), [memory](docs/architecture/memory.md),
  [synchronization and IPC](docs/architecture/synchronization.md)
- [Timing services](docs/architecture/timing.md)
- [Testing](docs/testing.md), [emulator limits](docs/architecture/emulators.md)
- [Benchmarks](docs/benchmarks/report.md) and [methodology](docs/benchmarks/methodology.md)
- [Hardware migration](docs/hardware-migration.md)

Public headers: `kernel/include/nexos/`.

## Benchmarks

`tools/benchmark/fetch_freertos.sh`, build the arm preset, then `python3 tools/benchmark/run_benchmarks.py`.

![QEMU instruction counts](docs/benchmarks/qemu.svg)

FreeRTOS switches tasks in fewer instructions than NexOS (64 against 176 minimal, 385 with all checks).

## Limitations

- No physical hardware validation; no hard real-time claim.
- Single core, privileged tasks only, no memory isolation between tasks.
- Host tests do not cover ARM behaviour.
- The CI workflow has not yet run on GitHub.
- Not implemented: a registry of live synchronization objects and a public high-resolution timer API.
- Not benchmarked: mailbox, notification, shared memory, scheduler selection on its own, and stack or
  CPU overhead against FreeRTOS.

## Roadmap

Hardware bring-up, lower context-switch cost, unprivileged tasks with per-task MPU regions.

## Third party

[Unity 2.6.1](https://github.com/ThrowTheSwitch/Unity) test framework (MIT) in `third_party/unity`.

## License

[MIT](LICENSE) © 2026 Denis Zimbru
