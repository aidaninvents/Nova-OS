#ifndef NOVA_CHROME_GFX_H
#define NOVA_CHROME_GFX_H

#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdbool.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

extern void *malloc(size_t size);
extern void *realloc(void *ptr, size_t new_size);
extern void  free(void *ptr);

/* Embedded Multi-Family TrueType Font Suite (compiled from nova_ttf_fonts.c) */
typedef struct {
    const char          *name;
    const unsigned char *reg;  unsigned int reg_len;
    const unsigned char *bld;  unsigned int bld_len;
    const unsigned char *itl;  unsigned int itl_len;
    const unsigned char *bitl; unsigned int bitl_len;
} NovaTtfFamily;
extern const NovaTtfFamily g_nova_ttf_families[];
extern const int           g_nova_ttf_family_count;

/* Free-standing stb_truetype config */
#define STBTT_STATIC
#define STBTT_malloc(x, u)  ((void)(u), malloc(x))
#define STBTT_free(x, u)    ((void)(u), free(x))
#define STBTT_assert(x)     ((void)0)
#define STBTT_ifloor(x)     ((int)floor((double)(x)))
#define STBTT_iceil(x)      ((int)ceil((double)(x)))
#define STBTT_sqrt(x)       sqrt((double)(x))
#define STBTT_pow(x, y)     pow((double)(x), (double)(y))
#define STBTT_fmod(x, y)    fmod((double)(x), (double)(y))
#define STBTT_cos(x)        cos((double)(x))
#define STBTT_acos(x)       acos((double)(x))
#define STBTT_fabs(x)       fabs((double)(x))
#define STB_TRUETYPE_IMPLEMENTATION
#include "../third_party/stb/stb_truetype.h"

/* Free-standing stb_image config (PNG, JPEG, BMP, TGA, GIF) */
#define STBI_NO_STDIO
#define STBI_NO_SIMD
#define STBI_NO_HDR
#define STBI_NO_PSD
#define STBI_NO_PNM
#define STBI_NO_PIC
#define STBI_NO_LINEAR
#define STBI_ASSERT(x)      ((void)0)
#define STBI_MALLOC(sz)     malloc(sz)
#define STBI_REALLOC(p, sz) realloc(p, sz)
#define STBI_FREE(p)        free(p)
#define STB_IMAGE_IMPLEMENTATION
#include "../third_party/stb/stb_image.h"

/* Free-standing NanoSVG helpers */
extern float sinf(float x);
extern float cosf(float x);
extern float tanf(float x);
extern float atan2f(float y, float x);
extern float powf(float b, float e);

char *strncpy(char *dst, const char *src, size_t n) {
    size_t i = 0;
    for (; i < n && src[i]; i++) dst[i] = src[i];
    for (; i < n; i++) dst[i] = '\0';
    return dst;
}

#include <stdio.h>
#ifndef SEEK_SET
#define SEEK_SET 0
#define SEEK_END 2
#endif
static inline FILE *nova_stub_fopen(const char *p, const char *m) { (void)p; (void)m; return NULL; }
static inline int   nova_stub_fseek(FILE *f, long o, int w) { (void)f; (void)o; (void)w; return -1; }
static inline long  nova_stub_ftell(FILE *f) { (void)f; return -1; }
static inline size_t nova_stub_fread(void *b, size_t s, size_t n, FILE *f) { (void)b; (void)s; (void)n; (void)f; return 0; }
static inline int   nova_stub_fclose(FILE *f) { (void)f; return 0; }
#define fopen  nova_stub_fopen
#define fseek  nova_stub_fseek
#define ftell  nova_stub_ftell
#define fread  nova_stub_fread
#define fclose nova_stub_fclose

static inline float nova_acosf(float x) {
    if (x < -1.0f) x = -1.0f;
    if (x > 1.0f)  x = 1.0f;
    return (float)acos((double)x);
}
#ifndef acosf
#define acosf nova_acosf
#endif

