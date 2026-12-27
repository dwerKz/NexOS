/* Intrusive circular doubly linked list. All operations are O(1). */
#ifndef NEXOS_NX_LIST_H
#define NEXOS_NX_LIST_H

#include "nexos/nx_types.h"

typedef struct nx_list_node {
    struct nx_list_node *prev, *next;
} nx_list_node_t;

typedef struct {
    nx_list_node_t head; /* sentinel */
} nx_list_t;

#define NX_CONTAINER(ptr, type, member) ((type *)(void *)((char *)(ptr) - offsetof(type, member)))

static inline void nx_list_init(nx_list_t *l) { l->head.prev = l->head.next = &l->head; }
static inline bool nx_list_empty(const nx_list_t *l) { return l->head.next == &l->head; }

static inline void nx_list_insert_before(nx_list_node_t *pos, nx_list_node_t *n)
{
    n->prev = pos->prev;
    n->next = pos;
    pos->prev->next = n;
    pos->prev = n;
}

static inline void nx_list_remove(nx_list_node_t *n)
{
    if (n->next != NULL) {
        n->prev->next = n->next;
        n->next->prev = n->prev;
        n->prev = n->next = NULL;
    }
}

#endif
