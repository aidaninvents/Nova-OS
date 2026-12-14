#include "nova_gfx.h"
#include "nova_fat32.h"
#include "nova_arch.h"

/* Generated font & asset tables */
typedef struct {
    uint32_t cp;
    uint32_t offset;
    uint8_t  w, h;
    int8_t   xoff, yoff;
    uint8_t  adv;
} NovaGlyph;

typedef struct {
    int line_h, ascent;
    int count;
    const NovaGlyph *glyphs;
    const uint8_t   *bitmap;
} NovaFont;

extern const NovaFont g_font_f12_reg;
extern const NovaFont g_font_f14_reg;
extern const NovaFont g_font_f14_bld;
extern const NovaFont g_font_f22_bld;

typedef struct {
    const char *id;
    int w56, h56; const uint8_t *rle56; uint32_t sz56;
    int w28, h28; const uint8_t *rle28; uint32_t sz28;
} NovaIconAsset;

extern const uint8_t *g_wp_light_jpg; extern const uint32_t g_wp_light_jpg_len;
extern const uint8_t *g_wp_dark_jpg;  extern const uint32_t g_wp_dark_jpg_len;
extern const uint8_t *g_start_light_rle; extern const uint32_t g_start_light_rle_len; extern const int g_start_light_sz;
extern const uint8_t *g_start_dark_rle;  extern const uint32_t g_start_dark_rle_len;  extern const int g_start_dark_sz;
extern const uint8_t *g_nova_logo_rle;   extern const uint32_t g_nova_logo_rle_len;   extern const int g_nova_logo_sz;
extern const uint8_t *g_nova_emblem_bg_rle; extern const uint32_t g_nova_emblem_bg_rle_len; extern const int g_nova_emblem_bg_sz;
extern const uint8_t *g_nova_wordmark_rle;  extern const uint32_t g_nova_wordmark_rle_len;  extern const int g_nova_wordmark_w; extern const int g_nova_wordmark_h;
extern const NovaIconAsset g_icon_assets[];
extern const int g_icon_asset_count;

/* Boot splash assets reused directly from novaos2/native/novaos_boot_assets.h */
#include "../../novaos2/native/novaos_boot_assets.h"

static NovaBootInfo *g_bi = NULL;
static uint32_t *g_bb = NULL;
static int g_w = 1280, g_h = 800;

typedef struct { int x0, y0, x1, y1; } ClipRect;
static ClipRect g_clip_stk[8];
static int g_clip_sp = 0;

static NovaImg g_wp_l_raw = {0}, g_wp_d_raw = {0};
static NovaImg g_wp_l_scr = {0}, g_wp_d_scr = {0};
static NovaImg g_start_l = {0}, g_start_d = {0}, g_logo = {0};
static NovaImg g_emblem_bg = {0}, g_wordmark = {0};
static NovaImg g_ico56[48], g_ico28[48];
static int g_ico_decoded = 0;

static void decode_rle_to_img(const uint8_t *rle, uint32_t rle_len, int w, int h, NovaImg *out) {
    out->w = w; out->h = h;
    out->argb = malloc((size_t)w * (size_t)h * 4U);
    if (!out->argb) return;
    size_t max_px = (size_t)w * (size_t)h, px = 0;
    for (uint32_t i = 0; i + 4 < rle_len && px < max_px; i += 5) {
        uint8_t cnt = rle[i];
        uint32_t argb = ((uint32_t)rle[i+4] << 24) | ((uint32_t)rle[i+3] << 16) |
                        ((uint32_t)rle[i+2] << 8)  | (uint32_t)rle[i+1];
        for (int k = 0; k < cnt && px < max_px; k++) out->argb[px++] = argb;
    }
    while (px < max_px) out->argb[px++] = 0;
}

static void decode_boot_rle_to_img(const uint8_t *rle, size_t rle_len, int w, int h, NovaImg *out) {
    /* novaos_boot_assets g_logo_rle uses [cnt, r, g, b] with (0,0,0) background */
    out->w = w; out->h = h;
    out->argb = malloc((size_t)w * (size_t)h * 4U);
    if (!out->argb) return;
    size_t max_px = (size_t)w * (size_t)h, px = 0;
    for (size_t i = 0; i + 3 < rle_len && px < max_px; i += 4) {
        uint8_t cnt = rle[i], r = rle[i+1], g = rle[i+2], b = rle[i+3];
        uint8_t a = (r == 0 && g == 0 && b == 0) ? 0 : 255;
        uint32_t argb = ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        for (uint8_t k = 0; k < cnt && px < max_px; k++) out->argb[px++] = argb;
    }
    while (px < max_px) out->argb[px++] = 0;
}

static void ensure_wallpapers_scaled(void) {
    if (!g_wp_l_raw.argb) g_wp_l_raw.argb = jpeg_decode_argb(g_wp_light_jpg, g_wp_light_jpg_len, &g_wp_l_raw.w, &g_wp_l_raw.h);
    if (!g_wp_d_raw.argb) g_wp_d_raw.argb = jpeg_decode_argb(g_wp_dark_jpg, g_wp_dark_jpg_len, &g_wp_d_raw.w, &g_wp_d_raw.h);
    if (g_wp_l_raw.argb && (g_wp_l_scr.w != g_w || g_wp_l_scr.h != g_h)) {
        free(g_wp_l_scr.argb);
        g_wp_l_scr.argb = img_scale_bilinear(g_wp_l_raw.argb, g_wp_l_raw.w, g_wp_l_raw.h, g_w, g_h);
        g_wp_l_scr.w = g_w; g_wp_l_scr.h = g_h;
    }
    if (g_wp_d_raw.argb && (g_wp_d_scr.w != g_w || g_wp_d_scr.h != g_h)) {
        free(g_wp_d_scr.argb);
        g_wp_d_scr.argb = img_scale_bilinear(g_wp_d_raw.argb, g_wp_d_raw.w, g_wp_d_raw.h, g_w, g_h);
        g_wp_d_scr.w = g_w; g_wp_d_scr.h = g_h;
    }
}

