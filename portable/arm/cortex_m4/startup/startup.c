/* Minimal Cortex-M4F startup: vector table, C runtime init, FPU enable. */
#include <stdint.h>

extern uint32_t _sidata, _sdata, _edata, _sbss, _ebss, _estack;
extern int main(void);

void Reset_Handler(void);
void Default_Handler(void);
void Fault_Handler(void);

#define WEAK_DEFAULT __attribute__((weak, alias("Default_Handler")))
void NMI_Handler(void) WEAK_DEFAULT;
void HardFault_Handler(void) __attribute__((weak, alias("Fault_Handler")));
void MemManage_Handler(void) __attribute__((weak, alias("Fault_Handler")));
void BusFault_Handler(void) __attribute__((weak, alias("Fault_Handler")));
void UsageFault_Handler(void) __attribute__((weak, alias("Fault_Handler")));
void SVC_Handler(void) WEAK_DEFAULT;
void DebugMon_Handler(void) WEAK_DEFAULT;
void PendSV_Handler(void) WEAK_DEFAULT;
void SysTick_Handler(void) WEAK_DEFAULT;
void EXTI0_IRQHandler(void) WEAK_DEFAULT;
void EXTI1_IRQHandler(void) WEAK_DEFAULT;
void EXTI2_IRQHandler(void) WEAK_DEFAULT;

/* 16 system vectors + 97 STM32F446 interrupts. */
__attribute__((section(".isr_vector"), used)) static const uintptr_t vectors[16 + 97] = {
    (uintptr_t)&_estack,
    (uintptr_t)Reset_Handler,
    (uintptr_t)NMI_Handler,
    (uintptr_t)HardFault_Handler,
    (uintptr_t)MemManage_Handler,
    (uintptr_t)BusFault_Handler,
    (uintptr_t)UsageFault_Handler,
    0,
    0,
    0,
    0,
    (uintptr_t)SVC_Handler,
    (uintptr_t)DebugMon_Handler,
    0,
    (uintptr_t)PendSV_Handler,
    (uintptr_t)SysTick_Handler,
    [16 ... 21] = (uintptr_t)Default_Handler,
    (uintptr_t)EXTI0_IRQHandler, /* IRQ6 */
    (uintptr_t)EXTI1_IRQHandler, /* IRQ7 */
    (uintptr_t)EXTI2_IRQHandler, /* IRQ8 */
    [25 ... 112] = (uintptr_t)Default_Handler,
};

void Reset_Handler(void)
{
    *(volatile uint32_t *)0xE000ED08u = (uint32_t)(uintptr_t)vectors; /* VTOR */
    /* Grant CP10/CP11 access before any code can touch the FPU. */
    *(volatile uint32_t *)0xE000ED88u |= (0xFu << 20);
    __asm volatile("dsb\n isb" ::: "memory");

    const uint32_t *src = &_sidata;
    for (uint32_t *dst = &_sdata; (uintptr_t)dst < (uintptr_t)&_edata;) {
        *dst++ = *src++;
    }
    for (uint32_t *dst = &_sbss; (uintptr_t)dst < (uintptr_t)&_ebss;) {
        *dst++ = 0u;
    }
    (void)main();
    for (;;) {
    }
}

void Default_Handler(void)
{
    __asm volatile("cpsid i");
    for (;;) {
    }
}

void Fault_Handler(void)
{
    extern void bsp_puts(const char *s);
    bsp_puts("NEXOS: FAULT\n");
    Default_Handler();
}
