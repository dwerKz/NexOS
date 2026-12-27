/*
 * Polled USART2 transmit. Enough for emulators; real hardware also needs
 * RCC clock enables, PA2 alternate-function setup and a baud rate (BRR).
 */
#include "bsp.h"

#define USART2_SR (*(volatile uint32_t *)0x40004400u)
#define USART2_DR (*(volatile uint32_t *)0x40004404u)
#define USART2_CR1 (*(volatile uint32_t *)0x4000440Cu)
#define USART_SR_TXE (1u << 7)
#define USART_CR1_TE (1u << 3)
#define USART_CR1_UE (1u << 13)

void bsp_console_init(void) { USART2_CR1 = USART_CR1_UE | USART_CR1_TE; }

void bsp_puts(const char *s)
{
    while (*s != '\0') {
        while ((USART2_SR & USART_SR_TXE) == 0u) {
        }
        USART2_DR = (uint32_t)(unsigned char)*s++;
    }
}

void bsp_put_hex(uint32_t value)
{
    char text[11] = "0x00000000";
    for (int i = 9; i >= 2; --i) {
        text[i] = "0123456789ABCDEF"[value & 0xFu];
        value >>= 4;
    }
    bsp_puts(text);
}
