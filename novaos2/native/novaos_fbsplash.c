#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/kd.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "novaos_boot_assets.h"

static volatile sig_atomic_t g_stop = 0;

static void on_sig(int sig) {
    (void)sig;
    g_stop = 1;
}

static void log_msg(const char *msg);

static inline void put_pixel(uint8_t *buf, const struct fb_fix_screeninfo *fix,
                             const struct fb_var_screeninfo *var,
                             int x, int y, uint8_t r, uint8_t g, uint8_t b) {
    if (x < 0 || y < 0 || (uint32_t)x >= var->xres || (uint32_t)y >= var->yres)
        return;
    size_t off = (size_t)y * fix->line_length +
                 (size_t)x * (var->bits_per_pixel / 8);
    if (var->bits_per_pixel == 32) {
        uint8_t rl = var->red.length ? var->red.length : 8;
        uint8_t gl = var->green.length ? var->green.length : 8;
        uint8_t bl = var->blue.length ? var->blue.length : 8;
        uint32_t px = ((uint32_t)(r >> (8 - rl)) << var->red.offset) |
                      ((uint32_t)(g >> (8 - gl)) << var->green.offset) |
                      ((uint32_t)(b >> (8 - bl)) << var->blue.offset);
        if (var->transp.length)
            px |= ((uint32_t)0xFFu >> (8 - var->transp.length)) << var->transp.offset;
        *((uint32_t *)(buf + off)) = px;
    } else if (var->bits_per_pixel == 24) {
        buf[off + (var->blue.offset / 8)] = b;
        buf[off + (var->green.offset / 8)] = g;
        buf[off + (var->red.offset / 8)] = r;
    } else if (var->bits_per_pixel == 16) {
        uint16_t px = (uint16_t)(((r >> (8 - var->red.length)) << var->red.offset) |
                                 ((g >> (8 - var->green.length)) << var->green.offset) |
                                 ((b >> (8 - var->blue.length)) << var->blue.offset));
        *((uint16_t *)(buf + off)) = px;
    }
}

static void flush_rows(int fb_fd, uint8_t *fb, const uint8_t *backbuf,
                       const struct fb_fix_screeninfo *fix,
                       struct fb_var_screeninfo *var,
                       int y0, int height, int verbose_err) {
    if (y0 < 0) { height += y0; y0 = 0; }
    if (y0 + height > (int)var->yres) height = (int)var->yres - y0;
    if (height <= 0) return;
    size_t buf_off = (size_t)y0 * fix->line_length;
    size_t fb_off = (size_t)(y0 + (int)var->yoffset) * fix->line_length;
    size_t len = (size_t)height * fix->line_length;
    if (fb && fb != MAP_FAILED && (fb_off + len) <= (size_t)fix->smem_len) {
        memcpy(fb + fb_off, backbuf + buf_off, len);
        msync(fb + fb_off, len, MS_ASYNC);
    }
    size_t written = 0;
    while (written < len) {
        ssize_t w = pwrite(fb_fd, backbuf + buf_off + written, len - written, (off_t)(fb_off + written));
        if (w <= 0) {
            if (verbose_err) {
                char msg[96];
                snprintf(msg, sizeof(msg), "[fbsplash] pwrite stop w=%zd errno=%d", w, errno);
                log_msg(msg);
            }
            break;
        }
        written += (size_t)w;
    }
    var->activate = FB_ACTIVATE_NOW;
    ioctl(fb_fd, FBIOPAN_DISPLAY, var);
}

static void fill_rect(uint8_t *fb, const struct fb_fix_screeninfo *fix,
                      const struct fb_var_screeninfo *var,
                      int rx, int ry, int rw, int rh, uint8_t r, uint8_t g, uint8_t b) {
    int x0 = rx < 0 ? 0 : rx;
    int y0 = ry < 0 ? 0 : ry;
    int x1 = rx + rw > (int)var->xres ? (int)var->xres : rx + rw;
    int y1 = ry + rh > (int)var->yres ? (int)var->yres : ry + rh;
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            put_pixel(fb, fix, var, x, y, r, g, b);
        }
    }
}

static void draw_logo(uint8_t *fb, const struct fb_fix_screeninfo *fix,
                      const struct fb_var_screeninfo *var, int ox, int oy) {
    size_t idx = 0;
    size_t n = sizeof(g_logo_rle);
    int total = BOOT_LOGO_W * BOOT_LOGO_H;
    int p = 0;
    while (idx + 3 < n && p < total) {
        uint8_t cnt = g_logo_rle[idx++];
        uint8_t r = g_logo_rle[idx++];
        uint8_t g = g_logo_rle[idx++];
        uint8_t b = g_logo_rle[idx++];
        for (uint8_t k = 0; k < cnt && p < total; k++, p++) {
            int x = ox + (p % BOOT_LOGO_W);
            int y = oy + (p / BOOT_LOGO_W);
            put_pixel(fb, fix, var, x, y, r, g, b);
        }
    }
}

