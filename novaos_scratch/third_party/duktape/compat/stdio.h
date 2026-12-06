#ifndef _NOVA_DUK_STDIO_H
#define _NOVA_DUK_STDIO_H
#include <stddef.h>
#include <stdarg.h>
typedef struct { int unused; } FILE;
#ifndef NULL
#define NULL ((void *)0)
#endif
int snprintf(char *buf, size_t sz, const char *fmt, ...);
int vsnprintf(char *buf, size_t sz, const char *fmt, va_list ap);
int sprintf(char *buf, const char *fmt, ...);
int sscanf(const char *str, const char *fmt, ...);
#endif
