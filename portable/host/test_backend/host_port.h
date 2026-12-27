/* Controls for the host test port. It models switch requests, not a CPU. */
#ifndef HOST_PORT_H
#define HOST_PORT_H

#include "nexos/nx_port.h"

void host_port_set_in_isr(bool in_isr);
void host_port_set_isr_may_call(bool allowed);
void host_port_set_init_result(nx_status_t result);
bool host_port_irqs_masked(void);

#endif
