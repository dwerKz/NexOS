# Moving to a Nucleo-F446RE

Nothing here has been run on hardware.

1. Build with `cmake --preset arm -DNX_CPU_HZ=16000000` (reset clock), or configure the PLL first.
2. Console: enable GPIOA and USART2 clocks, set PA2 to AF7, program BRR, in `bsp/stm32f446re/uart.c`.
3. Flash with OpenOCD: `openocd -f board/st_nucleo_f4.cfg -c "program build/arm/context.elf verify reset exit"`.
4. Run `context`, `services`, `fault_stack`, `fault_udf`, then the apps and `stress`.
5. Benchmark with DWT `CYCCNT`; `run_benchmarks.py` assumes an emulator and needs a serial runner.
6. Check interrupt priorities: hardware has 4 bits (QEMU accepted 8).
7. Watch for `wfi` in the idle task disturbing the debugger.
