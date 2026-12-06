#ifndef _NOVA_QJS_STDIO_H
#define _NOVA_QJS_STDIO_H
#include "../duktape/compat/stdio.h"
#define stdout ((FILE *)1)
#define stderr ((FILE *)2)
int printf(const char *fmt, ...);
int fprintf(FILE *stream, const char *fmt, ...);
int vfprintf(FILE *stream, const char *fmt, va_list ap);
int fputs(const char *s, FILE *stream);
int fputc(int c, FILE *stream);
int putchar(int c);
size_t fwrite(const void *ptr, size_t size, size_t nmemb, FILE *stream);
int fflush(FILE *stream);
#endif