static int nova_hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static int nova_svg_sscanf(const char *str, const char *fmt, ...) {
    if (!str || !fmt) return 0;
    va_list ap;
    va_start(ap, fmt);
    int matched = 0;
    if (strcmp(fmt, "#%2x%2x%2x") == 0) {
        if (str[0] == '#') {
            int *r = va_arg(ap, int *);
            int *g = va_arg(ap, int *);
            int *b = va_arg(ap, int *);
            int h[6];
            bool ok = true;
            for (int i = 0; i < 6; i++) {
                h[i] = nova_hex_val(str[1 + i]);
                if (h[i] < 0) { ok = false; break; }
            }
            if (ok) {
                *r = (h[0] << 4) | h[1];
                *g = (h[2] << 4) | h[3];
                *b = (h[4] << 4) | h[5];
                matched = 3;
            }
        }
    } else if (strcmp(fmt, "#%1x%1x%1x") == 0) {
        if (str[0] == '#') {
            int *r = va_arg(ap, int *);
            int *g = va_arg(ap, int *);
            int *b = va_arg(ap, int *);
            int r0 = nova_hex_val(str[1]);
            int g0 = nova_hex_val(str[2]);
            int b0 = nova_hex_val(str[3]);
            if (r0 >= 0 && g0 >= 0 && b0 >= 0) {
                *r = r0;
                *g = g0;
                *b = b0;
                matched = 3;
            }
        }
    } else if (strcmp(fmt, "rgb(%u, %u, %u)") == 0) {
        const char *p = str;
        if ((p[0] == 'r' || p[0] == 'R') && (p[1] == 'g' || p[1] == 'G') &&
            (p[2] == 'b' || p[2] == 'B') && p[3] == '(') {
            p += 4;
            unsigned *u0 = va_arg(ap, unsigned *);
            unsigned *u1 = va_arg(ap, unsigned *);
            unsigned *u2 = va_arg(ap, unsigned *);
            unsigned *out[3] = { u0, u1, u2 };
            for (int k = 0; k < 3; k++) {
                while (*p == ' ' || *p == '\t' || *p == ',') p++;
                if (*p < '0' || *p > '9') break;
                unsigned v = 0;
                while (*p >= '0' && *p <= '9') { v = v * 10u + (unsigned)(*p - '0'); p++; }
                *out[k] = v;
                matched++;
            }
        }
    }
    va_end(ap);
    return matched;
}
#ifdef sscanf
#undef sscanf
#undef fopen
#undef fseek
#undef ftell
#undef fread
#undef fclose
#endif
#define sscanf nova_svg_sscanf

#define NANOSVG_ALL_COLOR_KEYWORDS
#define NANOSVG_IMPLEMENTATION
#include "../third_party/stb/nanosvg.h"
#define NANOSVGRAST_IMPLEMENTATION
#include "../third_party/stb/nanosvgrast.h"

#undef sscanf
#undef fopen
#undef fseek
#undef ftell
#undef fread
#undef fclose

/* ---------- UTF-8 Decoder & TrueType Glyph Atlas Cache ---------- */
static uint32_t cg_utf8_next(const char **p) {
    const uint8_t *s = (const uint8_t *)(*p);
    if (!s || !*s) return 0;
    uint8_t c0 = s[0];
    if (c0 < 0x80) {
        *p += 1;
        return c0;
    }
    if ((c0 & 0xE0) == 0xC0 && (s[1] & 0xC0) == 0x80) {
        *p += 2;
        return ((uint32_t)(c0 & 0x1F) << 6) | (uint32_t)(s[1] & 0x3F);
    }
    if ((c0 & 0xF0) == 0xE0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) {
        *p += 3;
        return ((uint32_t)(c0 & 0x0F) << 12) | ((uint32_t)(s[1] & 0x3F) << 6) | (uint32_t)(s[2] & 0x3F);
    }
    if ((c0 & 0xF8) == 0xF0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80 && (s[3] & 0xC0) == 0x80) {
        *p += 4;
        return ((uint32_t)(c0 & 0x07) << 18) | ((uint32_t)(s[1] & 0x3F) << 12) |
               ((uint32_t)(s[2] & 0x3F) << 6) | (uint32_t)(s[3] & 0x3F);
    }
    *p += 1;
    return '?';
}

#define CG_GLYPH_SLOTS 1024

typedef struct {
    uint64_t key;
    uint32_t stamp;
    int16_t  w, h, xoff, yoff, adv;
    uint8_t *alpha;
} CgGlyph;

#define CG_MAX_FAMS 12
typedef struct {
    stbtt_fontinfo info[4]; /* 0=reg, 1=bld, 2=itl, 3=bitl */
    bool           ok[4];
} CgFamSet;

