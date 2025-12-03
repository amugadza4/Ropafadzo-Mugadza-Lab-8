#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include "list.h"

/* compute block size */
static int blk_size(const block_t *b) {
    return b ? (b->end - b->start) : 0;
}

/* Allocate a new list */
list_t *list_alloc() {
    list_t *l = malloc(sizeof(list_t));
    if (l) l->head = NULL;
    return l;
}

/* Allocate a new node with given block */
node_t *node_alloc(block_t *blk) {
    node_t *n = malloc(sizeof(node_t));
    if (n) { n->blk = blk; n->next = NULL; }
    return n;
}

/* Free all nodes and blocks */
void list_free(list_t *l) {
    if (!l) return;
    node_t *cur = l->head;
    while (cur) {
        node_t *next = cur->next;
        free(cur->blk);
        free(cur);
        cur = next;
    }
    free(l);
}

/* Check if a PID exists in the list */
bool list_is_in_by_pid(list_t *l, int pid) {
    if (!l) return false;
    node_t *cur = l->head;
    while (cur) {
        if (cur->blk && cur->blk->pid == pid) return true;
        cur = cur->next;
    }
    return false;
}

/* Add a block to the back of the list */
void list_add_to_back(list_t *l, block_t *blk) {
    if (!l || !blk) return;
    node_t *n = node_alloc(blk);
    if (!l->head) { l->head = n; return; }
    node_t *cur = l->head;
    while (cur->next) cur = cur->next;
    cur->next = n;
}

/* Add block in ascending order by size */
void list_add_ascending_by_blocksize(list_t *l, block_t *blk) {
    if (!l || !blk) return;
    node_t *n = node_alloc(blk);
    int sz = blk_size(blk);
    if (!l->head || blk_size(l->head->blk) > sz) {
        n->next = l->head;
        l->head = n;
        return;
    }
    node_t *cur = l->head;
    while (cur->next && blk_size(cur->next->blk) <= sz) cur = cur->next;
    n->next = cur->next;
    cur->next = n;
}

/* Add block in descending order by size */
void list_add_descending_by_blocksize(list_t *l, block_t *blk) {
    if (!l || !blk) return;
    node_t *n = node_alloc(blk);
    int sz = blk_size(blk);
    if (!l->head || blk_size(l->head->blk) < sz) {
        n->next = l->head;
        l->head = n;
        return;
    }
    node_t *cur = l->head;
    while (cur->next && blk_size(cur->next->blk) >= sz) cur = cur->next;
    n->next = cur->next;
    cur->next = n;
}

/* Add block in ascending order by start address */
void list_add_ascending_by_address(list_t *l, block_t *blk) {
    if (!l || !blk) return;
    node_t *n = node_alloc(blk);
    if (!l->head || blk->start < l->head->blk->start) {
        n->next = l->head;
        l->head = n;
        return;
    }
    node_t *cur = l->head;
    while (cur->next && cur->next->blk->start < blk->start) cur = cur->next;
    n->next = cur->next;
    cur->next = n;
}

/* Remove and return block from front */
block_t* list_remove_from_front(list_t *l) {
    if (!l || !l->head) return NULL;
    node_t *n = l->head;
    block_t *blk = n->blk;
    l->head = n->next;
    free(n);
    return blk;
}

/* Remove and return block from back */
block_t* list_remove_from_back(list_t *l) {
    if (!l || !l->head) return NULL;
    node_t *cur = l->head;
    if (!cur->next) {
        block_t *blk = cur->blk;
        free(cur);
        l->head = NULL;
        return blk;
    }
    while (cur->next->next) cur = cur->next;
    block_t *blk = cur->next->blk;
    free(cur->next);
    cur->next = NULL;
    return blk;
}

/* Coalesce physically adjacent blocks */
void list_coalese_nodes(list_t *l) {
    if (!l || !l->head) return;
    // Sort by start address first
    list_t sorted = { .head = NULL };
    node_t *cur = l->head;
    while (cur) {
        node_t *next = cur->next;
        cur->next = NULL;
        list_add_ascending_by_address(&sorted, cur->blk);
        cur = next;
    }
    node_t *p = sorted.head;
    list_t result = { .head = NULL };
    while (p) {
        node_t *q = p->next;
        while (q && (p->blk->end + 1 == q->blk->start)) {
            p->blk->end = q->blk->end;
            free(q->blk);
            node_t *tmp = q;
            q = q->next;
            free(tmp);
            p->next = q;
        }
        node_t *nextp = p->next;
        p->next = NULL;
        list_add_to_back(&result, p->blk);
        p = nextp;
    }
    l->head = result.head;
}

void list_add_to_front(list_t *l, block_t *blk) {
    if (!l || !blk) return;
    node_t *n = node_alloc(blk);
    n->next = l->head;
    l->head = n;
}