static void draw_spinner_frame(uint8_t *fb, const struct fb_fix_screeninfo *fix,
                               const struct fb_var_screeninfo *var,
                               int ox, int oy, int frame, int use_old) {
    const uint8_t *blob = use_old ? g_old_spin_rle : g_new_spin_rle;
    uint32_t off = use_old ? g_old_spin_off[frame % BOOT_OLD_COUNT]
                           : g_new_spin_off[frame % BOOT_NEW_COUNT];
    uint32_t len = use_old ? g_old_spin_len[frame % BOOT_OLD_COUNT]
                           : g_new_spin_len[frame % BOOT_NEW_COUNT];
    const uint8_t *src = blob + off;
    uint32_t idx = 0;
    int total = BOOT_SPIN_W * BOOT_SPIN_H;
    int p = 0;
    while (idx + 1 < len && p < total) {
        uint8_t cnt = src[idx++];
        uint8_t v = src[idx++];
        for (uint8_t k = 0; k < cnt && p < total; k++, p++) {
            int x = ox + (p % BOOT_SPIN_W);
            int y = oy + (p / BOOT_SPIN_W);
            put_pixel(fb, fix, var, x, y, v, v, v);
        }
    }
}

static int measure_text(const char *s) {
    int w = 0;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        unsigned char c = *p;
        if (c < 32 || c > 126) c = ' ';
        w += g_text_glyphs[c - 32].advance;
    }
    return w;
}

static void draw_text_centered(uint8_t *fb, const struct fb_fix_screeninfo *fix,
                               const struct fb_var_screeninfo *var,
                               int cx, int baseline_y, const char *s,
                               uint8_t cr, uint8_t cg, uint8_t cb) {
    int clear_w = (int)var->xres - 32;
    if (clear_w > 780) clear_w = 780;
    int band_y = baseline_y - BOOT_TEXT_ASCENT - 4;
    int band_h = BOOT_TEXT_LINE_H + 10;
    fill_rect(fb, fix, var, cx - clear_w / 2, band_y, clear_w, band_h, 0, 0, 0);

    int tw = measure_text(s);
    int pen_x = cx - tw / 2;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        unsigned char c = *p;
        if (c < 32 || c > 126) c = ' ';
        const BootGlyph *g = &g_text_glyphs[c - 32];
        if (g->w > 0 && g->h > 0) {
            const uint8_t *bm = g_text_bitmap + g->offset;
            for (int row = 0; row < g->h; row++) {
                for (int col = 0; col < g->w; col++) {
                    uint8_t a = bm[row * g->w + col];
                    if (a > 4) {
                        uint8_t r = (uint8_t)(((uint32_t)cr * a) / 255u);
                        uint8_t gr = (uint8_t)(((uint32_t)cg * a) / 255u);
                        uint8_t b = (uint8_t)(((uint32_t)cb * a) / 255u);
                        put_pixel(fb, fix, var,
                                  pen_x + g->xoff + col,
                                  baseline_y + g->yoff + row,
                                  r, gr, b);
                    }
                }
            }
        }
        pen_x += g->advance;
    }
}

static void read_status_line(char *out, size_t out_sz) {
    const char *paths[] = { "/run/novaos_boot_stage", "/tmp/novaos_boot_stage" };
    char tmp[256];
    for (size_t i = 0; i < 2; i++) {
        FILE *f = fopen(paths[i], "r");
        if (f) {
            if (fgets(tmp, sizeof(tmp), f)) {
                size_t len = strlen(tmp);
                while (len > 0 && (tmp[len - 1] == '\n' || tmp[len - 1] == '\r' ||
                                   tmp[len - 1] == ' ' || tmp[len - 1] == '\t')) {
                    tmp[--len] = '\0';
                }
                if (len > 0) {
                    snprintf(out, out_sz, "%s", tmp);
                    fclose(f);
                    return;
                }
            }
            fclose(f);
        }
    }
    if (out[0] == '\0') {
        snprintf(out, out_sz, "Starting Nova OS 2.00 Beta 5...");
    }
}

