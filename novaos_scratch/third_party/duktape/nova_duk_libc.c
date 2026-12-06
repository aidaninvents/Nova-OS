#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdbool.h>
#include "../../../include/nova_nosp.h"
#include "compat/math.h"
#include "compat/time.h"
#include "compat/sys/time.h"
#include "compat/stdio.h"
#include "compat/stdlib.h"
#include "compat/string.h"

static const NovaAppApi *g_duk_api = NULL;

void nova_duk_set_api(const NovaAppApi *api) {
    g_duk_api = api;
}

typedef struct {
    size_t   sz;
    uint64_t magic;
} DukAllocHdr;

/* Early-init static BSS arena so C++ .init_array constructors work before g_duk_api is set */
static uint8_t s_early_heap[512 * 1024];
static size_t  s_early_used = 0;

void *malloc(size_t sz) {
    if (sz == 0) sz = 1;
    if (!g_duk_api || !g_duk_api->malloc_fn) {
        size_t need = (sizeof(DukAllocHdr) + sz + 15) & ~(size_t)15;
        if (s_early_used + need > sizeof(s_early_heap)) return NULL;
        DukAllocHdr *h = (DukAllocHdr *)(s_early_heap + s_early_used);
        s_early_used += need;
        h->sz = sz;
        h->magic = 0x44554B31554D454DULL;
        return (void *)(h + 1);
    }
    DukAllocHdr *h = (DukAllocHdr *)g_duk_api->malloc_fn(sizeof(DukAllocHdr) + sz + 16);
    if (!h) return NULL;
    h->sz = sz;
    h->magic = 0x44554B31554D454DULL;
    return (void *)(h + 1);
}

void free(void *ptr) {
    if (!ptr) return;
    if ((uint8_t *)ptr >= s_early_heap && (uint8_t *)ptr < s_early_heap + sizeof(s_early_heap)) {
        return; /* Static early-init bump block */
    }
    if (!g_duk_api || !g_duk_api->free_fn) return;
    DukAllocHdr *h = ((DukAllocHdr *)ptr) - 1;
    g_duk_api->free_fn(h);
}

void *realloc(void *ptr, size_t sz) {
    if (!ptr) return malloc(sz);
    if (sz == 0) { free(ptr); return NULL; }
    DukAllocHdr *h = ((DukAllocHdr *)ptr) - 1;
    if (h->magic == 0x44554B31554D454DULL && h->sz >= sz) return ptr;
    void *np = malloc(sz);
    if (!np) return NULL;
    size_t cp = (h->magic == 0x44554B31554D454DULL && h->sz < sz) ? h->sz : sz;
    memcpy(np, ptr, cp);
    free(ptr);
    return np;
}

void abort(void) {
    if (g_duk_api && g_duk_api->log_fn) g_duk_api->log_fn("[DUK] abort()\n");
    for (;;) {}
}

int abs(int x) { return x < 0 ? -x : x; }

#ifdef __i386__
uint64_t __udivmoddi4(uint64_t num, uint64_t den, uint64_t *rem_out) {
    uint64_t quot = 0, rem = 0;
    if (den == 0) { if (rem_out) *rem_out = 0; return 0; }
    for (int i = 63; i >= 0; i--) {
        rem = (rem << 1) | ((num >> i) & 1ULL);
        if (rem >= den) { rem -= den; quot |= (1ULL << i); }
    }
    if (rem_out) *rem_out = rem;
    return quot;
}
uint64_t __udivdi3(uint64_t n, uint64_t d) { return __udivmoddi4(n, d, NULL); }
uint64_t __umoddi3(uint64_t n, uint64_t d) { uint64_t r = 0; __udivmoddi4(n, d, &r); return r; }
int64_t  __divdi3(int64_t n, int64_t d) {
    int neg = ((n < 0) ^ (d < 0));
    uint64_t un = (n < 0) ? (uint64_t)(-n) : (uint64_t)n;
    uint64_t ud = (d < 0) ? (uint64_t)(-d) : (uint64_t)d;
    uint64_t q = __udivmoddi4(un, ud, NULL);
    return neg ? -(int64_t)q : (int64_t)q;
}
int64_t  __moddi3(int64_t n, int64_t d) {
    int neg = (n < 0);
    uint64_t un = (n < 0) ? (uint64_t)(-n) : (uint64_t)n;
    uint64_t ud = (d < 0) ? (uint64_t)(-d) : (uint64_t)d;
    uint64_t r = 0; __udivmoddi4(un, ud, &r);
    return neg ? -(int64_t)r : (int64_t)r;
}
int64_t  __divmoddi4(int64_t n, int64_t d, int64_t *rem) {
    int64_t q = __divdi3(n, d);
    if (rem) *rem = n - q * d;
    return q;
}
#endif

