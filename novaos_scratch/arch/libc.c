#include "nova_types.h"

void *memcpy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    while (n >= 8 && (((uintptr_t)d & 7) == ((uintptr_t)s & 7))) {
        while (n && ((uintptr_t)d & 7)) { *d++ = *s++; n--; }
        uint64_t *d8 = (uint64_t *)d;
        const uint64_t *s8 = (const uint64_t *)s;
        while (n >= 8) { *d8++ = *s8++; n -= 8; }
        d = (uint8_t *)d8;
        s = (const uint8_t *)s8;
    }
    while (n--) *d++ = *s++;
    return dst;
}

void *memmove(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    if (d < s || d >= s + n) return memcpy(dst, src, n);
    d += n; s += n;
    while (n--) *--d = *--s;
    return dst;
}

void *memset(void *dst, int c, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    uint8_t b = (uint8_t)c;
    uint64_t w = b;
    w |= w << 8; w |= w << 16; w |= w << 32;
    while (n && ((uintptr_t)d & 7)) { *d++ = b; n--; }
    uint64_t *d8 = (uint64_t *)d;
    while (n >= 8) { *d8++ = w; n -= 8; }
    d = (uint8_t *)d8;
    while (n--) *d++ = b;
    return dst;
}

int memcmp(const void *a, const void *b, size_t n) {
    const uint8_t *pa = (const uint8_t *)a;
    const uint8_t *pb = (const uint8_t *)b;
    for (size_t i = 0; i < n; i++) {
        if (pa[i] != pb[i]) return (int)pa[i] - (int)pb[i];
    }
    return 0;
}

size_t strlen(const char *s) {
    size_t n = 0;
    if (!s) return 0;
    while (s[n]) n++;
    return n;
}

int strcmp(const char *a, const char *b) {
    while (*a && (*a == *b)) { a++; b++; }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

int strncmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        unsigned char ca = (unsigned char)a[i], cb = (unsigned char)b[i];
        if (ca != cb) return (int)ca - (int)cb;
        if (ca == 0) return 0;
    }
    return 0;
}

static unsigned char lower_ch(unsigned char c) {
    return (c >= 'A' && c <= 'Z') ? (unsigned char)(c + 32) : c;
}

int strcasecmp(const char *a, const char *b) {
    while (*a && lower_ch((unsigned char)*a) == lower_ch((unsigned char)*b)) { a++; b++; }
    return (int)lower_ch((unsigned char)*a) - (int)lower_ch((unsigned char)*b);
}

int strncasecmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        unsigned char ca = lower_ch((unsigned char)a[i]);
        unsigned char cb = lower_ch((unsigned char)b[i]);
        if (ca != cb) return (int)ca - (int)cb;
        if (ca == 0) return 0;
    }
    return 0;
}

char *strcpy(char *dst, const char *src) {
    char *r = dst;
    while ((*dst++ = *src++) != 0) {}
    return r;
}

char *strncpy(char *dst, const char *src, size_t n) {
    size_t i = 0;
    for (; i < n && src[i]; i++) dst[i] = src[i];
    for (; i < n; i++) dst[i] = 0;
    return dst;
}

char *strchr(const char *s, int c) {
    unsigned char ch = (unsigned char)c;
    while (*s) {
        if ((unsigned char)*s == ch) return (char *)s;
        s++;
    }
    return ch == 0 ? (char *)s : NULL;
}

char *strrchr(const char *s, int c) {
    const char *last = NULL;
    unsigned char ch = (unsigned char)c;
    while (*s) {
        if ((unsigned char)*s == ch) last = s;
        s++;
    }
    return ch == 0 ? (char *)s : (char *)last;
}

char *strstr(const char *hay, const char *needle) {
    if (!*needle) return (char *)hay;
    size_t nl = strlen(needle);
    for (; *hay; hay++) {
        if (*hay == *needle && strncmp(hay, needle, nl) == 0) return (char *)hay;
    }
    return NULL;
}

int atoi(const char *s) {
    return (int)strtol_simple(s, NULL, 10);
}

int64_t strtol_simple(const char *s, const char **endp, int base) {
    while (*s == ' ' || *s == '\t' || *s == '\n') s++;
    int neg = 0;
    if (*s == '-') { neg = 1; s++; }
    else if (*s == '+') s++;
    if (base == 0) {
        if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) { base = 16; s += 2; }
        else base = 10;
    } else if (base == 16 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        s += 2;
    }
    int64_t v = 0;
    while (*s) {
        int d = -1;
        if (*s >= '0' && *s <= '9') d = *s - '0';
        else if (*s >= 'a' && *s <= 'f') d = 10 + (*s - 'a');
        else if (*s >= 'A' && *s <= 'F') d = 10 + (*s - 'A');
        if (d < 0 || d >= base) break;
        v = v * base + d;
        s++;
    }
    if (endp) *endp = s;
    return neg ? -v : v;
}

static void fmt_putc(char *buf, size_t sz, size_t *pos, char c) {
    if (sz > 0 && *pos + 1 < sz) buf[*pos] = c;
    (*pos)++;
}