void gfx_init(NovaBootInfo *bi) {
    g_bi = bi;
    g_w = (bi && bi->fb_width > 0) ? (int)bi->fb_width : 1280;
    g_h = (bi && bi->fb_height > 0) ? (int)bi->fb_height : 800;
    g_bb = malloc((size_t)g_w * (size_t)g_h * 4U);
    g_clip_stk[0] = (ClipRect){0, 0, g_w, g_h};
    g_clip_sp = 0;

    if (!g_ico_decoded) {
        decode_rle_to_img(g_start_light_rle, g_start_light_rle_len, g_start_light_sz, g_start_light_sz, &g_start_l);
        decode_rle_to_img(g_start_dark_rle, g_start_dark_rle_len, g_start_dark_sz, g_start_dark_sz, &g_start_d);
        decode_rle_to_img(g_nova_logo_rle, g_nova_logo_rle_len, g_nova_logo_sz, g_nova_logo_sz, &g_logo);
        decode_rle_to_img(g_nova_emblem_bg_rle, g_nova_emblem_bg_rle_len, g_nova_emblem_bg_sz, g_nova_emblem_bg_sz, &g_emblem_bg);
        decode_rle_to_img(g_nova_wordmark_rle, g_nova_wordmark_rle_len, g_nova_wordmark_w, g_nova_wordmark_h, &g_wordmark);
        int cnt = (g_icon_asset_count > 48) ? 48 : g_icon_asset_count;
        for (int i = 0; i < cnt; i++) {
            decode_rle_to_img(g_icon_assets[i].rle56, g_icon_assets[i].sz56, 56, 56, &g_ico56[i]);
            decode_rle_to_img(g_icon_assets[i].rle28, g_icon_assets[i].sz28, 28, 28, &g_ico28[i]);
        }
        g_ico_decoded = cnt;
    }
}

void gfx_resize(NovaBootInfo *bi) {
    g_bi = bi;
    g_w = (int)bi->fb_width;
    g_h = (int)bi->fb_height;
    free(g_bb);
    g_bb = malloc((size_t)g_w * (size_t)g_h * 4U);
    g_clip_stk[0] = (ClipRect){0, 0, g_w, g_h};
    g_clip_sp = 0;
    ensure_wallpapers_scaled();
}

int gfx_w(void) { return g_w; }
int gfx_h(void) { return g_h; }
uint32_t *gfx_backbuf(void) { return g_bb; }

static inline ClipRect cur_clip(void) { return g_clip_stk[g_clip_sp]; }

void gfx_clip_push(int x, int y, int w, int h) {
    if (g_clip_sp >= 7) return;
    ClipRect c = cur_clip();
    ClipRect n = { MAX(c.x0, x), MAX(c.y0, y), MIN(c.x1, x + w), MIN(c.y1, y + h) };
    g_clip_stk[++g_clip_sp] = n;
}
void gfx_clip_pop(void) {
    if (g_clip_sp > 0) g_clip_sp--;
}

static inline uint32_t alpha_blend(uint32_t dst, uint32_t src) {
    uint32_t a = src >> 24;
    if (a == 255) return src;
    if (a == 0) return dst;
    uint32_t ia = 255U - a;
    uint32_t r = (((src >> 16) & 0xFF) * a + ((dst >> 16) & 0xFF) * ia) / 255U;
    uint32_t g = (((src >> 8) & 0xFF) * a + ((dst >> 8) & 0xFF) * ia) / 255U;
    uint32_t b = ((src & 0xFF) * a + (dst & 0xFF) * ia) / 255U;
    return 0xFF000000U | (r << 16) | (g << 8) | b;
}

void gfx_blend_pixel(int x, int y, uint32_t argb) {
    ClipRect c = cur_clip();
    if (x < c.x0 || x >= c.x1 || y < c.y0 || y >= c.y1) return;
    uint32_t *p = &g_bb[(size_t)y * g_w + x];
    *p = alpha_blend(*p, argb);
}

void gfx_clear(uint32_t color) {
    uint32_t opaque = color | 0xFF000000U;
    size_t n = (size_t)g_w * (size_t)g_h;
    for (size_t i = 0; i < n; i++) g_bb[i] = opaque;
}

void gfx_fill_rect(int x, int y, int w, int h, uint32_t color) {
    ClipRect c = cur_clip();
    int x0 = MAX(c.x0, x), y0 = MAX(c.y0, y);
    int x1 = MIN(c.x1, x + w), y1 = MIN(c.y1, y + h);
    uint32_t opaque = color | 0xFF000000U;
    for (int py = y0; py < y1; py++) {
        uint32_t *row = g_bb + (size_t)py * g_w;
        for (int px = x0; px < x1; px++) row[px] = opaque;
    }
}

void gfx_fill_rect_alpha(int x, int y, int w, int h, uint32_t argb) {
    if ((argb >> 24) == 255) { gfx_fill_rect(x, y, w, h, argb); return; }
    if ((argb >> 24) == 0) return;
    ClipRect c = cur_clip();
    int x0 = MAX(c.x0, x), y0 = MAX(c.y0, y);
    int x1 = MIN(c.x1, x + w), y1 = MIN(c.y1, y + h);
    for (int py = y0; py < y1; py++) {
        uint32_t *row = g_bb + (size_t)py * g_w;
        for (int px = x0; px < x1; px++) row[px] = alpha_blend(row[px], argb);
    }
}

void gfx_stroke_rect(int x, int y, int w, int h, uint32_t color) {
    gfx_fill_rect_alpha(x, y, w, 1, color);
    gfx_fill_rect_alpha(x, y + h - 1, w, 1, color);
    gfx_fill_rect_alpha(x, y, 1, h, color);
    gfx_fill_rect_alpha(x + w - 1, y, 1, h, color);
}