static CgFamSet g_ttf_fams[CG_MAX_FAMS];
static bool     g_ttf_ready = false;
static bool     g_ttf_ok = false;
static CgGlyph  g_glyph_cache[CG_GLYPH_SLOTS];
static uint32_t g_glyph_clock = 1;

static void cg_ttf_ensure(void) {
    if (g_ttf_ready) return;
    g_ttf_ready = true;
    memset(g_ttf_fams, 0, sizeof(g_ttf_fams));
    memset(g_glyph_cache, 0, sizeof(g_glyph_cache));
    int n = g_nova_ttf_family_count;
    if (n > CG_MAX_FAMS) n = CG_MAX_FAMS;
    for (int f = 0; f < n; f++) {
        const unsigned char *ptrs[4] = {
            g_nova_ttf_families[f].reg,
            g_nova_ttf_families[f].bld,
            g_nova_ttf_families[f].itl,
            g_nova_ttf_families[f].bitl
        };
        for (int s = 0; s < 4; s++) {
            if (ptrs[s]) {
                g_ttf_fams[f].ok[s] = (stbtt_InitFont(&g_ttf_fams[f].info[s], ptrs[s], 0) != 0);
            }
        }
    }
    g_ttf_ok = (n > 0 && g_ttf_fams[0].ok[0]);
}

static uint32_t cg_clamp_sz(uint32_t font_size_px) {
    if (font_size_px < 9) return 9;
    if (font_size_px > 96) return 96;
    return font_size_px;
}

static const CgGlyph *cg_get_glyph(uint32_t cp, uint32_t sz, int32_t weight, int32_t flags) {
    cg_ttf_ensure();
    if (!g_ttf_ok) return NULL;
    uint32_t bold = (weight >= 600) ? 1u : 0u;
    uint32_t ital = ((flags & 0x1) != 0) ? 1u : 0u;
    uint32_t fam  = (uint32_t)((flags >> 4) & 0xF);
    if ((int)fam >= g_nova_ttf_family_count || !g_ttf_fams[fam].ok[0]) fam = 0;
    uint64_t key = ((uint64_t)fam << 32) | ((uint64_t)bold << 31) | ((uint64_t)ital << 30) | ((uint64_t)sz << 22) | (uint64_t)(cp & 0x3FFFFFu);

    uint32_t h = (uint32_t)((key * 2654435761ULL) & (CG_GLYPH_SLOTS - 1));
    int victim = -1;
    uint32_t oldest = 0xFFFFFFFFu;
    for (int p = 0; p < 8; p++) {
        uint32_t idx = (h + (uint32_t)p) & (CG_GLYPH_SLOTS - 1);
        CgGlyph *g = &g_glyph_cache[idx];
        if (g->key == key && g->stamp != 0) {
            g->stamp = ++g_glyph_clock;
            return g;
        }
        if (g->stamp == 0) { victim = (int)idx; break; }
        if (g->stamp < oldest) { oldest = g->stamp; victim = (int)idx; }
    }
    if (victim < 0) victim = (int)h;
    CgGlyph *dst = &g_glyph_cache[victim];
    if (dst->alpha) { free(dst->alpha); dst->alpha = NULL; }

    int slot = (bold ? 1 : 0) | (ital ? 2 : 0);
    bool synth_ital = false;
    if (!g_ttf_fams[fam].ok[slot]) {
        if (ital && g_ttf_fams[fam].ok[bold ? 1 : 0]) {
            slot = bold ? 1 : 0;
            synth_ital = true;
        } else {
            slot = 0;
            if (ital) synth_ital = true;
        }
    }
    const stbtt_fontinfo *fi = g_ttf_fams[fam].ok[slot] ? &g_ttf_fams[fam].info[slot] : &g_ttf_fams[0].info[0];
    const stbtt_fontinfo *src_fi = (stbtt_FindGlyphIndex(fi, (int)cp) != 0) ? fi
                                  : ((bold && g_ttf_fams[0].ok[1] && stbtt_FindGlyphIndex(&g_ttf_fams[0].info[1], (int)cp) != 0)
                                     ? &g_ttf_fams[0].info[1] : &g_ttf_fams[0].info[0]);
    float scale = stbtt_ScaleForPixelHeight(src_fi, (float)sz);

    int adv = 0, lsb = 0;
    stbtt_GetCodepointHMetrics(src_fi, (int)cp, &adv, &lsb);
    int w = 0, hgt = 0, xoff = 0, yoff = 0;
    unsigned char *bmp = stbtt_GetCodepointBitmap(src_fi, scale, scale, (int)cp, &w, &hgt, &xoff, &yoff);

    /* Apply synthetic oblique shear (+12 deg) only if family lacks a real italic font */
    if (synth_ital && bmp && w > 0 && hgt > 0) {
        int extra = (hgt + 4) / 4;
        int sw = w + extra;
        uint8_t *sh = (uint8_t *)calloc((size_t)sw * (size_t)hgt, 1);
        if (sh) {
            for (int ry = 0; ry < hgt; ry++) {
                int shift = (hgt - 1 - ry) / 4;
                for (int rx = 0; rx < w; rx++) {
                    if (rx + shift < sw) sh[ry * sw + rx + shift] = bmp[ry * w + rx];
                }
            }
            stbtt_FreeBitmap(bmp, NULL);
            bmp = sh;
            w = sw;
        }
    }

    dst->key = key;
    dst->stamp = ++g_glyph_clock;
    dst->w = (int16_t)w;
    dst->h = (int16_t)hgt;
    dst->xoff = (int16_t)xoff;
    dst->yoff = (int16_t)yoff;
    int px_adv = (int)(adv * scale + 0.5f);
    if (px_adv <= 0 && cp == ' ') px_adv = (int)(sz * 0.30f + 0.5f);
    dst->adv = (int16_t)px_adv;
    if (bmp && w > 0 && hgt > 0) {
        size_t bytes = (size_t)w * (size_t)hgt;
        dst->alpha = (uint8_t *)malloc(bytes);
        if (dst->alpha) memcpy(dst->alpha, bmp, bytes);
        if (synth_ital) free(bmp);
        else stbtt_FreeBitmap(bmp, NULL);
    } else {
        if (bmp) {
            if (synth_ital) free(bmp);
            else stbtt_FreeBitmap(bmp, NULL);
        }
        dst->alpha = NULL;
    }
    return dst;
}

