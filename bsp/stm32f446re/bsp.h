/* Board support for the STM32 Nucleo-F446RE console (USART2). */
#ifndef BSP_H
#define BSP_H

#include <stdint.h>

void bsp_console_init(void);
void bsp_puts(const char *s);
void bsp_put_hex(uint32_t value);

#endif