void gfx_fill_round_rect_ex(int x, int y, int w, int h, int r_top, int r_bot, uint32_t argb) {
    if (w <= 0 || h <= 0) return;
    uint32_t base_a = argb >> 24;
    if (base_a == 0) return;
    ClipRect c = cur_clip();
    int x0 = MAX(c.x0, x), y0 = MAX(c.y0, y);
    int x1 = MIN(c.x1, x + w), y1 = MIN(c.y1, y + h);
    for (int py = y0; py < y1; py++) {
        int dy = py - y;
        int r = (dy < r_top) ? r_top : ((h - 1 - dy < r_bot) ? r_bot : 0);
        if (r == 0) {
            uint32_t *row = g_bb + (size_t)py * g_w;
            for (int px = x0; px < x1; px++) row[px] = (base_a == 255) ? argb : alpha_blend(row[px], argb);
        } else {
            int cy = (dy < r) ? r : (h - 1 - r);
            int dyc = dy - cy;
            uint32_t *row = g_bb + (size_t)py * g_w;
            for (int px = x0; px < x1; px++) {
                int dx = px - x;
                if (dx >= r && dx <= w - 1 - r) {
                    row[px] = (base_a == 255) ? argb : alpha_blend(row[px], argb);
                } else {
                    int cx = (dx < r) ? r : (w - 1 - r);
                    int dxc = dx - cx;
                    int d2 = dxc * dxc + dyc * dyc;
                    if (d2 <= (r - 1) * (r - 1)) {
                        row[px] = (base_a == 255) ? argb : alpha_blend(row[px], argb);
                    } else if (d2 < (r + 1) * (r + 1)) {
                        int cov = ((r + 1) * (r + 1) - d2) * 255 / ((r + 1) * (r + 1) - (r - 1) * (r - 1));
                        if (cov < 0) cov = 0;
                        if (cov > 255) cov = 255;
                        uint32_t a = (base_a * (uint32_t)cov) / 255U;
                        row[px] = alpha_blend(row[px], (a << 24) | (argb & 0xFFFFFFU));
                    }
                }
            }
        }
    }
}

void gfx_fill_round_rect(int x, int y, int w, int h, int r, uint32_t argb) {
    gfx_fill_round_rect_ex(x, y, w, h, r, r, argb);
}

void gfx_stroke_round_rect(int x, int y, int w, int h, int r, uint32_t argb) {
    gfx_fill_rect_alpha(x + r, y, w - 2 * r, 1, argb);
    gfx_fill_rect_alpha(x + r, y + h - 1, w - 2 * r, 1, argb);
    gfx_fill_rect_alpha(x, y + r, 1, h - 2 * r, argb);
    gfx_fill_rect_alpha(x + w - 1, y + r, 1, h - 2 * r, argb);
}

/* Fast Two-Pass Integer Separable Box Blur directly over g_bb for Aero Blur glass */
static uint32_t *g_blur_tmp = NULL;
static size_t    g_blur_cap = 0;

void gfx_blur_rect(int x, int y, int w, int h, int round_r, int blur_r) {
    if (!g_bb || w <= 4 || h <= 4 || blur_r <= 0) return;
    ClipRect c = cur_clip();
    int x0 = MAX(c.x0, MAX(0, x));
    int y0 = MAX(c.y0, MAX(0, y));
    int x1 = MIN(c.x1, MIN(g_w, x + w));
    int y1 = MIN(c.y1, MIN(g_h, y + h));
    int rw = x1 - x0, rh = y1 - y0;
    if (rw <= 3 || rh <= 3) return;

    /* Fast 2x2 downsampled zero-division box blur (keeps Aero Blur fluid on QEMU/UTM SE) */
    int sw = rw >> 1, sh = rh >> 1;
    if (sw < 2 || sh < 2) return;
    size_t need = (size_t)sw * (size_t)sh * 2U;
    if (need > g_blur_cap) {
        uint32_t *nb = realloc(g_blur_tmp, need * 4U);
        if (!nb) return;
        g_blur_tmp = nb;
        g_blur_cap = need;
    }
    uint32_t *ds = g_blur_tmp;
    uint32_t *ht = g_blur_tmp + (size_t)sw * (size_t)sh;
    for (int sy = 0; sy < sh; sy++) {
        const uint32_t *r0 = g_bb + (size_t)(y0 + (sy << 1)) * g_w + x0;
        const uint32_t *r1 = r0 + g_w;
        uint32_t *d = ds + (size_t)sy * sw;
        for (int sx = 0; sx < sw; sx++) {
            int ix = sx << 1;
            uint32_t p0 = r0[ix], p1 = r0[ix + 1], p2 = r1[ix], p3 = r1[ix + 1];
            uint32_t rr = (((p0 >> 16) & 0xFFU) + ((p1 >> 16) & 0xFFU) + ((p2 >> 16) & 0xFFU) + ((p3 >> 16) & 0xFFU)) >> 2;
            uint32_t gg = (((p0 >> 8)  & 0xFFU) + ((p1 >> 8)  & 0xFFU) + ((p2 >> 8)  & 0xFFU) + ((p3 >> 8)  & 0xFFU)) >> 2;
            uint32_t bb = ((p0 & 0xFFU) + (p1 & 0xFFU) + (p2 & 0xFFU) + (p3 & 0xFFU)) >> 2;
            d[sx] = 0xFF000000U | (rr << 16) | (gg << 8) | bb;
        }
    }

    int rad = (blur_r >> 1);
    if (rad < 2) rad = 2;
    if (rad > 6) rad = 6;
    for (int sy = 0; sy < sh; sy++) {
        const uint32_t *src = ds + (size_t)sy * sw;
        uint32_t *dst = ht + (size_t)sy * sw;
        uint32_t sr = 0, sg = 0, sb = 0, cnt = 0;
        for (int kx = 0; kx <= rad && kx < sw; kx++) {
            uint32_t p = src[kx];
            sr += (p >> 16) & 0xFFU; sg += (p >> 8) & 0xFFU; sb += p & 0xFFU; cnt++;
        }
        for (int sx = 0; sx < sw; sx++) {
            uint32_t inv = 65536U / cnt;
            dst[sx] = 0xFF000000U | (((sr * inv) >> 16) << 16) | (((sg * inv) >> 16) << 8) | ((sb * inv) >> 16);
            int add_x = sx + rad + 1, rem_x = sx - rad;
            if (add_x < sw) { uint32_t p = src[add_x]; sr += (p >> 16) & 0xFFU; sg += (p >> 8) & 0xFFU; sb += p & 0xFFU; cnt++; }
            if (rem_x >= 0) { uint32_t p = src[rem_x]; sr -= (p >> 16) & 0xFFU; sg -= (p >> 8) & 0xFFU; sb -= p & 0xFFU; cnt--; }
        }
    }

    int r = round_r;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    for (int sx = 0; sx < sw; sx++) {
        uint32_t sr = 0, sg = 0, sb = 0, cnt = 0;
        for (int ky = 0; ky <= rad && ky < sh; ky++) {
            uint32_t p = ht[(size_t)ky * sw + sx];
            sr += (p >> 16) & 0xFFU; sg += (p >> 8) & 0xFFU; sb += p & 0xFFU; cnt++;
        }
        int px0 = x0 + (sx << 1);
        for (int sy = 0; sy < sh; sy++) {
            uint32_t inv = 65536U / cnt;
            uint32_t col = 0xFF000000U | (((sr * inv) >> 16) << 16) | (((sg * inv) >> 16) << 8) | ((sb * inv) >> 16);
            int py0 = y0 + (sy << 1);
            for (int oy = 0; oy < 2; oy++) {
                int py = py0 + oy;
                uint32_t *row = g_bb + (size_t)py * g_w;
                for (int ox = 0; ox < 2; ox++) {
                    int px = px0 + ox;
                    if (r > 0) {
                        int dx = px - x, dy = py - y;
                        if ((dx < r || dx > w - 1 - r) && (dy < r || dy > h - 1 - r)) {
                            int cx = (dx < r) ? r : (w - 1 - r), cy = (dy < r) ? r : (h - 1 - r);
                            int ddx = dx - cx, ddy = dy - cy;
                            if (ddx * ddx + ddy * ddy > r * r) continue;
                        }
                    }
                    row[px] = col;
                }
            }
            int add_y = sy + rad + 1, rem_y = sy - rad;
            if (add_y < sh) { uint32_t p = ht[(size_t)add_y * sw + sx]; sr += (p >> 16) & 0xFFU; sg += (p >> 8) & 0xFFU; sb += p & 0xFFU; cnt++; }
            if (rem_y >= 0) { uint32_t p = ht[(size_t)rem_y * sw + sx]; sr -= (p >> 16) & 0xFFU; sg -= (p >> 8) & 0xFFU; sb -= p & 0xFFU; cnt--; }
        }
    }
}