void *memcpy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst; const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0; i < n; i++) d[i] = s[i];
    return dst;
}
void *memmove(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst; const uint8_t *s = (const uint8_t *)src;
    if (d < s || d >= s + n) return memcpy(dst, src, n);
    for (size_t i = n; i > 0; i--) d[i - 1] = s[i - 1];
    return dst;
}
void *memset(void *dst, int c, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    for (size_t i = 0; i < n; i++) p[i] = (uint8_t)c;
    return dst;
}
int memcmp(const void *a, const void *b, size_t n) {
    const uint8_t *pa = (const uint8_t *)a, *pb = (const uint8_t *)b;
    for (size_t i = 0; i < n; i++) if (pa[i] != pb[i]) return (int)pa[i] - (int)pb[i];
    return 0;
}

size_t strlen(const char *s) {
    size_t n = 0; while (s && s[n]) n++; return n;
}
int strcmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}
int strncmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        unsigned char ca = (unsigned char)a[i], cb = (unsigned char)b[i];
        if (ca != cb) return (int)ca - (int)cb;
        if (!ca) return 0;
    }
    return 0;
}
char *strcpy(char *dst, const char *src) {
    char *r = dst; while ((*dst++ = *src++)) {} return r;
}
char *strcat(char *dst, const char *src) {
    char *r = dst; while (*dst) dst++; while ((*dst++ = *src++)) {} return r;
}
char *strchr(const char *s, int c) {
    for (; *s; s++) if (*s == (char)c) return (char *)s;
    return (c == 0) ? (char *)s : NULL;
}
char *strstr(const char *h, const char *n) {
    if (!*n) return (char *)h;
    size_t nl = strlen(n);
    for (; *h; h++) if (strncmp(h, n, nl) == 0) return (char *)h;
    return NULL;
}

