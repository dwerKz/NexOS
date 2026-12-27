# Emulator capabilities and limits

Measured with `tools/emulator_probe/probe.c` (QEMU 8.2.2 `netduinoplus2`, Renode 1.17.1 with `tools/renode/nexos_stm32f4.repl`).
One ELF, linked for the STM32F446RE memory map, runs on both.

| Feature | QEMU | Renode | Real STM32F446RE (datasheet, not measured) |
|---|---|---|---|
| Core (CPUID) | 0x410FC240 (Cortex-M4) | 0x410FC240 | Cortex-M4 |
| Interrupt priority bits | **8** | 4 | 4 |
| PendSV, SysTick, FPU arithmetic | work | work | yes |
| DWT `CYCCNT` | **reads 0** | counts (added in our .repl) | yes |
| MPU_TYPE | 8 regions reported | 8 regions reported | 8 regions |
| SysTick input clock | 168 MHz | 72 MHz | 16 MHz after reset, up to 180 MHz |

Consequences:

- Use only the upper 4 bits of a priority value. QEMU would accept mistakes that hardware ignores.
- The boards model an F405/F4, not an F446. Code must stay within the shared peripherals.
- **Neither emulator is cycle accurate.** Renode's `CYCCNT` is derived from virtual time. Emulator results
  can prove behaviour and compare instruction counts, not latency in real microseconds.
- MPU region enforcement works on both (`tests/architecture/fault.c`).
- `SysTick VAL` is UNKNOWN before configuration (QEMU reads 0, Renode reads more than the reload
  value), so `nx_port_cycles` returns 0 until the timer is enabled.
- QEMU runs with `-icount shift=3` so runs are deterministic.
- SysTick reload must come from configuration (`NX_CONFIG_CPU_HZ`), per platform.
- The console driver enables only USART2 TE/UE. Real hardware also needs clocks, pin mux and baud rate.
