/* Error codes returned by every fallible NexOS call. */
#ifndef NEXOS_NX_STATUS_H
#define NEXOS_NX_STATUS_H

typedef enum {
    NX_OK = 0,
    NX_ERR_PARAM,   /* invalid argument */
    NX_ERR_STATE,   /* not allowed in the current state */
    NX_ERR_NOMEM,   /* no free object or memory */
    NX_ERR_TIMEOUT, /* wait expired */
    NX_ERR_ISR,     /* not allowed from interrupt context */
    NX_ERR_PORT,    /* hardware does not match the configuration */
    NX_ERR_ABORTED  /* the wait was cancelled by a suspend */
} nx_status_t;

/* Static string, never NULL. */
const char *nx_status_str(nx_status_t status);

#endif