/* ---- Software Math / IEEE 754 Double Helpers ---- */
double fabs(double x) {
    union { double d; uint64_t u; } v = { x };
    v.u &= 0x7FFFFFFFFFFFFFFFULL;
    return v.d;
}
double trunc(double x) {
    if (!isfinite(x) || fabs(x) >= 4503599627370496.0) return x;
    return (double)(int64_t)x;
}
double floor(double x) {
    double t = trunc(x);
    return (x < t) ? (t - 1.0) : t;
}
double ceil(double x) {
    double t = trunc(x);
    return (x > t) ? (t + 1.0) : t;
}
double round(double x) {
    return (x >= 0.0) ? floor(x + 0.5) : ceil(x - 0.5);
}
double fmod(double x, double y) {
    if (y == 0.0 || isnan(x) || isnan(y) || isinf(x)) return NAN;
    if (isinf(y)) return x;
    double q = trunc(x / y);
    return x - q * y;
}
double sqrt(double x) {
    if (x < 0.0) return NAN;
    if (x == 0.0 || !isfinite(x)) return x;
    double r = x > 1.0 ? x : 1.0;
    for (int i = 0; i < 64; i++) r = 0.5 * (r + x / r);
    return r;
}
static double norm_ang(double x) {
    const double two_pi = 6.283185307179586476925286766559;
    const double pi = 3.1415926535897932384626433832795;
    x = fmod(x, two_pi);
    if (x > pi) x -= two_pi;
    if (x < -pi) x += two_pi;
    return x;
}
double sin(double x) {
    if (!isfinite(x)) return NAN;
    x = norm_ang(x);
    double t = x, sum = x, x2 = x * x;
    for (int i = 1; i <= 11; i++) {
        t *= -x2 / (double)((2 * i) * (2 * i + 1));
        sum += t;
    }
    return sum;
}
double cos(double x) {
    if (!isfinite(x)) return NAN;
    x = norm_ang(x);
    double t = 1.0, sum = 1.0, x2 = x * x;
    for (int i = 1; i <= 11; i++) {
        t *= -x2 / (double)((2 * i - 1) * (2 * i));
        sum += t;
    }
    return sum;
}
double tan(double x) { return sin(x) / cos(x); }
double atan(double x) {
    if (isnan(x)) return NAN;
    const double pi_2 = 1.5707963267948966192313216916398;
    bool neg = x < 0.0;
    if (neg) x = -x;
    bool inv = x > 1.0;
    if (inv) x = 1.0 / x;
    double s = x, t = x, x2 = x * x;
    if (x > 0.41421356237) {
        /* reduce via atan(x) = pi/6 + atan((x*sqrt(3)-1)/(sqrt(3)+x)) */
        double s3 = 1.7320508075688772935;
        double u = (x * s3 - 1.0) / (s3 + x);
        double res = 0.52359877559829887308 + atan(u);
        res = inv ? (pi_2 - res) : res;
        return neg ? -res : res;
    }
    for (int i = 1; i <= 15; i++) {
        t *= -x2;
        s += t / (double)(2 * i + 1);
    }
    if (inv) s = pi_2 - s;
    return neg ? -s : s;
}
double atan2(double y, double x) {
    const double pi = 3.1415926535897932384626433832795;
    if (isnan(x) || isnan(y)) return NAN;
    if (x > 0.0) return atan(y / x);
    if (x < 0.0) return (y >= 0.0) ? (atan(y / x) + pi) : (atan(y / x) - pi);
    if (y > 0.0) return pi * 0.5;
    if (y < 0.0) return -pi * 0.5;
    return 0.0;
}
double asin(double x) {
    if (fabs(x) > 1.0 || isnan(x)) return NAN;
    if (x == 1.0) return 1.57079632679489661923;
    if (x == -1.0) return -1.57079632679489661923;
    return atan2(x, sqrt(1.0 - x * x));
}
double acos(double x) { return 1.57079632679489661923 - asin(x); }
double exp(double x) {
    if (isnan(x)) return NAN;
    if (x > 709.78) return INFINITY;
    if (x < -745.13) return 0.0;
    const double ln2 = 0.693147180559945309417;
    int k = (int)round(x / ln2);
    double r = x - k * ln2;
    double t = 1.0, sum = 1.0;
    for (int i = 1; i <= 20; i++) { t *= r / (double)i; sum += t; }
    if (k > 0) for (int i = 0; i < k; i++) sum *= 2.0;
    else if (k < 0) for (int i = 0; i < -k; i++) sum *= 0.5;
    return sum;
}
double log(double x) {
    if (x < 0.0 || isnan(x)) return NAN;
    if (x == 0.0) return -INFINITY;
    if (isinf(x)) return INFINITY;
    const double ln2 = 0.693147180559945309417;
    int k = 0;
    while (x >= 2.0) { x *= 0.5; k++; }
    while (x < 0.5) { x *= 2.0; k--; }
    double u = (x - 1.0) / (x + 1.0), u2 = u * u, t = u, sum = u;
    for (int i = 1; i <= 18; i++) { t *= u2; sum += t / (double)(2 * i + 1); }
    return 2.0 * sum + (double)k * ln2;
}
double log2(double x)  { return log(x) / 0.693147180559945309417; }
double log10(double x) { return log(x) / 2.302585092994045684018; }
double pow(double x, double y) {
    if (y == 0.0) return 1.0;
    if (isnan(x) || isnan(y)) return NAN;
    if (x == 1.0) return 1.0;
    double yi = trunc(y);
    if (y == yi && fabs(yi) < 1e7) {
        int64_t n = (int64_t)yi;
        bool inv = n < 0;
        uint64_t e = inv ? (uint64_t)(-n) : (uint64_t)n;
        double res = 1.0, b = x;
        while (e) { if (e & 1) res *= b; b *= b; e >>= 1; }
        return inv ? (1.0 / res) : res;
    }
    if (x == 0.0) return y > 0.0 ? 0.0 : INFINITY;
    if (x < 0.0) return NAN;
    return exp(y * log(x));
}
double cbrt(double x) {
    if (x == 0.0 || !isfinite(x)) return x;
    return x < 0.0 ? -exp(log(-x) / 3.0) : exp(log(x) / 3.0);
}
double hypot(double x, double y) {
    return sqrt(x * x + y * y);
}

