#ifndef NOVA_TYPES_H
#define NOVA_TYPES_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdarg.h>

void *memcpy(void *dst, const void *src, size_t n);
void *memmove(void *dst, const void *src, size_t n);
void *memset(void *dst, int c, size_t n);
int   memcmp(const void *a, const void *b, size_t n);

size_t strlen(const char *s);
int    strcmp(const char *a, const char *b);
int    strncmp(const char *a, const char *b, size_t n);
int    strcasecmp(const char *a, const char *b);
int    strncasecmp(const char *a, const char *b, size_t n);
char  *strcpy(char *dst, const char *src);
char  *strncpy(char *dst, const char *src, size_t n);
char  *strchr(const char *s, int c);
char  *strrchr(const char *s, int c);
char  *strstr(const char *hay, const char *needle);
int    atoi(const char *s);
int64_t strtol_simple(const char *s, const char **endp, int base);

int vsnprintf(char *buf, size_t sz, const char *fmt, va_list ap);
int snprintf(char *buf, size_t sz, const char *fmt, ...);

/* Kernel heap (in pmm_heap.c) */
void  heap_init(uint64_t base, uint64_t size);
void *malloc(size_t sz);
void *calloc(size_t n, size_t sz);
void *realloc(void *ptr, size_t sz);
void  free(void *ptr);
char *strdup(const char *s);
uint64_t heap_free_bytes(void);
uint64_t heap_total_bytes(void);

#ifndef MIN
#define MIN(a,b) ((a) < (b) ? (a) : (b))
#endif
#ifndef MAX
#define MAX(a,b) ((a) > (b) ? (a) : (b))
#endif

#endif
