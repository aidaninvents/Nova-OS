#include "nosp_sdk.h"

typedef struct {
    char   path[128];
    size_t sz;
    uint32_t crc;
    bool   ok;
} HashCheckApp;

static HashCheckApp *g_hc = NULL;

static uint32_t calc_crc32(const uint8_t *d, size_t n) {
    uint32_t c = 0xFFFFFFFFU;
    for (size_t i = 0; i < n; i++) {
        c ^= d[i];
        for (int b = 0; b < 8; b++) c = (c & 1U) ? ((c >> 1) ^ 0xEDB88320U) : (c >> 1);
    }
    return ~c;
}

static void hc_run(HashCheckApp *h, const char *p) {
    s_copy(h->path, p, sizeof(h->path));
    h->ok = false; h->sz = 0; h->crc = 0;
    uint8_t *d = NULL; size_t sz = 0;
    if (g_api->vfs_read_fn && g_api->vfs_read_fn(p, &d, &sz) && d) {
        h->sz = sz;
        h->crc = calc_crc32(d, sz);
        h->ok = true;
        g_api->free_fn(d);
    }
}

static void hc_render(void *win, int bx, int by, int bw, int bh) {
    (void)win;
    HashCheckApp *h = g_hc; if (!h) return;
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);
    bool dk = g_api->is_dark_fn();
    uint32_t fg = dk ? 0xFFF8FAFCU : 0xFF0F172AU;

    g_api->fill_rect_fn(bx, by, bw, bh, dk ? 0xFF0F172AU : 0xFFF1F5F9U);
    g_api->draw_text_fn(F14_BLD, bx + 16, by + 16, fg, "HashCheck CRC32 Verifier (2.01)");
    g_api->draw_text_fn(F12_REG, bx + 16, by + 48, 0xFF38BDF8U, h->path);
    g_api->draw_button_fn(bx + 16, by + 80, 120, 28, "Verify STATE.INI", true, mx, my);
    g_api->draw_button_fn(bx + 146, by + 80, 120, 28, "Verify NOVAOS.ELF", false, mx, my);

    if (h->ok) {
        static const char hex[] = "0123456789ABCDEF";
        char out[64]; s_copy(out, "CRC32: 0x", sizeof(out));
        int k = (int)s_len(out);
        for (int s = 28; s >= 0; s -= 4) out[k++] = hex[(h->crc >> s) & 0xF];
        out[k] = '\0';
        g_api->draw_text_fn(F14_BLD, bx + 16, by + 132, 0xFF22C55EU, out);
        char sb[48], nb[16]; s_copy(sb, "Size: ", sizeof(sb));
        i_toa((int64_t)h->sz, nb, sizeof(nb)); s_cat(sb, nb, sizeof(sb)); s_cat(sb, " bytes", sizeof(sb));
        g_api->draw_text_fn(F12_REG, bx + 16, by + 160, fg, sb);
    } else {
        g_api->draw_text_fn(F12_REG, bx + 16, by + 132, 0xFFEF4444U, "Unable to read file.");
    }
}

static void hc_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bw; (void)bh;
    HashCheckApp *h = g_hc; if (!h) return;
    if (ev->type == EV_MOUSE_DOWN && ev->btn == 1) {
        if (pt_in(ev->mx, ev->my, bx + 16, by + 80, 120, 28)) hc_run(h, "C:\\SYSTEM\\STATE.INI");
        else if (pt_in(ev->mx, ev->my, bx + 146, by + 80, 120, 28)) hc_run(h, "C:\\BOOT\\NOVAOS.ELF");
    }
}

static void hc_close(void *win) {
    (void)win;
    if (g_hc) { g_api->free_fn(g_hc); g_hc = NULL; }
}

void app_main(const NovaAppApi *api, const char *arg) {
    g_api = api;
    g_hc = (HashCheckApp *)api->malloc_fn(sizeof(HashCheckApp));
    m_set(g_hc, 0, sizeof(HashCheckApp));
    hc_run(g_hc, (arg && *arg) ? arg : "C:\\SYSTEM\\STATE.INI");
    api->win_create_fn("hashcheck", "HashCheck 2.01", 440, 210, g_hc, hc_render, hc_ev, hc_close);
}
