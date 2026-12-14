#ifndef NOVA_GFX_H
#define NOVA_GFX_H

#include "nova_types.h"
#include "nova_boot.h"

typedef struct {
    int w, h;
    uint32_t *argb;
} NovaImg;

typedef enum {
    FONT_12_REG = 0,
    FONT_14_REG,
    FONT_14_BLD,
    FONT_22_BLD,
    FONT_16_REG,
    FONT_18_BLD,
    FONT_28_BLD
} NovaFontId;

typedef enum {
    CURSOR_ARROW = 0,
    CURSOR_IBEAM,
    CURSOR_HAND,
    CURSOR_WAIT
} NovaCursorKind;

void gfx_init(NovaBootInfo *bi);
void gfx_resize(NovaBootInfo *bi);
int  gfx_w(void);
int  gfx_h(void);
uint32_t *gfx_backbuf(void);

void gfx_clear(uint32_t color);
void gfx_fill_rect(int x, int y, int w, int h, uint32_t color);
void gfx_blend_pixel(int x, int y, uint32_t argb);
void gfx_fill_rect_alpha(int x, int y, int w, int h, uint32_t argb);
void gfx_stroke_rect(int x, int y, int w, int h, uint32_t color);
void gfx_fill_round_rect(int x, int y, int w, int h, int r, uint32_t argb);
void gfx_fill_round_rect_ex(int x, int y, int w, int h, int r_top, int r_bot, uint32_t argb);
void gfx_stroke_round_rect(int x, int y, int w, int h, int r, uint32_t argb);
void gfx_draw_shadow(int x, int y, int w, int h, int r);
void gfx_draw_bell_icon(int x, int y, uint32_t color, int unread_count);
void gfx_draw_103_wallpaper(bool dark);
void gfx_draw_wallpaper_preset(uint8_t wp_id, bool dark, uint32_t accent);
void gfx_blur_rect(int x, int y, int w, int h, int round_r, int blur_r);
void gfx_fill_aero_panel(int x, int y, int w, int h, int r_top, int r_bot, uint32_t tint_argb, int aero_mode);
void gfx_draw_text_2x(NovaFontId fid, int x, int y, uint32_t color, const char *utf8);
void gfx_clip_push(int x, int y, int w, int h);
void gfx_clip_pop(void);

void gfx_draw_img(const NovaImg *img, int x, int y);
void gfx_draw_text(NovaFontId fid, int x, int y, uint32_t color, const char *utf8);
int  gfx_measure_text(NovaFontId fid, const char *utf8);
int  gfx_font_height(NovaFontId fid);

void gfx_set_cursor(NovaCursorKind kind);
NovaCursorKind gfx_get_cursor(void);
void gfx_draw_cursor(int x, int y);
void gfx_present(void);

/* Built-in decoded assets */
const NovaImg *gfx_wallpaper(bool dark);
const NovaImg *gfx_start_btn(bool dark);
const NovaImg *gfx_nova_logo(void);
const NovaImg *gfx_icon_56(const char *app_id);
const NovaImg *gfx_icon_28(const char *app_id);

/* Native Boot Spinner (132x132 logo + 76x76 new/old Segoe spinner) */
void gfx_draw_boot_splash(bool use_old_spin, int frame_idx, const char *stage_msg, const char *sub_msg);

/* Print Screen (PrtSc): save current backbuffer to C:\Pictures\Screenshot_XXX.bmp */
bool gfx_save_screenshot_bmp(char *path_out, size_t psz);

/* Baseline JPEG decoder (returns w*h ARGB pixels allocated with malloc) */
uint32_t *jpeg_decode_argb(const uint8_t *jpg, size_t jpg_len, int *w_out, int *h_out);
uint32_t *img_scale_bilinear(const uint32_t *src, int sw, int sh, int dw, int dh);

#endif