static void fmt_uint(char *buf, size_t sz, size_t *pos, uint64_t v, int base, bool upper,
                     int width, char pad, bool is_neg) {
    char tmp[32];
    int n = 0;
    const char *digs = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    if (v == 0) tmp[n++] = '0';
    else while (v > 0) { tmp[n++] = digs[v % (uint64_t)base]; v /= (uint64_t)base; }
    int total = n + (is_neg ? 1 : 0);
    if (is_neg && pad == '0') fmt_putc(buf, sz, pos, '-');
    while (total < width) { fmt_putc(buf, sz, pos, pad); total++; }
    if (is_neg && pad != '0') fmt_putc(buf, sz, pos, '-');
    while (n > 0) fmt_putc(buf, sz, pos, tmp[--n]);
}

int vsnprintf(char *buf, size_t sz, const char *fmt, va_list ap) {
    size_t pos = 0;
    for (; *fmt; fmt++) {
        if (*fmt != '%') { fmt_putc(buf, sz, &pos, *fmt); continue; }
        fmt++;
        char pad = ' ';
        if (*fmt == '0') { pad = '0'; fmt++; }
        int width = 0;
        while (*fmt >= '0' && *fmt <= '9') { width = width * 10 + (*fmt - '0'); fmt++; }
        int prec = -1;
        if (*fmt == '.') {
            fmt++;
            prec = 0;
            if (*fmt == '*') { prec = va_arg(ap, int); fmt++; }
            else while (*fmt >= '0' && *fmt <= '9') { prec = prec * 10 + (*fmt - '0'); fmt++; }
        }
        int lng = 0;
        if (*fmt == 'l') { lng++; fmt++; if (*fmt == 'l') { lng++; fmt++; } }
        else if (*fmt == 'z') { lng = 2; fmt++; }

        switch (*fmt) {
            case 'c': {
                char c = (char)va_arg(ap, int);
                fmt_putc(buf, sz, &pos, c);
                break;
            }
            case 's': {
                const char *s = va_arg(ap, const char *);
                if (!s) s = "(null)";
                size_t len = strlen(s);
                if (prec >= 0 && (size_t)prec < len) len = (size_t)prec;
                for (size_t i = 0; i < len; i++) fmt_putc(buf, sz, &pos, s[i]);
                for (int i = (int)len; i < width; i++) fmt_putc(buf, sz, &pos, ' ');
                break;
            }
            case 'd': case 'i': {
                int64_t val = (lng == 0) ? (int64_t)va_arg(ap, int) : va_arg(ap, int64_t);
                bool neg = val < 0;
                uint64_t uv = neg ? (uint64_t)(-val) : (uint64_t)val;
                fmt_uint(buf, sz, &pos, uv, 10, false, width, pad, neg);
                break;
            }
            case 'u': {
                uint64_t val = (lng == 0) ? (uint64_t)va_arg(ap, unsigned int) : va_arg(ap, uint64_t);
                fmt_uint(buf, sz, &pos, val, 10, false, width, pad, false);
                break;
            }
            case 'x': case 'X': {
                uint64_t val = (lng == 0) ? (uint64_t)va_arg(ap, unsigned int) : va_arg(ap, uint64_t);
                fmt_uint(buf, sz, &pos, val, 16, (*fmt == 'X'), width, pad, false);
                break;
            }
            case 'p': {
                uint64_t val = (uint64_t)(uintptr_t)va_arg(ap, void *);
                fmt_putc(buf, sz, &pos, '0'); fmt_putc(buf, sz, &pos, 'x');
                fmt_uint(buf, sz, &pos, val, 16, false, width, '0', false);
                break;
            }
            case '%': fmt_putc(buf, sz, &pos, '%'); break;
            default:  fmt_putc(buf, sz, &pos, *fmt); break;
        }
    }
    if (sz > 0) {
        buf[pos < sz ? pos : sz - 1] = '\0';
    }
    return (int)pos;
}

int snprintf(char *buf, size_t sz, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int r = vsnprintf(buf, sz, fmt, ap);
    va_end(ap);
    return r;
}

void *__memcpy_chk(void *dst, const void *src, size_t len, size_t dstlen) {
    (void)dstlen;
    return memcpy(dst, src, len);
}

void *__memmove_chk(void *dst, const void *src, size_t len, size_t dstlen) {
    (void)dstlen;
    return memmove(dst, src, len);
}

void *__memset_chk(void *dst, int c, size_t len, size_t dstlen) {
    (void)dstlen;
    return memset(dst, c, len);
}

int getentropy(void *buf, size_t len) {
    uint8_t *p = (uint8_t *)buf;
    uint32_t lo, hi;
    __asm__ __volatile__("rdtsc" : "=a"(lo), "=d"(hi));
    uint64_t x = ((uint64_t)hi << 32) | lo | 0x9E3779B97F4A7C15ULL;
    for (size_t i = 0; i < len; i++) {
        x ^= x >> 12;
        x ^= x << 25;
        x ^= x >> 27;
        uint64_t r = x * 0x2545F4914F6CDD1DULL;
        p[i] = (uint8_t)(r >> ((i & 7) * 8));
    }
    return 0;
}

#ifdef __i386__
/* Freestanding 64-bit integer division helpers for 32-bit (-m32 without libgcc.a) */
uint64_t __udivmoddi4(uint64_t num, uint64_t den, uint64_t *rem_out) {
    uint64_t quot = 0, rem = 0;
    if (den == 0) {
        if (rem_out) *rem_out = 0;
        return 0;
    }
    for (int i = 63; i >= 0; i--) {
        rem = (rem << 1) | ((num >> i) & 1ULL);
        if (rem >= den) {
            rem -= den;
            quot |= (1ULL << i);
        }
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
