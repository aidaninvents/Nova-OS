#include "nova_types.h"
#include "nova_arch.h"

#define HEAP_MAGIC 0x4E564850U /* "NVHP" */

typedef struct HeapBlk {
    uint32_t magic;
    uint32_t free;
    size_t   size;
    struct HeapBlk *next;
    struct HeapBlk *prev;
} HeapBlk;

static HeapBlk *g_head = NULL;
static HeapBlk *g_rover = NULL;
static uint64_t g_heap_total = 0;

void heap_init(uint64_t base, uint64_t size) {
    base = (base + 15ULL) & ~15ULL;
    size &= ~15ULL;
    if (size < sizeof(HeapBlk) + 64) return;
    g_head = (HeapBlk *)(uintptr_t)base;
    g_head->magic = HEAP_MAGIC;
    g_head->free  = 1;
    g_head->size  = (size_t)(size - sizeof(HeapBlk));
    g_head->next  = NULL;
    g_head->prev  = NULL;
    g_rover       = g_head;
    g_heap_total  = size;
}

void *malloc(size_t sz) {
    if (sz == 0) sz = 16;
    sz = (sz + 15ULL) & ~15ULL;
    if (!g_head) return NULL;
    HeapBlk *start = (g_rover && g_rover->magic == HEAP_MAGIC) ? g_rover : g_head;
    HeapBlk *b = start;
    size_t steps = 0;
    for (int pass = 0; pass < 2 && b; pass++) {
        HeapBlk *limit = (pass == 0) ? NULL : start;
        while (b != limit) {
            if (b->magic != HEAP_MAGIC || b->next == b || ++steps > 500000U) {
                serial_printf("[HEAP] CORRUPT/LOOP in malloc(sz=%u) @ %p magic=0x%x next=%p\n",
                              (unsigned)sz, b, b ? b->magic : 0, b ? b->next : NULL);
                return NULL;
            }
            if (b->free && b->size >= sz) {
                HeapBlk *next_hint = b->next;
                if (b->size >= sz + sizeof(HeapBlk) + 32) {
                    HeapBlk *nb = (HeapBlk *)((uint8_t *)b + sizeof(HeapBlk) + sz);
                    nb->magic = HEAP_MAGIC;
                    nb->free  = 1;
                    nb->size  = b->size - sz - sizeof(HeapBlk);
                    nb->next  = b->next;
                    nb->prev  = b;
                    if (nb->next) nb->next->prev = nb;
                    b->next = nb;
                    b->size = sz;
                    next_hint = nb;
                }
                b->free = 0;
                g_rover = (next_hint && next_hint->magic == HEAP_MAGIC) ? next_hint : g_head;
                return (uint8_t *)b + sizeof(HeapBlk);
            }
            b = b->next;
        }
        b = g_head;
    }
    serial_printf("[HEAP] OOM allocating %u bytes!\n", (unsigned)sz);
    return NULL;
}

void *calloc(size_t n, size_t sz) {
    size_t tot = n * sz;
    void *p = malloc(tot);
    if (p) memset(p, 0, tot);
    return p;
}

void free(void *ptr) {
    if (!ptr) return;
    HeapBlk *b = (HeapBlk *)((uint8_t *)ptr - sizeof(HeapBlk));
    if (b->magic != HEAP_MAGIC || b->free) return;
    b->free = 1;
    HeapBlk *res = b;
    if (b->next && b->next->magic == HEAP_MAGIC && b->next->free) {
        HeapBlk *nxt = b->next;
        b->size += sizeof(HeapBlk) + nxt->size;
        b->next = nxt->next;
        if (g_rover == nxt) g_rover = b;
        nxt->magic = 0;
        if (b->next) b->next->prev = b;
    }
    if (b->prev && b->prev->magic == HEAP_MAGIC && b->prev->free) {
        HeapBlk *prv = b->prev;
        prv->size += sizeof(HeapBlk) + b->size;
        prv->next = b->next;
        if (g_rover == b) g_rover = prv;
        b->magic = 0;
        if (prv->next) prv->next->prev = prv;
        res = prv;
    }
    if (!g_rover || g_rover->magic != HEAP_MAGIC) g_rover = res;
}

void *realloc(void *ptr, size_t sz) {
    if (!ptr) return malloc(sz);
    if (sz == 0) { free(ptr); return NULL; }
    HeapBlk *b = (HeapBlk *)((uint8_t *)ptr - sizeof(HeapBlk));
    if (b->magic != HEAP_MAGIC) return NULL;
    if (b->size >= sz) return ptr;
    void *np = malloc(sz);
    if (!np) return NULL;
    memcpy(np, ptr, b->size);
    free(ptr);
    return np;
}

char *strdup(const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s) + 1;
    char *p = malloc(n);
    if (p) memcpy(p, s, n);
    return p;
}

uint64_t heap_free_bytes(void) {
    uint64_t f = 0;
    for (HeapBlk *b = g_head; b; b = b->next) {
        if (b->free) f += b->size;
    }
    return f;
}

uint64_t heap_total_bytes(void) {
    return g_heap_total;
}
