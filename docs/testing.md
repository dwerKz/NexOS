# Testing

| Level | Where | Proves | Does not prove |
|---|---|---|---|
| Host unit | `tests/unit` (ASan, UBSan) | kernel decisions | anything about ARM |
| Architecture | `tests/architecture` | context, interrupts on emulated Cortex-M4 | behaviour on silicon |
| Integration, apps, stress | same, `applications`, `tests/stress` | services end to end | hard real-time |
| Tools | `tests/tools` (pytest) | parsers and reports | |

The host port only records a switch request and changes the current task, so host tests read a blocked
task's result from its TCB. Each host test runs in a forked process to start from a fresh kernel.

Run everything: `tools/scripts/check.sh`. One firmware image:
`python3 tools/scripts/run_emulator.py qemu build/arm/context.elf`.
