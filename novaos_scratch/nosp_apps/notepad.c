#include "nosp_sdk.h"

typedef struct {
    char path[128];
    char text[16384];
    int  tlen;
    int  scroll;
    int  total_lines;
    char status[64];
} NoteApp;

static NoteApp *g_np = NULL;

static void np_clamp_scroll(NoteApp *n, int vis_lines) {
    if (n->scroll < 0) n->scroll = 0;
    int max_s = (n->total_lines > vis_lines) ? (n->total_lines - vis_lines) : 0;
    if (n->scroll > max_s) n->scroll = max_s;
}

static void np_render(void *win, int bx, int by, int bw, int bh) {
    (void)win;
    NoteApp *n = g_np; if (!n) return;
    bool dk = g_api->is_dark_fn();
    uint32_t fg = dk ? C_TXT_DK : C_TXT_LT;
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);

    g_api->fill_rect_fn(bx, by, bw, 44, dk ? 0xFF141B29U : 0xFFEFF4FAU);
    g_api->draw_text_fn(F14_BLD, bx + 14, by + 13, C_ACCENT, n->path);
    g_api->draw_button_fn(bx + bw - 310, by + 6, 54, 30, "PgUp", 0, mx, my);
    g_api->draw_button_fn(bx + bw - 250, by + 6, 54, 30, "PgDn", 0, mx, my);
    g_api->draw_button_fn(bx + bw - 190, by + 6, 84, 30, "Save", 1, mx, my);
    g_api->draw_button_fn(bx + bw - 98, by + 6, 84, 30, "Clear", 0, mx, my);
    g_api->draw_text_fn(F12_REG, bx + 14, by + 50, dk ? C_MUTED_DK : C_MUTED_LT, n->status);

    int ex = bx + 14, ey = by + 72, ew = bw - 28, eh = bh - 86;
    g_api->fill_rrect_fn(ex, ey, ew, eh, 8, dk ? 0xFF1E293BU : 0xFFFFFFFFU);

    int vis_lines = (eh - 20) / 22;
    if (vis_lines < 1) vis_lines = 1;
    int line_idx = 0;
    int y = ey + 12;
    const char *p = n->text;
    g_api->clip_push_fn(ex, ey, ew, eh);
    while (*p) {
        char line[128]; int k = 0;
        while (*p && *p != '\n' && k < 78) line[k++] = *p++;
        line[k] = '\0';
        if (*p == '\n') p++;
        if (line_idx >= n->scroll && y < ey + eh - 14) {
            g_api->draw_text_fn(F14_REG, ex + 10, y, fg, line);
            y += 22;
        }
        line_idx++;
    }
    n->total_lines = line_idx;
    if (n->total_lines > vis_lines) {
        int th = (eh * vis_lines) / n->total_lines;
        if (th < 20) th = 20;
        int maxs = n->total_lines - vis_lines;
        int ty = ey + (maxs > 0 ? (n->scroll * (eh - th)) / maxs : 0);
        g_api->fill_rrect_fn(ex + ew - 8, ty, 5, th, 2, 0xFF64748BU);
    }
    g_api->clip_pop_fn();
}

static void np_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win;
    NoteApp *n = g_np; if (!n) return;
    int vis_lines = (bh - 106) / 22;
    if (vis_lines < 1) vis_lines = 1;

    if (ev->type == EV_MOUSE_WHEEL) {
        n->scroll -= ev->wheel * 3;
        np_clamp_scroll(n, vis_lines);
        return;
    }
    if (ev->type == EV_KEY_DOWN) {
        if (ev->scancode == 0x49) { n->scroll -= vis_lines; np_clamp_scroll(n, vis_lines); return; } /* Page Up */
        if (ev->scancode == 0x51) { n->scroll += vis_lines; np_clamp_scroll(n, vis_lines); return; } /* Page Down */
        if (ev->scancode == 0x48) { n->scroll -= 1; np_clamp_scroll(n, vis_lines); return; } /* Arrow Up */
        if (ev->scancode == 0x50) { n->scroll += 1; np_clamp_scroll(n, vis_lines); return; } /* Arrow Down */
        if (ev->ch == '\b') { if (n->tlen > 0) n->text[--n->tlen] = '\0'; }
        else if (ev->ch == '\n' && n->tlen < (int)sizeof(n->text) - 4) { n->text[n->tlen++] = '\n'; n->text[n->tlen] = '\0'; }
        else if (ev->ch >= 0x20 && ev->ch < 0x7F && n->tlen < (int)sizeof(n->text) - 4) {
            n->text[n->tlen++] = ev->ch; n->text[n->tlen] = '\0';
        }
        return;
    }
    if (ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;
    if (pt_in(ev->mx, ev->my, bx + bw - 310, by + 6, 54, 30)) {
        n->scroll -= vis_lines; np_clamp_scroll(n, vis_lines);
    } else if (pt_in(ev->mx, ev->my, bx + bw - 250, by + 6, 54, 30)) {
        n->scroll += vis_lines; np_clamp_scroll(n, vis_lines);
    } else if (pt_in(ev->mx, ev->my, bx + bw - 190, by + 6, 84, 30)) {
        g_api->vfs_mkdir_fn("C:\\Documents");
        if (g_api->vfs_write_fn(n->path, n->text, (size_t)n->tlen)) s_copy(n->status, "Saved to FAT32 disk.", sizeof(n->status));
        else s_copy(n->status, "Write failed!", sizeof(n->status));
    } else if (pt_in(ev->mx, ev->my, bx + bw - 98, by + 6, 84, 30)) {
        n->text[0] = '\0'; n->tlen = 0; n->scroll = 0; s_copy(n->status, "Cleared.", sizeof(n->status));
    }
}

static void np_close(void *win) { (void)win; if (g_np) { g_api->free_fn(g_np); g_np = NULL; } }

void app_main(const NovaAppApi *api, const char *arg) {
    g_api = api;
    g_np = (NoteApp *)api->malloc_fn(sizeof(NoteApp));
    m_set(g_np, 0, sizeof(NoteApp));
    s_copy(g_np->path, (arg && *arg) ? arg : "C:\\Documents\\Note.txt", sizeof(g_np->path));
    uint8_t *d = NULL; size_t sz = 0;
    if (api->vfs_read_fn(g_np->path, &d, &sz)) {
        size_t cp = sz < sizeof(g_np->text) - 1 ? sz : sizeof(g_np->text) - 1;
        memcpy(g_np->text, d, cp); g_np->text[cp] = '\0'; g_np->tlen = (int)cp;
        api->free_fn(d);
    }
    s_copy(g_np->status, "Scroll with mouse wheel or PageUp/PageDown; Save writes FAT32.", sizeof(g_np->status));
    api->win_create_fn("notepad", "Notepad (.NOSP)", 640, 460, g_np, np_render, np_ev, np_close);
}
