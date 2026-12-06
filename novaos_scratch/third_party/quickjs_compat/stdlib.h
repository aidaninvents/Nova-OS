#ifndef _NOVA_QJS_STDLIB_H
#define _NOVA_QJS_STDLIB_H
#include <stdint.h>
#include "../duktape/compat/stdlib.h"
void *calloc(size_t nmemb, size_t size);
void  qsort(void *base, size_t nmemb, size_t size, int (*compar)(const void *, const void *));
unsigned long strtoul(const char *s, char **endptr, int base);
long long strtoll(const char *s, char **endptr, int base);
unsigned long long strtoull(const char *s, char **endptr, int base);
int atoi(const char *s);
int64_t llabs(int64_t j);
long labs(long j);
#ifndef alloca
#define alloca(n) __builtin_alloca(n)
#endif
#endif