long strtol(const char *s, char **endptr, int base) {
    const char *p = s;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    bool neg = false;
    if (*p == '-') { neg = true; p++; } else if (*p == '+') p++;
    if (base == 0) {
        if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) { base = 16; p += 2; }
        else if (p[0] == '0') { base = 8; p++; }
        else base = 10;
    } else if (base == 16 && p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
        p += 2;
    }
    long v = 0;
    while (*p) {
        int d = -1;
        if (*p >= '0' && *p <= '9') d = *p - '0';
        else if (*p >= 'a' && *p <= 'z') d = *p - 'a' + 10;
        else if (*p >= 'A' && *p <= 'Z') d = *p - 'A' + 10;
        if (d < 0 || d >= base) break;
        v = v * base + d;
        p++;
    }
    if (endptr) *endptr = (char *)p;
    return neg ? -v : v;
}

double strtod(const char *s, char **endptr) {
    const char *p = s;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    bool neg = false;
    if (*p == '-') { neg = true; p++; } else if (*p == '+') p++;
    if ((p[0] == 'I' || p[0] == 'i') && (p[1] == 'N' || p[1] == 'n')) {
        if (endptr) *endptr = (char *)(p + 3);
        return neg ? -INFINITY : INFINITY;
    }
    double val = 0.0;
    bool any = false;
    while (*p >= '0' && *p <= '9') { val = val * 10.0 + (*p - '0'); p++; any = true; }
    if (*p == '.') {
        p++;
        double frac = 0.1;
        while (*p >= '0' && *p <= '9') { val += (*p - '0') * frac; frac *= 0.1; p++; any = true; }
    }
    if (any && (*p == 'e' || *p == 'E')) {
        p++;
        bool eneg = false;
        if (*p == '-') { eneg = true; p++; } else if (*p == '+') p++;
        int ev = 0;
        while (*p >= '0' && *p <= '9') { ev = ev * 10 + (*p - '0'); p++; }
        val *= pow(10.0, eneg ? (double)(-ev) : (double)ev);
    }
    if (!any) { if (endptr) *endptr = (char *)s; return 0.0; }
    if (endptr) *endptr = (char *)p;
    return neg ? -val : val;
}

