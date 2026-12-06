#ifndef _NOVA_QJS_STRING_H
#define _NOVA_QJS_STRING_H
#include "../duktape/compat/string.h"
void  *memchr(const void *s, int c, size_t n);
size_t strnlen(const char *s, size_t maxlen);
char  *strrchr(const char *s, int c);
char  *strdup(const char *s);
int    strcasecmp(const char *a, const char *b);
int    strncasecmp(const char *a, const char *b, size_t n);
char  *strerror(int errnum);
#endif