static int detect_old_spinner(void) {
    const char *mode_paths[] = { "/run/novaos_spin_mode", "/tmp/novaos_spin_mode" };
    for (size_t i = 0; i < 2; i++) {
        FILE *f = fopen(mode_paths[i], "r");
        if (f) {
            char buf[64] = {0};
            if (fgets(buf, sizeof(buf), f)) {
                fclose(f);
                if (strstr(buf, "old")) return 1;
                if (strstr(buf, "new")) return 0;
            } else {
                fclose(f);
            }
        }
    }
    const char *state_paths[] = {
        "/opt/novaos2/system_state.json",
        "/root/opt/novaos2/system_state.json"
    };
    for (size_t i = 0; i < 2; i++) {
        FILE *f = fopen(state_paths[i], "r");
        if (f) {
            char buf[2048];
            size_t n = fread(buf, 1, sizeof(buf) - 1, f);
            fclose(f);
            buf[n] = '\0';
            if (strstr(buf, "oldbootspin")) return 1;
            if (strstr(buf, "newbootspin")) return 0;
        }
    }
    return 0;
}

static int should_stop(void) {
    return g_stop ||
           access("/run/novaos_fb_stop", F_OK) == 0 ||
           access("/tmp/.novaos_fb_stop", F_OK) == 0;
}

static void log_msg(const char *msg) {
    FILE *f = fopen("/run/novaos_fbsplash.log", "a");
    if (f) { fputs(msg, f); fputc('\n', f); fclose(f); }
    int fd = open("/dev/ttyS0", O_WRONLY | O_NOCTTY | O_NONBLOCK);
    if (fd >= 0) {
        ssize_t w1 = write(fd, msg, strlen(msg));
        ssize_t w2 = write(fd, "\n", 1);
        (void)w1; (void)w2;
        close(fd);
    }
}

