#include "nexos/nx_assert.h"

#include <stddef.h>

#include "nexos/nx_port.h"

static nx_panic_hook_t panic_hook;

void nx_panic_set_hook(nx_panic_hook_t hook) { panic_hook = hook; }

_Noreturn void nx_panic(const char *file, uint32_t line)
{
    (void)nx_port_irq_save(); /* never restored: the system is stopping */
    if (panic_hook != NULL) {
        panic_hook(file, line);
    }
    nx_port_halt();
}
