#ifndef _NOVA_DUK_STDLIB_H
#define _NOVA_DUK_STDLIB_H
#include <stddef.h>
void  abort(void) __attribute__((noreturn));
void *malloc(size_t sz);
void *realloc(void *ptr, size_t sz);
void  free(void *ptr);
double strtod(const char *s, char **endptr);
long   strtol(const char *s, char **endptr, int base);
int    abs(int x);
#endif
