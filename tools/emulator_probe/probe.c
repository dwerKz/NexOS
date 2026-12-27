/* Reports which Cortex-M4 features an emulator actually models. */
#include "bsp.h"

#define REG(a) (*(volatile uint32_t *)(a))
static volatile uint32_t systick_count, pendsv_count;

void SysTick_Handler(void) { systick_count++; }
void PendSV_Handler(void) { pendsv_count++; }

static void line(const char *key, uint32_t v)
{
    bsp_puts(key);
    bsp_put_hex(v);
    bsp_puts("\n");
}

int main(void)
{
    bsp_console_init();
    line("CPUID=", REG(0xE000ED00u));
    line("MPU_TYPE=", REG(0xE000ED90u));

    REG(0xE000ED20u) |= 0x00FF0000u; /* PendSV priority: which bits stick? */
    line("PENDSV_PRIO=", (REG(0xE000ED20u) >> 16) & 0xFFu);

    REG(0xE000EDFCu) |= (1u << 24); /* DEMCR.TRCENA */
    REG(0xE0001000u) |= 1u;         /* DWT_CTRL.CYCCNTENA */
    uint32_t c0 = REG(0xE0001004u);
    for (volatile int i = 0; i < 1000; ++i) {
    }
    line("CYCCNT_DELTA=", REG(0xE0001004u) - c0);

    volatile float x = 1.5f;
    x = x * 2.0f;
    line("FPU_1_5x2_x10=", (uint32_t)(x * 10.0f));

    REG(0xE000ED04u) = (1u << 28); /* PENDSVSET */
    __asm volatile("dsb\n isb");
    line("PENDSV_COUNT=", pendsv_count);

    REG(0xE000E014u) = 16000u - 1u;
    REG(0xE000E018u) = 0u;
    REG(0xE000E010u) = 7u;
    for (volatile int i = 0; i < 2000000 && systick_count < 5u; ++i) {
    }
    line("SYSTICK_COUNT=", systick_count);
    bsp_puts("PROBE: DONE\n");
    for (;;) {
    }
}
