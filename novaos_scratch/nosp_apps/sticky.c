#include "nosp_sdk.h"

#define MAX_NOTES 8

typedef struct {
    char    text[MAX_NOTES][512];
    uint8_t color[MAX_NOTES];
    int     cnt;
    int     cur;
    char    status[64];
} StickyApp;

static StickyApp *g_s = NULL;
static const uint32_t NOTE_BG[4] = { 0xFFFEF08AU, 0xFFBAE6FDU, 0xFFBBF7D0U, 0xFFFBCFE8U };
static const uint32_t NOTE_BD[4] = { 0xFFEAB308U, 0xFF38BDF8U, 0xFF22C55EU, 0xFFEC4899U };

static void st_save(StickyApp *s) {
    g_api->vfs_mkdir_fn("C:\\Documents");
    char *buf = (char *)g_api->malloc_fn(4600);
    if (!buf) return;
    buf[0] = '\0';
    for (int i = 0; i < s->cnt; i++) {
        char head[8] = { (char)('0' + (s->color[i] & 3)), '|', '\0' };
        s_cat(buf, head, 4590);
        for (size_t k = 0; s->text[i][k] && s_len(buf) + 4 < 4590; k++) {
            char ch = s->text[i][k];
            if (ch == '\n') s_cat(buf, "\\n", 4590);
            else if (ch != '\r') { char a[2] = {ch, 0}; s_cat(buf, a, 4590); }
        }
        s_cat(buf, "\n", 4590);
    }
    g_api->vfs_write_fn("C:\\Documents\\StickyNotes.txt", buf, s_len(buf));
    g_api->free_fn(buf);
    s_copy(s->status, "Saved to C:\\Documents\\StickyNotes.txt", sizeof(s->status));
}

static void st_load(StickyApp *s) {
    uint8_t *dat = NULL; size_t sz = 0;
    s->cnt = 0;
    if (g_api->vfs_read_fn("C:\\Documents\\StickyNotes.txt", &dat, &sz) && dat && sz > 0) {
        size_t p = 0;
        while (p < sz && s->cnt < MAX_NOTES) {
            uint8_t col = 0;
            if (p + 1 < sz && dat[p + 1] == '|') { col = (uint8_t)((dat[p] - '0') & 3); p += 2; }
            s->color[s->cnt] = col;
            size_t j = 0;
            while (p < sz && dat[p] != '\n' && j + 2 < 512) {
                if (dat[p] == '\\' && p + 1 < sz && dat[p + 1] == 'n') { s->text[s->cnt][j++] = '\n'; p += 2; }
                else s->text[s->cnt][j++] = (char)dat[p++];
            }
            while (p < sz && dat[p] != '\n') p++;
            if (p < sz && dat[p] == '\n') p++;
            s->text[s->cnt][j] = '\0';
            s->cnt++;
        }
        g_api->free_fn(dat);
    }
    if (s->cnt == 0) {
        s->cnt = 1;
        s->color[0] = 0;
        s_copy(s->text[0], "Welcome to Nova OS 2.00 Final Beta!\nType here to jot down quick notes.", 512);
    }
}

static void st_render(void *win, int bx, int by, int bw, int bh) {
    (void)win;
    StickyApp *s = g_s; if (!s) return;
    bool dk = g_api->is_dark_fn();
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);

    g_api->fill_rect_fn(bx, by, bw, 44, dk ? 0xFF1E293BU : 0xFFEFF4FAU);
    g_api->draw_button_fn(bx + 10, by + 7, 56, 30, "< Prev", false, mx, my);
    g_api->draw_button_fn(bx + 72, by + 7, 56, 30, "Next >", false, mx, my);
    g_api->draw_button_fn(bx + 134, by + 7, 58, 30, "+ Note", true, mx, my);
    g_api->draw_button_fn(bx + 198, by + 7, 64, 30, "Color", false, mx, my);
    g_api->draw_button_fn(bx + bw - 74, by + 7, 64, 30, "Save", true, mx, my);

    char num[24], b1[12], b2[12];
    i_toa(s->cur + 1, b1, sizeof(b1)); i_toa(s->cnt, b2, sizeof(b2));
    s_copy(num, b1, sizeof(num)); s_cat(num, "/", sizeof(num)); s_cat(num, b2, sizeof(num));
    g_api->draw_text_fn(F12_REG, bx + 272, by + 16, dk ? C_TXT_DK : C_TXT_LT, num);

    uint8_t c = s->color[s->cur] & 3;
    g_api->fill_rrect_fn(bx + 12, by + 52, bw - 24, bh - 84, 12, NOTE_BD[c]);
    g_api->fill_rrect_fn(bx + 14, by + 54, bw - 28, bh - 88, 10, NOTE_BG[c]);

    const char *p = s->text[s->cur];
    int lx = bx + 26, ly = by + 68;
    char line[64]; int li = 0;
    while (ly < by + bh - 44) {
        if (*p == '\n' || *p == '\0' || li >= 44) {
            line[li] = '\0';
            g_api->draw_text_fn(F14_REG, lx, ly, 0xFF0F172AU, line);
            if (*p == '\0') {
                if ((g_api->timer_ms_fn() / 500ULL) & 1ULL) {
                    int cw = g_api->measure_text_fn(F14_REG, line);
                    g_api->fill_rect_fn(lx + cw + 2, ly + 1, 2, 16, 0xFF0F172AU);
                }
                break;
            }
            if (*p == '\n') p++;
            li = 0; ly += 22;
        } else {
            line[li++] = *p++;
        }
    }
    g_api->draw_text_fn(F12_REG, bx + 14, by + bh - 24, dk ? 0xFF94A3B8U : 0xFF64748BU,
                        s->status[0] ? s->status : "Type directly to edit sticky note");
}

static void st_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)by; (void)bh;
    StickyApp *s = g_s; if (!s) return;
    if (ev->type == EV_KEY_DOWN) {
        char *t = s->text[s->cur];
        size_t l = s_len(t);
        if (ev->ch == '\b') { if (l > 0) t[l - 1] = '\0'; }
        else if ((ev->ch == '\n' || (ev->ch >= 32 && ev->ch < 127)) && l + 2 < 512) {
            t[l] = ev->ch; t[l + 1] = '\0';
        }
        return;
    }
    if (ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;
    if (pt_in(ev->mx, ev->my, bx + 10, by + 7, 56, 30)) { if (s->cur > 0) s->cur--; }
    else if (pt_in(ev->mx, ev->my, bx + 72, by + 7, 56, 30)) { if (s->cur + 1 < s->cnt) s->cur++; }
    else if (pt_in(ev->mx, ev->my, bx + 134, by + 7, 58, 30)) {
        if (s->cnt < MAX_NOTES) { s->cur = s->cnt++; s->color[s->cur] = (uint8_t)(s->cur & 3); s->text[s->cur][0] = '\0'; }
    } else if (pt_in(ev->mx, ev->my, bx + 198, by + 7, 64, 30)) {
        s->color[s->cur] = (uint8_t)((s->color[s->cur] + 1) & 3);
    } else if (pt_in(ev->mx, ev->my, bx + bw - 74, by + 7, 64, 30)) {
        st_save(s);
    }
}

static void st_close(void *win) { (void)win; if (g_s) { st_save(g_s); g_api->free_fn(g_s); g_s = NULL; } }

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_s = (StickyApp *)api->malloc_fn(sizeof(StickyApp));
    m_set(g_s, 0, sizeof(StickyApp));
    st_load(g_s);
    api->win_create_fn("sticky", "Sticky Notes (.NOSP)", 430, 360, g_s, st_render, st_ev, st_close);
}
