#ifndef NOVA_NOSP_SDK_H
#define NOVA_NOSP_SDK_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "../include/nova_nosp.h"
#include "../include/nova_arch.h"
#include "../include/nova_fat32.h"

/* Standalone PIE ELF64 App SDK for Nova OS 27500.
 * Compiled with -fvisibility=hidden -fPIE -pie -nostdlib so every global/static
 * resolves via RIP-relative addressing or R_X86_64_RELATIVE.
 */
static const NovaAppApi *g_api = NULL;

/* Satisfy GCC freestanding struct copy/zero intrinsics locally inside PIE ELF64 */
#ifndef NOVA_SDK_NO_MEM
__attribute__((visibility("hidden")))
void *memset(void *dst, int c, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    for (size_t i = 0; i < n; i++) p[i] = (uint8_t)c;
    return dst;
}
__attribute__((visibility("hidden")))
void *memcpy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst; const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0; i < n; i++) d[i] = s[i];
    return dst;
}
__attribute__((visibility("hidden")))
void *memmove(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst; const uint8_t *s = (const uint8_t *)src;
    if (d < s || d >= s + n) return memcpy(dst, src, n);
    for (size_t i = n; i > 0; i--) d[i - 1] = s[i - 1];
    return dst;
}
__attribute__((visibility("hidden")))
int memcmp(const void *a, const void *b, size_t n) {
    const uint8_t *pa = (const uint8_t *)a, *pb = (const uint8_t *)b;
    for (size_t i = 0; i < n; i++) if (pa[i] != pb[i]) return (int)pa[i] - (int)pb[i];
    return 0;
}
#else
void *memset(void *dst, int c, size_t n);
void *memcpy(void *dst, const void *src, size_t n);
void *memmove(void *dst, const void *src, size_t n);
int   memcmp(const void *a, const void *b, size_t n);
#endif

static inline bool pt_in(int px, int py, int x, int y, int w, int h) {
    return px >= x && px < x + w && py >= y && py < y + h;
}

static size_t s_len(const char *s) {
    size_t n = 0; while (s && s[n]) n++; return n;
}
static void s_copy(char *d, const char *s, size_t max) {
    size_t i = 0;
    if (max == 0) return;
    while (s && s[i] && i + 1 < max) { d[i] = s[i]; i++; }
    d[i] = '\0';
}
static void s_cat(char *d, const char *s, size_t max) {
    size_t l = s_len(d);
    size_t i = 0;
    while (s && s[i] && l + i + 1 < max) { d[l + i] = s[i]; i++; }
    d[l + i] = '\0';
}
static int s_cmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}
static void *m_set(void *dst, int c, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    for (size_t i = 0; i < n; i++) p[i] = (uint8_t)c;
    return dst;
}
static void *m_cpy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst; const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0; i < n; i++) d[i] = s[i];
    return dst;
}
static int s_atoi(const char *s) {
    int neg = 0, v = 0;
    while (*s == ' ') s++;
    if (*s == '-') { neg = 1; s++; }
    while (*s >= '0' && *s <= '9') { v = v * 10 + (*s - '0'); s++; }
    return neg ? -v : v;
}
#if defined(__i386__) && !defined(NOVA_SDK_NO_DIV64)
__attribute__((visibility("hidden")))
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
__attribute__((visibility("hidden"))) uint64_t __udivdi3(uint64_t n, uint64_t d) { return __udivmoddi4(n, d, NULL); }
__attribute__((visibility("hidden"))) uint64_t __umoddi3(uint64_t n, uint64_t d) { uint64_t r = 0; __udivmoddi4(n, d, &r); return r; }
__attribute__((visibility("hidden"))) int64_t  __divdi3(int64_t n, int64_t d) {
    int neg = ((n < 0) ^ (d < 0));
    uint64_t un = (n < 0) ? (uint64_t)(-n) : (uint64_t)n;
    uint64_t ud = (d < 0) ? (uint64_t)(-d) : (uint64_t)d;
    uint64_t q = __udivmoddi4(un, ud, NULL);
    return neg ? -(int64_t)q : (int64_t)q;
}
__attribute__((visibility("hidden"))) int64_t  __moddi3(int64_t n, int64_t d) {
    int neg = (n < 0);
    uint64_t un = (n < 0) ? (uint64_t)(-n) : (uint64_t)n;
    uint64_t ud = (d < 0) ? (uint64_t)(-d) : (uint64_t)d;
    uint64_t r = 0; __udivmoddi4(un, ud, &r);
    return neg ? -(int64_t)r : (int64_t)r;
}
__attribute__((visibility("hidden"))) int64_t  __divmoddi4(int64_t n, int64_t d, int64_t *rem) {
    int64_t q = __divdi3(n, d);
    if (rem) *rem = n - q * d;
    return q;
}
#endif

static void i_toa(int64_t v, char *buf, size_t max) {
    char tmp[32]; int n = 0, neg = (v < 0);
    uint64_t uv = neg ? (uint64_t)(-v) : (uint64_t)v;
    if (uv == 0) tmp[n++] = '0';
    else while (uv > 0) { tmp[n++] = (char)('0' + (uv % 10)); uv /= 10; }
    size_t p = 0;
    if (neg && p + 1 < max) buf[p++] = '-';
    while (n > 0 && p + 1 < max) buf[p++] = tmp[--n];
    buf[p] = '\0';
}

/* Color palette matching Nova OS 27400/27500 */
#define F12_REG      0
#define F14_REG      1
#define F14_BLD      2
#define F22_BLD      3
#define C_ACCENT     0xFF0078D4U
#define C_ACCENT_LT  0xFF3FA0EEU
#define C_BG_LT      0xFFF5F8FCU
#define C_BG_DK      0xFF151924U
#define C_CARD_LT    0xFFFFFFFFU
#define C_CARD_DK    0xFF1E2433U
#define C_TXT_LT     0xFF1A2233U
#define C_TXT_DK     0xFFECEFF6U
#define C_MUTED_LT   0xFF5A6578U
#define C_MUTED_DK   0xFF94A1B8U
#define C_BORDER_LT  0xFFD6DFECU
#define C_BORDER_DK  0xFF2D364AU

#endif