static int32_t cg_measure_text_ttf(const char *text, uint32_t font_size_px, int32_t weight, int32_t italic) {
    if (!text || !*text) return 0;
    cg_ttf_ensure();
    if (!g_ttf_ok) return -1;
    uint32_t sz = cg_clamp_sz(font_size_px);
    const char *p = text;
    int32_t pen = 0;
    while (*p) {
        uint32_t cp = cg_utf8_next(&p);
        if (!cp) break;
        const CgGlyph *g = cg_get_glyph(cp, sz, weight, italic);
        if (g) pen += g->adv;
    }
    return pen;
}

static bool cg_draw_text_ttf(int32_t vx, int32_t vy, int32_t vw, int32_t vh,
                             int32_t sx, int32_t sy, const char *text, uint32_t argb,
                             uint32_t font_size_px, int32_t weight, int32_t italic) {
    if (!g_api || !g_api->draw_argb_fn || !text || !*text) return false;
    cg_ttf_ensure();
    if (!g_ttf_ok) return false;
    uint32_t sz = cg_clamp_sz(font_size_px);
    int baseline_off = (int)((sz * 93u + 50u) / 100u);
    int ascent_px = baseline_off;
    int descent_px = (int)((sz * 24u + 50u) / 100u);
    if (descent_px < 3) descent_px = 3;
    int line_h = ascent_px + descent_px + 2;
    if (sy + line_h < vy - 4 || sy > vy + vh + 4) return true;

    int32_t total_w = cg_measure_text_ttf(text, sz, weight, italic) + 8;
    if (total_w <= 0) return true;
    if (total_w > 1920) total_w = 1920;
    if (sx + total_w <= vx || sx >= vx + vw) return true;

    size_t npx = (size_t)total_w * (size_t)line_h;
    uint32_t *strip = (uint32_t *)calloc(npx, sizeof(uint32_t));
    if (!strip) return false;

    uint32_t base_a = (argb >> 24) & 0xFFu;
    uint32_t rgb    = argb & 0x00FFFFFFu;

    const char *p = text;
    int32_t pen = 2;
    while (*p) {
        uint32_t cp = cg_utf8_next(&p);
        if (!cp) break;
        const CgGlyph *g = cg_get_glyph(cp, sz, weight, italic);
        if (!g) continue;
        if (g->alpha && g->w > 0 && g->h > 0) {
            int gx0 = pen + g->xoff;
            int gy0 = baseline_off + g->yoff;
            for (int ry = 0; ry < g->h; ry++) {
                int dy = gy0 + ry;
                if (dy < 0 || dy >= line_h) continue;
                uint32_t *row = strip + (size_t)dy * (size_t)total_w;
                const uint8_t *arow = g->alpha + (size_t)ry * (size_t)g->w;
                for (int rx = 0; rx < g->w; rx++) {
                    int dx = gx0 + rx;
                    if (dx < 0 || dx >= total_w) continue;
                    uint32_t ga = (arow[rx] * base_a) / 255u;
                    if (ga == 0) continue;
                    uint32_t prev_a = (row[dx] >> 24) & 0xFFu;
                    uint32_t na = prev_a + ga;
                    if (na > 255u) na = 255u;
                    row[dx] = (na << 24) | rgb;
                }
            }
        }
        pen += g->adv;
        if (pen >= total_w - 4) break;
    }
    g_api->draw_argb_fn(sx - 2, sy, total_w, line_h, strip);
    free(strip);
    return true;
}

