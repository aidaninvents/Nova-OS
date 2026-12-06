/*
 * Freestanding C99 / glibc-compat extras for LiteHTML + Gumbo
 * Compiled with -ffreestanding -fno-builtin so glibc __asm__ redirects
 * (like strtol -> __isoc23_strtol) and builtin float narrowing (floor -> floorf)
 * NEVER create infinite self-recursion.
 */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "../../../include/nova_nosp.h"
#include "../duktape/compat/math.h"
#include "../duktape/compat/stdlib.h"
#include "../duktape/compat/string.h"

/* Provided by nova_duk_libc.c (with header-clean non-glibc declarations) */
extern long duk_libc_strtol(const char *s, char **endptr, int base) __asm__("strtol");

uintptr_t __stack_chk_guard = 0x595E9FBD94FDA766ULL;
void __stack_chk_fail(void) { abort(); }
void __assert_fail(const char *a, const char *f, unsigned int l, const char *fn) {
    (void)a; (void)f; (void)l; (void)fn;
    abort();
}

char __libc_single_threaded = 1;
static int g_errno = 0;
int *__errno_location(void) { return &g_errno; }
int printf(const char *fmt, ...) { (void)fmt; return 0; }

/* ctype bitmask tables (glibc __ctype_b_loc / __ctype_tolower_loc ABI) */
static unsigned short g_ctype_tbl_storage[384];
static int32_t        g_tolower_tbl_storage[384];
static bool           g_ctype_init = false;
static const unsigned short *g_ctype_ptr = NULL;
static const int32_t        *g_tolower_ptr = NULL;

static void init_ctype_tables(void) {
    if (g_ctype_init) return;
    g_ctype_init = true;
    for (int i = 0; i < 384; i++) {
        int c = i - 128;
        unsigned short m = 0;
        int32_t low = c;
        if (c >= 0 && c < 256) {
            if (c >= 'A' && c <= 'Z') { m |= 0x0100; low = c - 'A' + 'a'; }
            if (c >= 'a' && c <= 'z') { m |= 0x0200; }
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) m |= 0x0400;
            if (c >= '0' && c <= '9') { m |= 0x0800; }
            if (c == ' ' || (c >= '\t' && c <= '\r')) m |= 0x2000;
            if (c >= 0x20 && c <= 0x7E) m |= 0x4000;
            if (c > 0x20 && c <= 0x7E) m |= 0x8000;
            if (c == ' ' || c == '\t') m |= 0x0001;
            if (c < 0x20 || c == 0x7F) m |= 0x0002;
            if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')) m |= 0x1000;
            if (m & (0x0400 | 0x0800)) m |= 0x0008;
            if ((m & 0x8000) && !(m & 0x0008)) m |= 0x0004;
        }
        g_ctype_tbl_storage[i] = m;
        g_tolower_tbl_storage[i] = low;
    }
    g_ctype_ptr = &g_ctype_tbl_storage[128];
    g_tolower_ptr = &g_tolower_tbl_storage[128];
}

const unsigned short **__ctype_b_loc(void) {
    init_ctype_tables();
    return &g_ctype_ptr;
}
const int32_t **__ctype_tolower_loc(void) {
    init_ctype_tables();
    return &g_tolower_ptr;
}

void *memchr(const void *s, int c, size_t n) {
    const uint8_t *p = (const uint8_t *)s;
    while (n--) {
        if (*p == (uint8_t)c) return (void *)p;
        p++;
    }
    return NULL;
}
size_t strnlen(const char *s, size_t maxlen) {
    size_t len = 0;
    while (s && len < maxlen && s[len]) len++;
    return len;
}
char *strrchr(const char *s, int c) {
    const char *last = NULL;
    while (*s) { if (*s == (char)c) last = s; s++; }
    return (c == 0) ? (char *)s : (char *)last;
}
int tolower(int c) { return (c >= 'A' && c <= 'Z') ? (c - 'A' + 'a') : c; }
int toupper(int c) { return (c >= 'a' && c <= 'z') ? (c - 'a' + 'A') : c; }
int isdigit(int c) { return c >= '0' && c <= '9'; }
int isxdigit(int c) { return isdigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
int isalpha(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
int isalnum(int c) { return isalpha(c) || isdigit(c); }
int isspace(int c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f'; }
int isprint(int c) { return c >= 0x20 && c <= 0x7E; }
int iscntrl(int c) { return (c >= 0 && c < 0x20) || c == 0x7F; }

int strcasecmp(const char *a, const char *b) {
    while (*a && (tolower((uint8_t)*a) == tolower((uint8_t)*b))) { a++; b++; }
    return tolower((uint8_t)*a) - tolower((uint8_t)*b);
}
int strncasecmp(const char *a, const char *b, size_t n) {
    while (n && *a && (tolower((uint8_t)*a) == tolower((uint8_t)*b))) { a++; b++; n--; }
    return (n == 0) ? 0 : (tolower((uint8_t)*a) - tolower((uint8_t)*b));
}
char *strdup(const char *s) {
    size_t len = strlen(s) + 1;
    char *p = (char *)malloc(len);
    if (p) memcpy(p, s, len);
    return p;
}
void *calloc(size_t nmemb, size_t size) {
    size_t total = nmemb * size;
    void *p = malloc(total ? total : 1);
    if (p) memset(p, 0, total);
    return p;
}

long __isoc23_strtol(const char *s, char **endptr, int base) {
    return duk_libc_strtol(s, endptr, base);
}
unsigned long strtoul(const char *s, char **endptr, int base) {
    return (unsigned long)duk_libc_strtol(s, endptr, base);
}
unsigned long __isoc23_strtoul(const char *s, char **endptr, int base) {
    return (unsigned long)duk_libc_strtol(s, endptr, base);
}
long long strtoll(const char *s, char **endptr, int base) {
    return (long long)duk_libc_strtol(s, endptr, base);
}
long long __isoc23_strtoll(const char *s, char **endptr, int base) {
    return (long long)duk_libc_strtol(s, endptr, base);
}
unsigned long long strtoull(const char *s, char **endptr, int base) {
    return (unsigned long long)duk_libc_strtol(s, endptr, base);
}
unsigned long long __isoc23_strtoull(const char *s, char **endptr, int base) {
    return (unsigned long long)duk_libc_strtol(s, endptr, base);
}
int atoi(const char *s) {
    return (int)duk_libc_strtol(s, NULL, 10);
}

/* Explicit software float math wrappers (no builtin narrowing self-loops) */
float fabsf(float x) {
    union { float f; uint32_t u; } v = { x };
    v.u &= 0x7FFFFFFFU;
    return v.f;
}
float truncf(float x) { return (float)trunc((double)x); }
float floorf(float x) { return (float)floor((double)x); }
float ceilf(float x)  { return (float)ceil((double)x); }
float roundf(float x) { return (float)round((double)x); }
float fmodf(float x, float y) { return (float)fmod((double)x, (double)y); }
float sqrtf(float x)  { return (float)sqrt((double)x); }
float sinf(float x)   { return (float)sin((double)x); }
float cosf(float x)   { return (float)cos((double)x); }
float tanf(float x)   { return (float)tan((double)x); }
float atan2f(float y, float x) { return (float)atan2((double)y, (double)x); }
float powf(float b, float e)   { return (float)pow((double)b, (double)e); }
double nearbyint(double x) { return round(x); }
