#include "nosp_sdk.h"

typedef struct {
    char     path[128];
    uint8_t *data;
    size_t   sz;
    int      off;
} HexViewApp;

static HexViewApp *g_hv = NULL;

static void hv_load(HexViewApp *h, const char *p) {
    if (h->data) { g_api->free_fn(h->data); h->data = NULL; h->sz = 0; }
    s_copy(h->path, p, sizeof(h->path));
    h->off = 0;
    if (g_api->vfs_read_fn) g_api->vfs_read_fn(p, &h->data, &h->sz);
}

static void hv_render(void *win, int bx, int by, int bw, int bh) {
    (void)win;
    HexViewApp *h = g_hv; if (!h) return;
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);
    bool dk = g_api->is_dark_fn();
    uint32_t fg = dk ? 0xFFF8FAFCU : 0xFF0F172AU;

    g_api->fill_rect_fn(bx, by, bw, bh, dk ? 0xFF0F172AU : 0xFFF8FAFCU);
    g_api->draw_text_fn(F14_BLD, bx + 12, by + 12, 0xFF38BDF8U, h->path);
    g_api->draw_button_fn(bx + bw - 130, by + 8, 56, 26, "Prev", false, mx, my);
    g_api->draw_button_fn(bx + bw - 68,  by + 8, 56, 26, "Next", false, mx, my);

    if (!h->data || h->sz == 0) {
        g_api->draw_text_fn(F12_REG, bx + 16, by + 54, fg, "File not found or empty.");
        return;
    }
    static const char hex[] = "0123456789ABCDEF";
    for (int row = 0; row < 16; row++) {
        size_t base = (size_t)h->off + (size_t)row * 16U;
        if (base >= h->sz) break;
        char line[96];
        int k = 0;
        for (int s = 12; s >= 0; s -= 4) line[k++] = hex[(base >> s) & 0xF];
        line[k++] = ':'; line[k++] = ' ';
        for (int c = 0; c < 16; c++) {
            if (base + c < h->sz) {
                uint8_t b = h->data[base + c];
                line[k++] = hex[b >> 4]; line[k++] = hex[b & 0xF]; line[k++] = ' ';
            } else {
                line[k++] = ' '; line[k++] = ' '; line[k++] = ' ';
            }
        }
        line[k++] = ' ';
        for (int c = 0; c < 16 && base + c < h->sz; c++) {
            uint8_t b = h->data[base + c];
            line[k++] = (b >= 32 && b < 127) ? (char)b : '.';
        }
        line[k] = '\0';
        g_api->draw_text_fn(F12_REG, bx + 12, by + 48 + row * 18, fg, line);
    }
}

static void hv_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    HexViewApp *h = g_hv; if (!h) return;
    if (ev->type == EV_MOUSE_DOWN && ev->btn == 1) {
        if (pt_in(ev->mx, ev->my, bx + bw - 130, by + 8, 56, 26)) {
            h->off = h->off >= 256 ? h->off - 256 : 0;
        } else if (pt_in(ev->mx, ev->my, bx + bw - 68, by + 8, 56, 26)) {
            if ((size_t)(h->off + 256) < h->sz) h->off += 256;
        }
    }
}

static void hv_close(void *win) {
    (void)win;
    if (g_hv) {
        if (g_hv->data) g_api->free_fn(g_hv->data);
        g_api->free_fn(g_hv);
        g_hv = NULL;
    }
}

void app_main(const NovaAppApi *api, const char *arg) {
    g_api = api;
    g_hv = (HexViewApp *)api->malloc_fn(sizeof(HexViewApp));
    m_set(g_hv, 0, sizeof(HexViewApp));
    hv_load(g_hv, (arg && *arg) ? arg : "C:\\SYSTEM\\STATE.INI");
    api->win_create_fn("hexview", "HexViewer 2.01", 620, 360, g_hv, hv_render, hv_ev, hv_close);
}