/* ---- Time ---- */
static int64_t duk_civil_days(int y, int m, int d) {
    y -= (m <= 2);
    int era = (y >= 0 ? y : y - 399) / 400;
    int yoe = y - era * 400;
    int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (int64_t)era * 146097 + doe - 719468;
}
time_t time(time_t *tloc) {
    int y = 2026, mo = 12, d = 5, h = 19, mi = 0, s = 0;
    if (g_duk_api && g_duk_api->rtc_fn) g_duk_api->rtc_fn(&y, &mo, &d, &h, &mi, &s);
    int64_t days = duk_civil_days(y, mo, d);
    time_t ts = days * 86400LL + (int64_t)h * 3600LL + (int64_t)mi * 60LL + (int64_t)s;
    if (tloc) *tloc = ts;
    return ts;
}
int gettimeofday(struct timeval *tv, void *tz) {
    (void)tz;
    if (!tv) return -1;
    tv->tv_sec = time(NULL);
    uint64_t ms = (g_duk_api && g_duk_api->timer_ms_fn) ? g_duk_api->timer_ms_fn() : 0;
    tv->tv_usec = (int64_t)((ms % 1000ULL) * 1000ULL);
    return 0;
}
static struct tm g_duk_tm;
struct tm *gmtime(const time_t *timep) {
    int y = 2026, mo = 12, d = 5, h = 19, mi = 0, s = 0;
    if (g_duk_api && g_duk_api->rtc_fn) g_duk_api->rtc_fn(&y, &mo, &d, &h, &mi, &s);
    (void)timep;
    g_duk_tm.tm_year = y - 1900; g_duk_tm.tm_mon = mo - 1; g_duk_tm.tm_mday = d;
    g_duk_tm.tm_hour = h; g_duk_tm.tm_min = mi; g_duk_tm.tm_sec = s;
    g_duk_tm.tm_wday = 6; g_duk_tm.tm_yday = 338; g_duk_tm.tm_isdst = 0;
    return &g_duk_tm;
}
struct tm *localtime(const time_t *timep) { return gmtime(timep); }
struct tm *gmtime_r(const time_t *timep, struct tm *result) {
    struct tm *t = gmtime(timep);
    if (result && t) *result = *t;
    return result;
}
struct tm *localtime_r(const time_t *timep, struct tm *result) {
    return gmtime_r(timep, result);
}
size_t strftime(char *s, size_t max, const char *format, const struct tm *tm) {
    (void)format;
    if (!s || max == 0 || !tm) return 0;
    return (size_t)snprintf(s, max, "%04d-%02d-%02d %02d:%02d:%02d",
                            tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday,
                            tm->tm_hour, tm->tm_min, tm->tm_sec);
}
char *strptime(const char *s, const char *format, struct tm *tm) {
    (void)s; (void)format; (void)tm;
    return NULL;
}
time_t mktime(struct tm *tm) {
    if (!tm) return 0;
    return duk_civil_days(tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday) * 86400LL +
           (int64_t)tm->tm_hour * 3600LL + (int64_t)tm->tm_min * 60LL + (int64_t)tm->tm_sec;
}
double difftime(time_t t1, time_t t0) { return (double)(t1 - t0); }