/* ---------- Anti-Aliased SDF Rounded Rectangles & Borders ---------- */
static uint8_t cg_rrect_cov(int px, int py, int w, int h, int rtl, int rtr, int rbr, int rbl) {
    float r = 0.0f, dx = 0.0f, dy = 0.0f;
    float fx = (float)px + 0.5f;
    float fy = (float)py + 0.5f;
    if (rtl > 0 && px < rtl && py < rtl) {
        r = (float)rtl; dx = r - fx; dy = r - fy;
    } else if (rtr > 0 && px >= w - rtr && py < rtr) {
        r = (float)rtr; dx = fx - (float)(w - rtr); dy = r - fy;
    } else if (rbr > 0 && px >= w - rbr && py >= h - rbr) {
        r = (float)rbr; dx = fx - (float)(w - rbr); dy = fy - (float)(h - rbr);
    } else if (rbl > 0 && px < rbl && py >= h - rbl) {
        r = (float)rbl; dx = r - fx; dy = fy - (float)(h - rbl);
    } else {
        return 255u;
    }
    float dist = (float)sqrt((double)(dx * dx + dy * dy));
    if (dist <= r - 0.5f) return 255u;
    if (dist >= r + 0.5f) return 0u;
    int a = (int)((r + 0.5f - dist) * 255.0f);
    if (a < 0) a = 0;
    if (a > 255) a = 255;
    return (uint8_t)a;
}

static void cg_clamp_radii(int w, int h, int *rtl, int *rtr, int *rbr, int *rbl) {
    int maxr = (w < h ? w : h) / 2;
    if (*rtl < 0) *rtl = 0;
    if (*rtl > maxr) *rtl = maxr;
    if (*rtr < 0) *rtr = 0;
    if (*rtr > maxr) *rtr = maxr;
    if (*rbr < 0) *rbr = 0;
    if (*rbr > maxr) *rbr = maxr;
    if (*rbl < 0) *rbl = 0;
    if (*rbl > maxr) *rbl = maxr;
}