void gfx_fill_aero_panel(int x, int y, int w, int h, int r_top, int r_bot, uint32_t tint_argb, int aero_mode) {
    if (w <= 0 || h <= 0) return;
    if (aero_mode == 2) {
        int mr = MAX(r_top, r_bot);
        gfx_blur_rect(x, y, w, h, mr, 7);
        gfx_fill_round_rect_ex(x, y, w, h, r_top, r_bot, tint_argb);
    } else if (aero_mode == 1) {
        gfx_fill_round_rect_ex(x, y, w, h, r_top, r_bot, tint_argb);
    } else {
        gfx_fill_round_rect_ex(x, y, w, h, r_top, r_bot, tint_argb | 0xFF000000U);
    }
}

static uint32_t lerp_rgb(uint32_t c0, uint32_t c1, int num, int den) {
    if (den <= 0) return c0;
    if (num <= 0) return c0;
    if (num >= den) return c1;
    int r = (int)((c0 >> 16) & 0xFF) + (((int)((c1 >> 16) & 0xFF) - (int)((c0 >> 16) & 0xFF)) * num) / den;
    int g = (int)((c0 >> 8) & 0xFF) + (((int)((c1 >> 8) & 0xFF) - (int)((c0 >> 8) & 0xFF)) * num) / den;
    int b = (int)(c0 & 0xFF) + (((int)(c1 & 0xFF) - (int)(c0 & 0xFF)) * num) / den;
    return 0xFF000000U | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

void gfx_draw_wallpaper_preset(uint8_t wp_id, bool dark, uint32_t accent) {
    if (wp_id == 0) {
        const NovaImg *wp = gfx_wallpaper(dark);
        if (wp && wp->argb) gfx_draw_img(wp, 0, 0);
        else gfx_clear(dark ? 0xFF0A192EU : 0xFF3A8DDE);
        return;
    }
    static NovaImg s_wp = {0};
    static uint8_t s_id = 0xFF;
    static bool s_dk = false;
    static uint32_t s_acc = 0;
    if (!s_wp.argb || s_wp.w != g_w || s_wp.h != g_h || s_id != wp_id || s_dk != dark || s_acc != accent) {
        free(s_wp.argb);
        s_wp.w = g_w; s_wp.h = g_h;
        s_wp.argb = malloc((size_t)g_w * (size_t)g_h * 4U);
        s_id = wp_id; s_dk = dark; s_acc = accent;
        if (s_wp.argb) {
            uint32_t c_tl = 0xFF0F172AU, c_tr = 0xFF1D4ED8U, c_bl = 0xFF0284C7U, c_br = 0xFF0F766EU;
            if (wp_id == 1) { /* Aurora Wave */
                c_tl = dark ? 0xFF061224U : 0xFF1E3A8AU; c_tr = 0xFF0D9488U;
                c_bl = dark ? 0xFF0F172AU : 0xFF2563EBU; c_br = 0xFF7C3AEDU;
            } else if (wp_id == 2) { /* Deep Nebula */
                c_tl = 0xFF050816U; c_tr = 0xFF312E81U;
                c_bl = 0xFF0F172AU; c_br = accent ? accent : 0xFF9333EAU;
            } else if (wp_id == 3) { /* Frutiger Aqua */
                c_tl = 0xFF0369A1U; c_tr = 0xFF38BDF8U;
                c_bl = 0xFF0EA5E9U; c_br = 0xFF6EE7B7U;
            } else if (wp_id == 4) { /* Sunset Silk */
                c_tl = dark ? 0xFF2E1065U : 0xFF7C2D12U; c_tr = 0xFFEA580CU;
                c_bl = dark ? 0xFF1E1B4BU : 0xFFDB2777U; c_br = 0xFFF59E0BU;
            } else if (wp_id == 5) { /* Emerald Dusk */
                c_tl = 0xFF022C22U; c_tr = 0xFF047857U;
                c_bl = 0xFF064E3BU; c_br = 0xFF10B981U;
            } else if (wp_id == 6) { /* Nova Full Logo (Blue + Wordmark) */
                c_tl = dark ? 0xFF07132AU : 0xFF0C4A6EU; c_tr = 0xFF1D4ED8U;
                c_bl = dark ? 0xFF0B1F3EU : 0xFF0284C7U; c_br = 0xFF38BDF8U;
            } else if (wp_id == 7) { /* Nova N Emblem (Cosmic Midnight) */
                c_tl = 0xFF04091AU; c_tr = 0xFF1E3A8AU;
                c_bl = 0xFF0F172AU; c_br = 0xFF0284C7U;
            } else if (wp_id == 8) { /* Red Nova (Crimson + Wordmark) */
                c_tl = dark ? 0xFF2A050BU : 0xFF7F1D1DU; c_tr = 0xFFDC2626U;
                c_bl = dark ? 0xFF450A0AU : 0xFF991B1BU; c_br = 0xFFF97316U;
            } else { /* 9: Red N Emblem (Ruby Aurora) */
                c_tl = 0xFF1A0409U; c_tr = 0xFF991B1BU;
                c_bl = 0xFF3B0712U; c_br = 0xFFE11D48U;
            }
            for (int py = 0; py < g_h; py++) {
                uint32_t left = lerp_rgb(c_tl, c_bl, py, g_h);
                uint32_t right = lerp_rgb(c_tr, c_br, py, g_h);
                uint32_t *row = s_wp.argb + (size_t)py * g_w;
                for (int px = 0; px < g_w; px++) {
                    uint32_t base = lerp_rgb(left, right, px, g_w);
                    int wv = ((px / 3) ^ (py / 2)) & 31;
                    int arc = (px * 2 - py * 3);
                    if (arc < 0) arc = -arc;
                    if (arc < 160) {
                        int boost = (160 - arc) / 8 + (wv >> 2);
                        int r = MIN(255, (int)((base >> 16) & 0xFF) + boost + ((wp_id >= 8) ? 10 : 0));
                        int g = MIN(255, (int)((base >> 8) & 0xFF) + boost);
                        int b = MIN(255, (int)(base & 0xFF) + boost + ((wp_id >= 8) ? 0 : 4));
                        base = 0xFF000000U | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
                    }
                    if (wp_id >= 6) {
                        int dx = px - (g_w / 2), dy = py - (g_h / 2 - 12);
                        int d2 = dx * dx + dy * dy;
                        if (d2 < 320 * 320) {
                            int glow = (320 * 320 - d2) / 3600;
                            int r = MIN(255, (int)((base >> 16) & 0xFF) + ((wp_id >= 8) ? glow + 8 : glow / 3));
                            int g = MIN(255, (int)((base >> 8) & 0xFF) + ((wp_id >= 8) ? glow / 4 : (glow * 2) / 3));
                            int b = MIN(255, (int)(base & 0xFF) + ((wp_id >= 8) ? glow / 4 : glow + 8));
                            base = 0xFF000000U | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
                        }
                    }
                    row[px] = base;
                }
            }
            const NovaImg *ov = NULL;
            if ((wp_id == 6 || wp_id == 8) && g_wordmark.argb) ov = &g_wordmark;
            else if ((wp_id == 7 || wp_id == 9) && g_emblem_bg.argb) ov = &g_emblem_bg;
            if (ov && ov->argb) {
                int ox = (g_w - ov->w) / 2;
                int oy = (g_h - ov->h) / 2 - 16;
                for (int sy = 0; sy < ov->h; sy++) {
                    int dy = oy + sy;
                    if (dy < 0 || dy >= g_h) continue;
                    for (int sx = 0; sx < ov->w; sx++) {
                        int dx = ox + sx;
                        if (dx < 0 || dx >= g_w) continue;
                        uint32_t sp = ov->argb[(size_t)sy * ov->w + sx];
                        if ((sp >> 24) == 0) continue;
                        uint32_t *dp = &s_wp.argb[(size_t)dy * g_w + dx];
                        *dp = alpha_blend(*dp, sp);
                    }
                }
            }
        }
    }
    if (s_wp.argb) gfx_draw_img(&s_wp, 0, 0);
}

void gfx_draw_text_2x(NovaFontId fid, int x, int y, uint32_t color, const char *utf8) {
    if (!utf8 || !g_bb) return;
    const NovaFont *f = (fid == FONT_12_REG) ? &g_font_f12_reg :
                        (fid == FONT_14_BLD) ? &g_font_f14_bld :
                        (fid == FONT_22_BLD) ? &g_font_f22_bld : &g_font_f14_reg;
    uint32_t rgb = color & 0xFFFFFFU;
    uint32_t base_a = (color >> 24) ? (color >> 24) : 255U;
    ClipRect cl = cur_clip();
    int cx = x;
    const char *p = utf8;
    while (*p) {
        uint8_t ch = (uint8_t)*p++;
        const NovaGlyph *g = &f->glyphs[0];
        for (int i = 0; i < f->count; i++) {
            if (f->glyphs[i].cp == ch) { g = &f->glyphs[i]; break; }
        }
        const uint8_t *bmp = f->bitmap + g->offset;
        int gx0 = cx + g->xoff * 2, gy0 = y + g->yoff * 2;
        for (int row = 0; row < g->h; row++) {
            for (int col = 0; col < g->w; col++) {
                uint8_t cov = bmp[row * g->w + col];
                if (cov == 0) continue;
                uint32_t a = (base_a * cov) / 255U;
                uint32_t col_a = (a << 24) | rgb;
                for (int sy = 0; sy < 2; sy++) {
                    int py = gy0 + row * 2 + sy;
                    if (py < cl.y0 || py >= cl.y1) continue;
                    for (int sx = 0; sx < 2; sx++) {
                        int px = gx0 + col * 2 + sx;
                        if (px < cl.x0 || px >= cl.x1) continue;
                        uint32_t *d = &g_bb[(size_t)py * g_w + px];
                        *d = alpha_blend(*d, col_a);
                    }
                }
            }
        }
        cx += g->adv * 2;
    }
}

void gfx_draw_shadow(int x, int y, int w, int h, int r) {
    (void)r;
    /* Fast crisp border shadow: blend only the visible outer perimeter, never the covered interior! */
    gfx_fill_rect_alpha(x - 3, y + 2, 3, h + 2, 0x1E000000U);
    gfx_fill_rect_alpha(x + w, y + 2, 3, h + 2, 0x1E000000U);
    gfx_fill_rect_alpha(x - 2, y + h, w + 4, 4, 0x26000000U);
}

void gfx_draw_bell_icon(int x, int y, uint32_t color, int unread_count) {
    /* Crisp vector notification bell (16x18 box) */
    gfx_fill_round_rect(x + 6, y + 1, 4, 2, 1, color);
    gfx_fill_round_rect(x + 3, y + 3, 10, 9, 4, color);
    gfx_fill_rect_alpha(x + 1, y + 11, 14, 2, color);
    gfx_fill_round_rect(x + 6, y + 14, 4, 2, 1, color);
    if (unread_count > 0) {
        gfx_fill_round_rect(x + 10, y - 1, 9, 9, 4, 0xFFEF4444U);
    }
}

void gfx_draw_103_wallpaper(bool dark) {
    /* Authentic NovaOS 1.03.5000 tiled blue mosaic sky wallpaper (matching classic 1.03) */
    static NovaImg wp103_l = {0}, wp103_d = {0};
    NovaImg *tgt = dark ? &wp103_d : &wp103_l;
    if (!tgt->argb || tgt->w != g_w || tgt->h != g_h) {
        free(tgt->argb);
        tgt->w = g_w; tgt->h = g_h;
        tgt->argb = malloc((size_t)g_w * (size_t)g_h * 4U);
        if (tgt->argb) {
            const int tw = 64, th = 48;
            for (int py = 0; py < g_h; py++) {
                int cy = (py * th) / g_h;
                int v  = (cy * 255) / th;
                for (int px = 0; px < g_w; px++) {
                    int cx = (px * tw) / g_w;
                    int u  = (cx * 255) / tw;
                    uint32_t hsh = (uint32_t)(cx * 73 + cy * 179 + (cx ^ cy) * 31) & 31U;
                    int jitter = (int)hsh - 16;
                    int diag = (u * 3 + v * 2) / 5;
                    int r, g, b;
                    if (!dark) {
                        r = 45 + (diag * 135) / 255 + jitter;
                        g = 155 + (diag * 80) / 255 + jitter / 2;
                        b = 225 + (diag * 28) / 255 + jitter / 3;
                    } else {
                        r = 10 + (diag * 22) / 255 + jitter / 3;
                        g = 26 + (diag * 52) / 255 + jitter / 2;
                        b = 58 + (diag * 95) / 255 + jitter / 2;
                    }
                    if (r < 0) r = 0; if (r > 255) r = 255;
                    if (g < 0) g = 0; if (g > 255) g = 255;
                    if (b < 0) b = 0; if (b > 255) b = 255;
                    tgt->argb[(size_t)py * g_w + px] = 0xFF000000U | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
                }
            }
        }
    }
    if (tgt->argb) gfx_draw_img(tgt, 0, 0);
    else gfx_clear(dark ? 0xFF0D2A58U : 0xFF5BB2F9U);
}

void gfx_draw_img(const NovaImg *img, int x, int y) {
    if (!img || !img->argb) return;
    ClipRect c = cur_clip();
    int x0 = MAX(c.x0, x), y0 = MAX(c.y0, y);
    int x1 = MIN(c.x1, x + img->w), y1 = MIN(c.y1, y + img->h);
    if (x0 >= x1 || y0 >= y1) return;

    /* Fast path for opaque full-frame images (wallpapers & decoded JPEG video frames) */
    size_t npx = (size_t)img->w * (size_t)img->h;
    bool opaque = (img->w >= 512 && img->h >= 256 &&
                   (img->argb[0] >> 24) == 255U &&
                   (img->argb[img->w - 1] >> 24) == 255U &&
                   (img->argb[npx >> 1] >> 24) == 255U &&
                   (img->argb[npx - 1] >> 24) == 255U);
    if (opaque) {
        size_t span_bytes = (size_t)(x1 - x0) * 4U;
        if (x0 == 0 && x1 == g_w && img->w == g_w && x == 0) {
            memcpy(g_bb + (size_t)y0 * g_w, img->argb + (size_t)(y0 - y) * img->w,
                   (size_t)(y1 - y0) * span_bytes);
            return;
        }
        for (int py = y0; py < y1; py++) {
            const uint32_t *sr = img->argb + (size_t)(py - y) * img->w + (x0 - x);
            uint32_t *dr = g_bb + (size_t)py * g_w + x0;
            memcpy(dr, sr, span_bytes);
        }
        return;
    }

    for (int py = y0; py < y1; py++) {
        const uint32_t *sr = img->argb + (size_t)(py - y) * img->w;
        uint32_t *dr = g_bb + (size_t)py * g_w;
        for (int px = x0; px < x1; px++) {
            uint32_t sp = sr[px - x];
            if ((sp >> 24) == 255) dr[px] = sp;
            else if ((sp >> 24) > 0) dr[px] = alpha_blend(dr[px], sp);
        }
    }
}

/* UTF-8 decode + Segoe font lookup */
static const NovaFont *get_font(NovaFontId fid) {
    switch (fid) {
        case FONT_12_REG: return &g_font_f12_reg;
        case FONT_14_BLD: return &g_font_f14_bld;
        case FONT_22_BLD: return &g_font_f22_bld;
        case FONT_16_REG: return &g_font_f14_reg;
        case FONT_18_BLD: return &g_font_f22_bld;
        case FONT_28_BLD: return &g_font_f22_bld;
        default: return &g_font_f14_reg;
    }
}

static uint32_t utf8_next(const char **p) {
    const uint8_t *s = (const uint8_t *)*p;
    if (!*s) return 0;
    if (*s < 0x80) { (*p)++; return *s; }
    if ((*s & 0xE0) == 0xC0 && s[1]) {
        uint32_t cp = ((*s & 0x1F) << 6) | (s[1] & 0x3F);
        *p += 2; return cp;
    }
    if ((*s & 0xF0) == 0xE0 && s[1] && s[2]) {
        uint32_t cp = ((*s & 0x0F) << 12) | ((s[1] & 0x3F) << 6) | (s[2] & 0x3F);
        *p += 3; return cp;
    }
    if ((*s & 0xF8) == 0xF0 && s[1] && s[2] && s[3]) {
        *p += 4; return '?';
    }
    (*p)++;
    return '?';
}

static const NovaGlyph *find_glyph(const NovaFont *f, uint32_t cp) {
    for (int i = 0; i < f->count; i++) {
        if (f->glyphs[i].cp == cp) return &f->glyphs[i];
    }
    for (int i = 0; i < f->count; i++) {
        if (f->glyphs[i].cp == '?') return &f->glyphs[i];
    }
    return &f->glyphs[0];
}

int gfx_font_height(NovaFontId fid) { return get_font(fid)->line_h; }

int gfx_measure_text(NovaFontId fid, const char *utf8) {
    const NovaFont *f = get_font(fid);
    int w = 0;
    const char *p = utf8 ? utf8 : "";
    while (*p) {
        uint32_t cp = utf8_next(&p);
        if (!cp) break;
        w += find_glyph(f, cp)->adv;
    }
    return w;
}

void gfx_draw_text(NovaFontId fid, int x, int y, uint32_t color, const char *utf8) {
    if (!utf8) return;
    const NovaFont *f = get_font(fid);
    uint32_t rgb = color & 0xFFFFFFU;
    uint32_t base_a = (color >> 24) ? (color >> 24) : 255U;
    ClipRect cl = cur_clip();
    int cx = x;
    const char *p = utf8;
    while (*p) {
        uint32_t cp = utf8_next(&p);
        if (!cp) break;
        const NovaGlyph *g = find_glyph(f, cp);
        const uint8_t *bmp = f->bitmap + g->offset;
        int gx0 = cx + g->xoff, gy0 = y + g->yoff;
        for (int row = 0; row < g->h; row++) {
            int py = gy0 + row;
            if (py < cl.y0 || py >= cl.y1) continue;
            uint32_t *dst = g_bb + (size_t)py * g_w;
            for (int col = 0; col < g->w; col++) {
                int px = gx0 + col;
                if (px < cl.x0 || px >= cl.x1) continue;
                uint8_t cov = bmp[row * g->w + col];
                if (cov == 0) continue;
                uint32_t a = (base_a * cov) / 255U;
                dst[px] = alpha_blend(dst[px], (a << 24) | rgb);
            }
        }
        cx += g->adv;
    }
}

static NovaCursorKind g_cursor_kind = CURSOR_ARROW;

void gfx_set_cursor(NovaCursorKind kind) { g_cursor_kind = kind; }
NovaCursorKind gfx_get_cursor(void) { return g_cursor_kind; }

void gfx_draw_cursor(int x, int y) {
    if (g_cursor_kind == CURSOR_IBEAM) {
        static const char *IB[17] = {
            ".XXX.XXX.",
            "...XOX...",
            "....X....",
            "....X....",
            "....X....",
            "....X....",
            "....X....",
            "....X....",
            "....X....",
            "....X....",
            "....X....",
            "....X....",
            "....X....",
            "....X....",
            "....X....",
            "...XOX...",
            ".XXX.XXX."
        };
        for (int r = 0; r < 17; r++) for (int c = 0; c < 9; c++) {
            if (IB[r][c] == 'X') gfx_blend_pixel(x - 4 + c, y - 8 + r, 0xFF000000U);
            else if (IB[r][c] == 'O') gfx_blend_pixel(x - 4 + c, y - 8 + r, 0xFFFFFFFFU);
        }
        return;
    }
    if (g_cursor_kind == CURSOR_HAND) {
        static const char *HND[16] = {
            ".....XX.........",
            "....XOOX........",
            "....XOOX........",
            "....XOOX........",
            "....XOOXXX......",
            "....XOOXOOXXX...",
            "..XXXOOXOOXOOXX.",
            ".XOOXOOXOOXOOXOX",
            ".XOOXOOOOOOOOOOX",
            "..XOOOOOOOOOOOOX",
            "..XOOOOOOOOOOOOX",
            "...XOOOOOOOOOOX.",
            "...XOOOOOOOOOOX.",
            "....XOOOOOOOOX..",
            "....XOOOOOOOOX..",
            ".....XXXXXXXX..."
        };
        for (int r = 0; r < 16; r++) for (int c = 0; c < 16; c++) {
            if (HND[r][c] == 'X') gfx_blend_pixel(x - 5 + c, y + r, 0xFF000000U);
            else if (HND[r][c] == 'O') gfx_blend_pixel(x - 5 + c, y + r, 0xFFFFFFFFU);
        }
        return;
    }
    static const char *CUR[16] = {
        "X...............",
        "XX..............",
        "XOX.............",
        "XOOX............",
        "XOOOX...........",
        "XOOOOX..........",
        "XOOOOOX.........",
        "XOOOOOOX........",
        "XOOOOOOOX.......",
        "XOOOOOXXXX......",
        "XOOXOOX.........",
        "XOX.XOOX........",
        "XX..XOOX........",
        ".....XOOX.......",
        ".....XOOX.......",
        "......XX........"
    };
    for (int r = 0; r < 16; r++) {
        for (int c = 0; c < 16; c++) {
            if (CUR[r][c] == 'X') gfx_blend_pixel(x + c, y + r, 0xFF000000U);
            else if (CUR[r][c] == 'O') gfx_blend_pixel(x + c, y + r, 0xFFFFFFFFU);
        }
    }
    if (g_cursor_kind == CURSOR_WAIT) {
        static const int dx[8] = {0, 4, 6, 4, 0, -4, -6, -4};
        static const int dy[8] = {-6, -4, 0, 4, 6, 4, 0, -4};
        int phase = (int)((timer_ms() / 90ULL) % 8ULL);
        for (int k = 0; k < 8; k++) {
            uint32_t col = (k == phase || k == ((phase + 1) & 7)) ? 0xFF0078D4U : 0xFFCBD5E1U;
            gfx_fill_rect(x + 18 + dx[k], y + 12 + dy[k], 3, 3, col);
        }
    }
}

void gfx_present(void) {
    if (!g_bi || !g_bi->fb_addr || !g_bb) return;
    volatile uint8_t *fb = (volatile uint8_t *)(uintptr_t)g_bi->fb_addr;
    uint32_t pitch = g_bi->fb_pitch ? g_bi->fb_pitch : (uint32_t)(g_w * 4);
    if (pitch == (uint32_t)(g_w * 4)) {
        void *d = (void *)fb;
        const void *s = (const void *)g_bb;
#ifdef __i386__
        size_t dwords = (size_t)g_w * (size_t)g_h;
        __asm__ volatile("rep movsl" : "+D"(d), "+S"(s), "+c"(dwords) : : "memory");
#else
        size_t qwords = ((size_t)g_w * (size_t)g_h) >> 1;
        __asm__ volatile("rep movsq" : "+D"(d), "+S"(s), "+c"(qwords) : : "memory");
#endif
        return;
    }
    for (int y = 0; y < g_h; y++) {
        memcpy((void *)(fb + (size_t)y * pitch), g_bb + (size_t)y * g_w, (size_t)g_w * 4U);
    }
}

const NovaImg *gfx_wallpaper(bool dark) {
    ensure_wallpapers_scaled();
    return dark ? &g_wp_d_scr : &g_wp_l_scr;
}
const NovaImg *gfx_start_btn(bool dark) { return dark ? &g_start_d : &g_start_l; }
const NovaImg *gfx_nova_logo(void) { return &g_logo; }

const NovaImg *gfx_icon_56(const char *app_id) {
    for (int i = 0; i < g_ico_decoded; i++) {
        if (strcmp(g_icon_assets[i].id, app_id) == 0) return &g_ico56[i];
    }
    return g_ico_decoded ? &g_ico56[0] : NULL;
}

const NovaImg *gfx_icon_28(const char *app_id) {
    for (int i = 0; i < g_ico_decoded; i++) {
        if (strcmp(g_icon_assets[i].id, app_id) == 0) return &g_ico28[i];
    }
    return g_ico_decoded ? &g_ico28[0] : NULL;
}

void gfx_draw_boot_splash(bool use_old_spin, int frame_idx, const char *stage_msg, const char *sub_msg) {
    gfx_clear(0xFF000000U);

    static NovaImg boot_logo = {0};
    if (!boot_logo.argb) {
        decode_boot_rle_to_img(g_logo_rle, sizeof(g_logo_rle), BOOT_LOGO_W, BOOT_LOGO_H, &boot_logo);
    }
    gfx_draw_img(&boot_logo, (g_w - BOOT_LOGO_W) / 2, g_h / 2 - 155);

    const uint8_t *blob = use_old_spin ? g_old_spin_rle : g_new_spin_rle;
    uint32_t off = use_old_spin ? g_old_spin_off[frame_idx % BOOT_OLD_COUNT]
                                : g_new_spin_off[frame_idx % BOOT_NEW_COUNT];
    uint32_t len = use_old_spin ? g_old_spin_len[frame_idx % BOOT_OLD_COUNT]
                                : g_new_spin_len[frame_idx % BOOT_NEW_COUNT];
    const uint8_t *src = blob + off;
    int sx0 = (g_w - BOOT_SPIN_W) / 2;
    int sy0 = g_h / 2 + 20;
    uint32_t idx = 0;
    int p = 0, total = BOOT_SPIN_W * BOOT_SPIN_H;
    while (idx + 1 < len && p < total) {
        uint8_t cnt = src[idx++];
        uint8_t v = src[idx++];
        for (uint8_t k = 0; k < cnt && p < total; k++, p++) {
            if (v > 8) {
                gfx_blend_pixel(sx0 + (p % BOOT_SPIN_W), sy0 + (p / BOOT_SPIN_W),
                                ((uint32_t)v << 24) | 0x00FFFFFFU);
            }
        }
    }

    if (stage_msg && *stage_msg) {
        int tw = gfx_measure_text(FONT_14_REG, stage_msg);
        gfx_draw_text(FONT_14_REG, (g_w - tw) / 2, sy0 + BOOT_SPIN_H + 14, 0xFFF1F5F9U, stage_msg);
    }
    if (sub_msg && *sub_msg) {
        int sw = gfx_measure_text(FONT_12_REG, sub_msg);
        gfx_draw_text(FONT_12_REG, (g_w - sw) / 2, sy0 + BOOT_SPIN_H + 40, 0xFF94A3B8U, sub_msg);
    }
}

bool gfx_save_screenshot_bmp(char *path_out, size_t psz) {
    if (!g_bb || !fat32_is_mounted()) return false;
    vfs_mkdir_p("C:\\Pictures");

    char fname[128];
    for (int n = 1; n < 999; n++) {
        snprintf(fname, sizeof(fname), "C:\\Pictures\\Screenshot_%03d.bmp", n);
        if (!vfs_exists(fname)) break;
    }

    uint32_t row_bytes = (uint32_t)g_w * 3U;
    uint32_t row_pad   = (row_bytes + 3U) & ~3U;
    uint32_t img_bytes = row_pad * (uint32_t)g_h;
    uint32_t tot_bytes = 54U + img_bytes;

    uint8_t *bmp = calloc(1, tot_bytes);
    if (!bmp) return false;
    bmp[0] = 'B'; bmp[1] = 'M';
    memcpy(bmp + 2, &tot_bytes, 4);
    uint32_t off = 54;
    memcpy(bmp + 10, &off, 4);
    uint32_t dib = 40;
    memcpy(bmp + 14, &dib, 4);
    int32_t bw = g_w, bh = g_h;
    memcpy(bmp + 18, &bw, 4);
    memcpy(bmp + 22, &bh, 4);
    uint16_t planes = 1, bpp = 24;
    memcpy(bmp + 26, &planes, 2);
    memcpy(bmp + 28, &bpp, 2);
    memcpy(bmp + 34, &img_bytes, 4);

    for (int y = 0; y < g_h; y++) {
        const uint32_t *sr = g_bb + (size_t)(g_h - 1 - y) * g_w;
        uint8_t *dr = bmp + 54U + (size_t)y * row_pad;
        for (int x = 0; x < g_w; x++) {
            uint32_t p = sr[x];
            dr[x * 3 + 0] = (uint8_t)(p & 0xFF);
            dr[x * 3 + 1] = (uint8_t)((p >> 8) & 0xFF);
            dr[x * 3 + 2] = (uint8_t)((p >> 16) & 0xFF);
        }
    }
    bool ok = vfs_write_file(fname, bmp, tot_bytes);
    free(bmp);
    if (ok && path_out) snprintf(path_out, psz, "%s", fname);
    return ok;
}