int main(void) {
    signal(SIGTERM, on_sig);
    signal(SIGINT, on_sig);
    log_msg("[fbsplash] started");

    int fb_fd = -1;
    while (!should_stop()) {
        fb_fd = open("/dev/fb0", O_RDWR);
        if (fb_fd >= 0) break;
        usleep(50000);
    }
    if (fb_fd < 0) { log_msg("[fbsplash] no fb0 before stop"); return 0; }

    /* Silence fbcon blinking cursor cleanly without locking tty1 ioctls */
    int cfd = open("/sys/class/graphics/fbcon/cursor_blink", O_WRONLY);
    if (cfd >= 0) {
        ssize_t wr = write(cfd, "0\n", 2);
        (void)wr;
        close(cfd);
    }

    struct fb_fix_screeninfo fix;
    struct fb_var_screeninfo var;
    if (ioctl(fb_fd, FBIOGET_FSCREENINFO, &fix) < 0 ||
        ioctl(fb_fd, FBIOGET_VSCREENINFO, &var) < 0 ||
        var.xres == 0 || var.yres == 0 || var.bits_per_pixel < 16) {
        log_msg("[fbsplash] fb ioctl failed");
        close(fb_fd);
        return 0;
    }
    ioctl(fb_fd, FBIOBLANK, FB_BLANK_UNBLANK);

    char dbg[256];
    snprintf(dbg, sizeof(dbg),
             "[fbsplash] opened %s %ux%u (%ux%u off=%u,%u) bpp=%u ll=%u smem=%u r=%u/%u g=%u/%u b=%u/%u",
             fix.id, var.xres, var.yres, var.xres_virtual, var.yres_virtual,
             var.xoffset, var.yoffset, var.bits_per_pixel, fix.line_length, fix.smem_len,
             var.red.offset, var.red.length, var.green.offset, var.green.length,
             var.blue.offset, var.blue.length);
    log_msg(dbg);

    size_t map_len = fix.smem_len;
    size_t min_len = (size_t)fix.line_length * var.yres;
    if (map_len < min_len) map_len = min_len;

    uint8_t *fb = mmap(NULL, map_len, PROT_READ | PROT_WRITE, MAP_SHARED, fb_fd, 0);
    if (fb == MAP_FAILED) {
        snprintf(dbg, sizeof(dbg), "[fbsplash] mmap failed errno=%d (using pwrite fallback)", errno);
        log_msg(dbg);
    }
    uint8_t *backbuf = calloc(1, min_len);
    if (!backbuf) {
        if (fb != MAP_FAILED) munmap(fb, map_len);
        close(fb_fd);
        return 0;
    }

    int cx = (int)var.xres / 2;
    int cy = (int)var.yres / 2;
    int logo_x = cx - BOOT_LOGO_W / 2;
    int logo_y = cy - 154;
    int spin_x = cx - BOOT_SPIN_W / 2;
    int spin_y = cy + 28;
    int text_y = cy + 136;

    /* Fast full-screen clear + logo */
    memset(backbuf, 0, min_len);
    draw_logo(backbuf, &fix, &var, logo_x, logo_y);
    flush_rows(fb_fd, fb, backbuf, &fix, &var, 0, (int)var.yres, 1);
    log_msg("[fbsplash] logo flushed");

    char last_status[256] = {0};
    char cur_status[256] = {0};
    int use_old = detect_old_spinner();
    int frame = 0;

    while (!should_stop()) {
        if ((frame % 15) == 0) {
            struct fb_var_screeninfo cur_var;
            int fb1_exists = (access("/dev/fb1", F_OK) == 0);
            if (fb1_exists ||
                ioctl(fb_fd, FBIOGET_VSCREENINFO, &cur_var) < 0 ||
                cur_var.xres != var.xres || cur_var.yres != var.yres ||
                cur_var.bits_per_pixel != var.bits_per_pixel) {
                if (fb != MAP_FAILED) munmap(fb, map_len);
                close(fb_fd);
                free(backbuf);
                backbuf = NULL;
                fb = MAP_FAILED;
                fb_fd = -1;
                const char *cand = fb1_exists ? "/dev/fb1" : "/dev/fb0";
                for (int r = 0; r < 40 && !should_stop(); r++) {
                    fb_fd = open(cand, O_RDWR);
                    if (fb_fd < 0 && fb1_exists) fb_fd = open("/dev/fb0", O_RDWR);
                    if (fb_fd >= 0) break;
                    usleep(25000);
                }
                if (fb_fd < 0) break;
                if (ioctl(fb_fd, FBIOGET_FSCREENINFO, &fix) < 0 ||
                    ioctl(fb_fd, FBIOGET_VSCREENINFO, &var) < 0 ||
                    var.xres == 0 || var.yres == 0 || var.bits_per_pixel < 16) {
                    break;
                }
                ioctl(fb_fd, FBIOBLANK, FB_BLANK_UNBLANK);
                snprintf(dbg, sizeof(dbg), "[fbsplash] rebound %s %ux%u bpp=%u",
                         fix.id, var.xres, var.yres, var.bits_per_pixel);
                log_msg(dbg);
                map_len = fix.smem_len;
                min_len = (size_t)fix.line_length * var.yres;
                if (map_len < min_len) map_len = min_len;
                fb = mmap(NULL, map_len, PROT_READ | PROT_WRITE, MAP_SHARED, fb_fd, 0);
                backbuf = calloc(1, min_len);
                if (!backbuf) break;
                cx = (int)var.xres / 2;
                cy = (int)var.yres / 2;
                logo_x = cx - BOOT_LOGO_W / 2;
                logo_y = cy - 154;
                spin_x = cx - BOOT_SPIN_W / 2;
                spin_y = cy + 28;
                text_y = cy + 136;
                memset(backbuf, 0, min_len);
                draw_logo(backbuf, &fix, &var, logo_x, logo_y);
                flush_rows(fb_fd, fb, backbuf, &fix, &var, 0, (int)var.yres, 1);
                last_status[0] = '\0';
            }
        }
        if ((frame % 10) == 0) {
            use_old = detect_old_spinner();
        }
        draw_spinner_frame(backbuf, &fix, &var, spin_x, spin_y, frame, use_old);
        flush_rows(fb_fd, fb, backbuf, &fix, &var, spin_y, BOOT_SPIN_H, frame == 0);
        if (frame == 0) log_msg("[fbsplash] frame0 flushed");
        frame++;

        read_status_line(cur_status, sizeof(cur_status));
        if (strcmp(cur_status, last_status) != 0) {
            snprintf(last_status, sizeof(last_status), "%s", cur_status);
            draw_text_centered(backbuf, &fix, &var, cx, text_y, cur_status, 220, 232, 248);
            flush_rows(fb_fd, fb, backbuf, &fix, &var,
                       text_y - BOOT_TEXT_ASCENT - 4, BOOT_TEXT_LINE_H + 10, 0);
        }
        usleep(33000);
    }

    /* Leave clean black frame on /dev/fb0 for seamless handoff to Xorg */
    if (backbuf) {
        memset(backbuf, 0, min_len);
        flush_rows(fb_fd, fb, backbuf, &fix, &var, 0, (int)var.yres, 0);
        free(backbuf);
    }
    if (fb != MAP_FAILED) munmap(fb, map_len);
    if (fb_fd >= 0) close(fb_fd);
    log_msg("[fbsplash] clean exit");
    return 0;
}