static void cg_draw_rect_r(int32_t vx, int32_t vy, int32_t vw, int32_t vh,
                           int32_t sx, int32_t sy, int32_t w, int32_t h,
                           int32_t rtl, int32_t rtr, int32_t rbr, int32_t rbl, uint32_t argb) {
    if (!g_api || (argb >> 24) == 0 || w <= 0 || h <= 0) return;
    if (sx + w <= vx || sx >= vx + vw || sy + h <= vy || sy >= vy + vh) return;

    cg_clamp_radii(w, h, &rtl, &rtr, &rbr, &rbl);
    if (rtl == 0 && rtr == 0 && rbr == 0 && rbl == 0 && (argb >> 24) == 0xFFu && g_api->fill_rect_fn) {
        g_api->fill_rect_fn(sx, sy, w, h, argb);
        return;
    }
    if (!g_api->draw_argb_fn || w > 2000) {
        if (g_api->fill_rrect_fn) g_api->fill_rrect_fn(sx, sy, w, h, rtl, argb);
        return;
    }
    int strip_h = 64;
    uint32_t *buf = (uint32_t *)malloc((size_t)w * (size_t)strip_h * 4u);
    if (!buf) {
        if (g_api->fill_rrect_fn) g_api->fill_rrect_fn(sx, sy, w, h, rtl, argb);
        return;
    }
    uint32_t base_a = (argb >> 24) & 0xFFu;
    uint32_t rgb = argb & 0x00FFFFFFu;
    for (int y0 = 0; y0 < h; y0 += strip_h) {
        int ch = (y0 + strip_h <= h) ? strip_h : (h - y0);
        if (sy + y0 + ch <= vy || sy + y0 >= vy + vh) continue;
        for (int ry = 0; ry < ch; ry++) {
            int py = y0 + ry;
            uint32_t *row = buf + (size_t)ry * (size_t)w;
            for (int px = 0; px < w; px++) {
                uint8_t cov = cg_rrect_cov(px, py, w, h, rtl, rtr, rbr, rbl);
                if (cov == 0) { row[px] = 0; continue; }
                uint32_t a = (cov == 255u) ? base_a : ((cov * base_a) / 255u);
                row[px] = (a << 24) | rgb;
            }
        }
        g_api->draw_argb_fn(sx, sy + y0, w, ch, buf);
    }
    free(buf);
}

static void cg_draw_border_r(int32_t vx, int32_t vy, int32_t vw, int32_t vh,
                             int32_t sx, int32_t sy, int32_t w, int32_t h,
                             int32_t bt, int32_t bb, int32_t bl, int32_t br,
                             int32_t rtl, int32_t rtr, int32_t rbr, int32_t rbl,
                             uint32_t c_top, uint32_t c_bot, uint32_t c_left, uint32_t c_right) {
    if (!g_api || w <= 0 || h <= 0) return;
    if (sx + w <= vx || sx >= vx + vw || sy + h <= vy || sy >= vy + vh) return;

    cg_clamp_radii(w, h, &rtl, &rtr, &rbr, &rbl);
    if (rtl == 0 && rtr == 0 && rbr == 0 && rbl == 0) {
        if (bt > 0 && (c_top >> 24) > 0)   cg_draw_rect_r(vx, vy, vw, vh, sx, sy, w, bt, 0,0,0,0, c_top);
        if (bb > 0 && (c_bot >> 24) > 0)   cg_draw_rect_r(vx, vy, vw, vh, sx, sy + h - bb, w, bb, 0,0,0,0, c_bot);
        if (bl > 0 && (c_left >> 24) > 0)  cg_draw_rect_r(vx, vy, vw, vh, sx, sy, bl, h, 0,0,0,0, c_left);
        if (br > 0 && (c_right >> 24) > 0) cg_draw_rect_r(vx, vy, vw, vh, sx + w - br, sy, br, h, 0,0,0,0, c_right);
        return;
    }
    if (!g_api->draw_argb_fn || w > 2000) return;

    int iw = w - bl - br;
    int ih = h - bt - bb;
    int irtl = rtl > bl ? rtl - bl : 0; if (irtl > 0 && bt > bl) irtl = rtl > bt ? rtl - bt : 0;
    int irtr = rtr > br ? rtr - br : 0; if (irtr > 0 && bt > br) irtr = rtr > bt ? rtr - bt : 0;
    int irbr = rbr > br ? rbr - br : 0; if (irbr > 0 && bb > br) irbr = rbr > bb ? rbr - bb : 0;
    int irbl = rbl > bl ? rbl - bl : 0; if (irbl > 0 && bb > bl) irbl = rbl > bb ? rbl - bb : 0;

    int strip_h = 64;
    uint32_t *buf = (uint32_t *)malloc((size_t)w * (size_t)strip_h * 4u);
    if (!buf) return;
    for (int y0 = 0; y0 < h; y0 += strip_h) {
        int ch = (y0 + strip_h <= h) ? strip_h : (h - y0);
        if (sy + y0 + ch <= vy || sy + y0 >= vy + vh) continue;
        for (int ry = 0; ry < ch; ry++) {
            int py = y0 + ry;
            uint32_t *row = buf + (size_t)ry * (size_t)w;
            for (int px = 0; px < w; px++) {
                uint8_t out_c = cg_rrect_cov(px, py, w, h, rtl, rtr, rbr, rbl);
                if (out_c == 0) { row[px] = 0; continue; }
                uint8_t in_c = 0;
                if (iw > 0 && ih > 0 && px >= bl && px < w - br && py >= bt && py < h - bb) {
                    in_c = cg_rrect_cov(px - bl, py - bt, iw, ih, irtl, irtr, irbr, irbl);
                }
                if (in_c == 255u) { row[px] = 0; continue; }
                int ring = (int)out_c - (int)in_c;
                if (ring <= 0) { row[px] = 0; continue; }
                uint32_t col = c_top;
                if (px < bl) col = c_left;
                else if (px >= w - br) col = c_right;
                else if (py >= h - bb) col = c_bot;
                uint32_t base_a = (col >> 24) & 0xFFu;
                if (base_a == 0) { row[px] = 0; continue; }
                uint32_t a = ((uint32_t)ring * base_a) / 255u;
                row[px] = (a << 24) | (col & 0x00FFFFFFu);
            }
        }
        g_api->draw_argb_fn(sx, sy + y0, w, ch, buf);
    }
    free(buf);
}

