#include "nexos/nx_status.h"

const char *nx_status_str(nx_status_t status)
{
    switch (status) {
    case NX_OK:
        return "NX_OK";
    case NX_ERR_PARAM:
        return "NX_ERR_PARAM";
    case NX_ERR_STATE:
        return "NX_ERR_STATE";
    case NX_ERR_NOMEM:
        return "NX_ERR_NOMEM";
    case NX_ERR_TIMEOUT:
        return "NX_ERR_TIMEOUT";
    case NX_ERR_ISR:
        return "NX_ERR_ISR";
    case NX_ERR_PORT:
        return "NX_ERR_PORT";
    case NX_ERR_ABORTED:
        return "NX_ERR_ABORTED";
    default:
        return "NX_UNKNOWN";
    }
}