/* ---- stdio minimal formatting ---- */
int vsnprintf(char *buf, size_t sz, const char *fmt, va_list ap) {
    size_t pos = 0;
    #define PUTC(ch) do { if (buf && pos + 1 < sz) buf[pos] = (ch); pos++; } while (0)
    for (const char *p = fmt; p && *p; p++) {
        if (*p != '%') { PUTC(*p); continue; }
        p++;
        bool zero_pad = false, left = false, plus = false;
        while (*p == '0' || *p == '-' || *p == '+') {
            if (*p == '0') zero_pad = true;
            if (*p == '-') left = true;
            if (*p == '+') plus = true;
            p++;
        }
        int width = 0;
        if (*p == '*') { width = va_arg(ap, int); p++; }
        else while (*p >= '0' && *p <= '9') { width = width * 10 + (*p - '0'); p++; }
        int prec = -1;
        if (*p == '.') {
            p++; prec = 0;
            if (*p == '*') { prec = va_arg(ap, int); p++; }
            else while (*p >= '0' && *p <= '9') { prec = prec * 10 + (*p - '0'); p++; }
        }
        int lcnt = 0;
        while (*p == 'l') { lcnt++; p++; }
        if (*p == 'z' || *p == 't') { lcnt = 2; p++; }
        if (!*p) break;
        if (*p == '%') { PUTC('%'); continue; }
        if (*p == 'c') { PUTC((char)va_arg(ap, int)); continue; }
        if (*p == 's') {
            const char *s = va_arg(ap, const char *); if (!s) s = "(null)";
            int sl = (int)strlen(s);
            if (prec >= 0 && prec < sl) sl = prec;
            int pad = width > sl ? width - sl : 0;
            if (!left) for (int i = 0; i < pad; i++) PUTC(' ');
            for (int i = 0; i < sl; i++) PUTC(s[i]);
            if (left) for (int i = 0; i < pad; i++) PUTC(' ');
            continue;
        }
        if (*p == 'd' || *p == 'i' || *p == 'u' || *p == 'x' || *p == 'X' || *p == 'p') {
            bool is_signed = (*p == 'd' || *p == 'i');
            bool is_hex = (*p == 'x' || *p == 'X' || *p == 'p');
            bool upper = (*p == 'X');
            uint64_t uv = 0; bool neg = false;
            if (*p == 'p') { uv = (uint64_t)(uintptr_t)va_arg(ap, void *); }
            else if (is_signed) {
                int64_t sv = (lcnt >= 1) ? va_arg(ap, int64_t) : (int64_t)va_arg(ap, int);
                if (sv < 0) { neg = true; uv = (uint64_t)(-sv); } else uv = (uint64_t)sv;
            } else {
                uv = (lcnt >= 1) ? va_arg(ap, uint64_t) : (uint64_t)va_arg(ap, unsigned int);
            }
            char tmp[32]; int n = 0;
            uint64_t base = is_hex ? 16ULL : 10ULL;
            if (uv == 0) tmp[n++] = '0';
            else while (uv > 0) {
                int d = (int)(uv % base);
                tmp[n++] = d < 10 ? (char)('0' + d) : (char)((upper ? 'A' : 'a') + d - 10);
                uv /= base;
            }
            int pfx = neg || (is_signed && plus) ? 1 : (*p == 'p' ? 2 : 0);
            int pad = width > (n + pfx) ? width - (n + pfx) : 0;
            if (!left && !zero_pad) for (int i = 0; i < pad; i++) PUTC(' ');
            if (neg) PUTC('-'); else if (is_signed && plus) PUTC('+'); else if (*p == 'p') { PUTC('0'); PUTC('x'); }
            if (!left && zero_pad) for (int i = 0; i < pad; i++) PUTC('0');
            for (int i = n - 1; i >= 0; i--) PUTC(tmp[i]);
            if (left) for (int i = 0; i < pad; i++) PUTC(' ');
            continue;
        }
        if (*p == 'f' || *p == 'g' || *p == 'e' || *p == 'F' || *p == 'G' || *p == 'E') {
            double dv = va_arg(ap, double);
            if (isnan(dv)) { const char *s = "NaN"; while (*s) PUTC(*s++); continue; }
            if (isinf(dv)) { if (dv < 0) PUTC('-'); const char *s = "Infinity"; while (*s) PUTC(*s++); continue; }
            if (dv < 0) { PUTC('-'); dv = -dv; }
            int pr = (prec >= 0) ? prec : 6;
            if (pr > 9) pr = 9;
            double ip = floor(dv), fp = dv - ip;
            char ib[32]; int in = 0;
            uint64_t uip = (uint64_t)ip;
            if (uip == 0) ib[in++] = '0';
            else while (uip > 0 && in < 30) { ib[in++] = (char)('0' + uip % 10); uip /= 10; }
            for (int i = in - 1; i >= 0; i--) PUTC(ib[i]);
            if (pr > 0) {
                char fb[12]; int last_nz = -1;
                for (int i = 0; i < pr; i++) {
                    fp *= 10.0;
                    int d = (int)fp; if (d > 9) d = 9; if (d < 0) d = 0;
                    fp -= d;
                    fb[i] = (char)('0' + d);
                    if (d != 0) last_nz = i;
                }
                if (*p == 'g' || *p == 'G') pr = (last_nz >= 0) ? (last_nz + 1) : 0;
                if (pr > 0) {
                    PUTC('.');
                    for (int i = 0; i < pr; i++) PUTC(fb[i]);
                }
            }
            continue;
        }
    }
    if (buf && sz > 0) {
        size_t e = (pos < sz) ? pos : (sz - 1);
        buf[e] = '\0';
    }
    return (int)pos;
    #undef PUTC
}

int snprintf(char *buf, size_t sz, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); int r = vsnprintf(buf, sz, fmt, ap); va_end(ap); return r;
}
int sprintf(char *buf, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); int r = vsnprintf(buf, 4096, fmt, ap); va_end(ap); return r;
}
int sscanf(const char *str, const char *fmt, ...) {
    (void)str; (void)fmt; return 0;
}