/* ---------- Image Decoding (PNG, JPEG, GIF, BMP, TGA, SVG + data: URIs) ---------- */
static int cg_b64_val(uint8_t c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

static uint8_t *cg_decode_base64(const char *src, size_t *out_len) {
    size_t slen = strlen(src);
    uint8_t *out = (uint8_t *)malloc((slen * 3u) / 4u + 4u);
    if (!out) return NULL;
    size_t olen = 0;
    uint32_t acc = 0;
    int bits = 0;
    for (size_t i = 0; i < slen; i++) {
        uint8_t c = (uint8_t)src[i];
        if (c == '=') break;
        int v = cg_b64_val(c);
        if (v < 0) continue;
        acc = (acc << 6) | (uint32_t)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out[olen++] = (uint8_t)((acc >> bits) & 0xFFu);
        }
    }
    if (out_len) *out_len = olen;
    return out;
}

static uint32_t *cg_rgba_to_argb_copy(const uint8_t *rgba, int w, int h) {
    size_t npx = (size_t)w * (size_t)h;
    uint32_t *argb = (uint32_t *)malloc(npx * 4u);
    if (!argb) return NULL;
    for (size_t i = 0; i < npx; i++) {
        const uint8_t *p = rgba + i * 4u;
        argb[i] = ((uint32_t)p[3] << 24) | ((uint32_t)p[0] << 16) |
                  ((uint32_t)p[1] << 8)  | (uint32_t)p[2];
    }
    return argb;
}

static uint32_t *cg_decode_svg_bytes(const char *svg_text, size_t len, int32_t *out_w, int32_t *out_h) {
    char *copy = (char *)malloc(len + 1u);
    if (!copy) return NULL;
    memcpy(copy, svg_text, len);
    copy[len] = '\0';
    NSVGimage *img = nsvgParse(copy, "px", 96.0f);
    free(copy);
    if (!img) return NULL;

    int w = (int)(img->width + 0.5f);
    int h = (int)(img->height + 0.5f);
    if (w <= 0) w = 64;
    if (h <= 0) h = 64;
    float scale = 1.0f;
    if (w > 800 || h > 600) {
        float sx = 800.0f / (float)w;
        float sy = 600.0f / (float)h;
        scale = sx < sy ? sx : sy;
        w = (int)((float)w * scale);
        h = (int)((float)h * scale);
    }
    if (w < 1) w = 1;
    if (h < 1) h = 1;

    NSVGrasterizer *rast = nsvgCreateRasterizer();
    if (!rast) { nsvgDelete(img); return NULL; }
    uint8_t *rgba = (uint8_t *)calloc((size_t)w * (size_t)h, 4u);
    if (!rgba) { nsvgDeleteRasterizer(rast); nsvgDelete(img); return NULL; }

    nsvgRasterize(rast, img, 0.0f, 0.0f, scale, rgba, w, h, w * 4);
    nsvgDeleteRasterizer(rast);
    nsvgDelete(img);

    uint32_t *argb = cg_rgba_to_argb_copy(rgba, w, h);
    free(rgba);
    if (argb) {
        if (out_w) *out_w = w;
        if (out_h) *out_h = h;
    }
    return argb;
}

