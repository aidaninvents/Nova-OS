/*
 * Freestanding C99 runtime helpers for QuickJS 0.8.0 (ES2023)
 * Links cleanly alongside nova_duk_libc.o and nova_lh_c_extras.o.
 */
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdbool.h>
#include "math.h"
#include "stdlib.h"
#include "string.h"
#include "stdio.h"
#include "time.h"
#include "malloc.h"

typedef struct {
    size_t   sz;
    uint64_t magic;
} NovaQjsAllocHdr;

size_t malloc_usable_size(void *ptr) {
    if (!ptr) return 0;
    const NovaQjsAllocHdr *h = ((const NovaQjsAllocHdr *)ptr) - 1;
    if (h->magic == 0x44554B31554D454DULL) return h->sz;
    return 0;
}

extern time_t time(time_t *tloc);

int clock_gettime(int clk_id, struct timespec *tp) {
    (void)clk_id;
    if (tp) {
        tp->tv_sec = time(NULL);
        tp->tv_nsec = 0;
    }
    return 0;
}

int fprintf(FILE *s, const char *fmt, ...) { (void)s; (void)fmt; return 0; }
int vfprintf(FILE *s, const char *fmt, va_list ap) { (void)s; (void)fmt; (void)ap; return 0; }
int fputs(const char *s, FILE *st) { (void)s; (void)st; return 0; }
int fputc(int c, FILE *st) { (void)st; return c; }
int putchar(int c) { return c; }
size_t fwrite(const void *p, size_t sz, size_t nm, FILE *st) { (void)p; (void)st; return sz * nm; }
int fflush(FILE *st) { (void)st; return 0; }
char *strerror(int errnum) { (void)errnum; return (char *)"error"; }
int64_t llabs(int64_t j) { return j < 0 ? -j : j; }
long labs(long j) { return j < 0 ? -j : j; }

void qsort(void *base, size_t nmemb, size_t size, int (*compar)(const void *, const void *)) {
    if (!base || nmemb < 2 || size == 0 || !compar) return;
    uint8_t *arr = (uint8_t *)base;
    /* Comb sort + insertion pass: zero stack recursion risk on bare metal */
    size_t gap = nmemb;
    bool swapped = true;
    while (gap > 1 || swapped) {
        gap = (gap * 10) / 13;
        if (gap < 1) gap = 1;
        swapped = false;
        for (size_t i = 0; i + gap < nmemb; i++) {
            uint8_t *a = arr + i * size;
            uint8_t *b = arr + (i + gap) * size;
            if (compar(a, b) > 0) {
                for (size_t k = 0; k < size; k++) {
                    uint8_t t = a[k]; a[k] = b[k]; b[k] = t;
                }
                swapped = true;
            }
        }
    }
}

double copysign(double x, double y) {
    union { double d; uint64_t u; } ux = { x }, uy = { y };
    ux.u = (ux.u & 0x7FFFFFFFFFFFFFFFULL) | (uy.u & 0x8000000000000000ULL);
    return ux.d;
}

double scalbn(double x, int n) {
    if (x == 0.0 || !isfinite(x)) return x;
    while (n > 512) { x *= 1.3407807929942597e154; n -= 512; }
    while (n < -512) { x *= 7.458340731200207e-155; n += 512; }
    union { double d; uint64_t u; } s;
    s.u = ((uint64_t)(1023 + n)) << 52;
    if (n < -1022) {
        s.u = 1ULL << 52;
        x *= 2.2250738585072014e-308;
        return x * scalbn(1.0, n + 1022);
    }
    if (n > 1023) return (x < 0) ? -INFINITY : INFINITY;
    return x * s.d;
}

double frexp(double x, int *e) {
    union { double d; uint64_t u; } v = { x };
    int ee = (int)((v.u >> 52) & 0x7FFU);
    if (ee == 0) {
        if (x == 0.0) { if (e) *e = 0; return x; }
        x *= 1.8014398509481984e16; /* 2^54 for subnormals */
        v.d = x;
        ee = (int)((v.u >> 52) & 0x7FFU) - 54;
    } else if (ee == 0x7FF) {
        if (e) *e = 0;
        return x;
    }
    if (e) *e = ee - 1022;
    v.u = (v.u & 0x800FFFFFFFFFFFFFULL) | (1022ULL << 52);
    return v.d;
}

long lrint(double x) {
    return (long)round(x);
}
double expm1(double x) {
    if (fabs(x) < 1e-5) return x + 0.5 * x * x + (x * x * x) / 6.0;
    return exp(x) - 1.0;
}
double log1p(double x) {
    if (fabs(x) < 1e-5) return x - 0.5 * x * x + (x * x * x) / 3.0;
    return log(1.0 + x);
}
double sinh(double x) { return 0.5 * (exp(x) - exp(-x)); }
double cosh(double x) { return 0.5 * (exp(x) + exp(-x)); }
double tanh(double x) {
    if (x > 20.0) return 1.0;
    if (x < -20.0) return -1.0;
    double e2 = exp(2.0 * x);
    return (e2 - 1.0) / (e2 + 1.0);
}
double asinh(double x) { return log(x + sqrt(x * x + 1.0)); }
double acosh(double x) { return (x < 1.0) ? NAN : log(x + sqrt(x * x - 1.0)); }
double atanh(double x) { return (fabs(x) >= 1.0) ? (x == 1.0 ? INFINITY : (x == -1.0 ? -INFINITY : NAN)) : 0.5 * log((1.0 + x) / (1.0 - x)); }
double fmin(double x, double y) { if (isnan(x)) return y; if (isnan(y)) return x; return (x < y) ? x : y; }
double fmax(double x, double y) { if (isnan(x)) return y; if (isnan(y)) return x; return (x > y) ? x : y; }