static bool cg_looks_like_svg(const uint8_t *raw, size_t sz, const char *url) {
    if (url && strstr(url, ".svg")) return true;
    size_t scan = sz < 256 ? sz : 256;
    for (size_t i = 0; i + 4 <= scan; i++) {
        if ((raw[i] == '<') &&
            (raw[i + 1] == 's' || raw[i + 1] == 'S') &&
            (raw[i + 2] == 'v' || raw[i + 2] == 'V') &&
            (raw[i + 3] == 'g' || raw[i + 3] == 'G')) {
            return true;
        }
    }
    return false;
}

static uint32_t *cg_decode_image_bytes(const uint8_t *raw, size_t sz, const char *hint_url,
                                       int32_t *out_w, int32_t *out_h) {
    if (!raw || sz < 8) return NULL;
    if (cg_looks_like_svg(raw, sz, hint_url)) {
        uint32_t *svg = cg_decode_svg_bytes((const char *)raw, sz, out_w, out_h);
        if (svg) return svg;
    }
    int iw = 0, ih = 0, comp = 0;
    stbi_uc *rgba = stbi_load_from_memory(raw, (int)sz, &iw, &ih, &comp, 4);
    if (rgba && iw > 0 && ih > 0 && iw <= 2048 && ih <= 2048) {
        uint32_t *argb = cg_rgba_to_argb_copy(rgba, iw, ih);
        stbi_image_free(rgba);
        if (argb) {
            if (out_w) *out_w = iw;
            if (out_h) *out_h = ih;
            return argb;
        }
    } else if (rgba) {
        stbi_image_free(rgba);
    }
    /* Kernel NanoJPEG fallback if needed */
    if (g_api && g_api->decode_jpg_fn) {
        int kw = 0, kh = 0;
        uint32_t *kpx = g_api->decode_jpg_fn(raw, sz, &kw, &kh);
        if (kpx && kw > 0 && kh > 0 && kw <= 1600 && kh <= 1200) {
            size_t pb = (size_t)kw * (size_t)kh * 4u;
            uint32_t *upx = (uint32_t *)malloc(pb);
            if (upx) {
                memcpy(upx, kpx, pb);
                g_api->free_fn(kpx);
                if (out_w) *out_w = kw;
                if (out_h) *out_h = kh;
                return upx;
            }
        }
        if (kpx) g_api->free_fn(kpx);
    }
    return NULL;
}

static uint32_t *cg_decode_data_uri(const char *uri, int32_t *out_w, int32_t *out_h) {
    if (!uri || strncmp(uri, "data:", 5) != 0) return NULL;
    const char *comma = strchr(uri + 5, ',');
    if (!comma) return NULL;
    bool is_b64 = false;
    bool is_svg = false;
    for (const char *p = uri + 5; p < comma; p++) {
        if (strncasecmp(p, ";base64", 7) == 0) is_b64 = true;
        if (strncasecmp(p, "svg", 3) == 0) is_svg = true;
    }
    const char *payload = comma + 1;
    if (is_b64) {
        size_t blen = 0;
        uint8_t *raw = cg_decode_base64(payload, &blen);
        if (!raw) return NULL;
        uint32_t *res = cg_decode_image_bytes(raw, blen, is_svg ? ".svg" : "", out_w, out_h);
        free(raw);
        return res;
    }
    /* URL percent-decoded inline text (primarily inline data:image/svg+xml,<svg...>) */
    size_t plen = strlen(payload);
    char *dec = (char *)malloc(plen + 1u);
    if (!dec) return NULL;
    size_t j = 0;
    for (size_t i = 0; i < plen; i++) {
        if (payload[i] == '%' && i + 2 < plen) {
            int h1 = nova_hex_val(payload[i + 1]);
            int h2 = nova_hex_val(payload[i + 2]);
            if (h1 >= 0 && h2 >= 0) {
                dec[j++] = (char)((h1 << 4) | h2);
                i += 2;
                continue;
            }
        }
        dec[j++] = payload[i];
    }
    dec[j] = '\0';
    uint32_t *res = cg_decode_image_bytes((const uint8_t *)dec, j, is_svg ? ".svg" : "", out_w, out_h);
    free(dec);
    return res;
}

#endif
