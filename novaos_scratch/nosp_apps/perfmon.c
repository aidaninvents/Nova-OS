#include "nosp_sdk.h"

typedef struct {
    int hist[48];
    int idx;
    uint64_t last_ms;
    int fps;
    int fcnt;
    uint64_t fsec_ms;
} PerfMonApp;

static PerfMonApp *g_pm = NULL;

static void pm_render(void *win, int bx, int by, int bw, int bh) {
    (void)win;
    PerfMonApp *p = g_pm; if (!p) return;
    bool dk = g_api->is_dark_fn();
    uint64_t now = g_api->timer_ms_fn();
    p->fcnt++;
    if (now - p->fsec_ms >= 1000ULL) {
        p->fps = p->fcnt;
        p->fcnt = 0;
        p->fsec_ms = now;
        p->hist[p->idx] = p->fps;
        p->idx = (p->idx + 1) % 48;
    }

    g_api->fill_rect_fn(bx, by, bw, bh, dk ? 0xFF0F172AU : 0xFFF1F5F9U);
    char hdr[64], nb[16];
    s_copy(hdr, "PerfMonitor 2.01  |  Compositor: ", sizeof(hdr));
    i_toa(p->fps, nb, sizeof(nb)); s_cat(hdr, nb, sizeof(hdr));
    s_cat(hdr, " FPS", sizeof(hdr));
    g_api->draw_text_fn(F14_BLD, bx + 16, by + 14, 0xFF38BDF8U, hdr);

    int gx = bx + 16, gy = by + 48, gw = bw - 32, gh = bh - 68;
    g_api->fill_rrect_fn(gx, gy, gw, gh, 8, dk ? 0xFF1E293BU : 0xFFFFFFFFU);
    for (int i = 0; i < 48; i++) {
        int val = p->hist[(p->idx + i) % 48];
        int bar_h = val * (gh - 20) / 60;
        if (bar_h > gh - 20) bar_h = gh - 20;
        if (bar_h < 2) bar_h = 2;
        g_api->fill_rect_fn(gx + 10 + i * 8, gy + gh - 10 - bar_h, 6, bar_h, 0xFF22C55EU);
    }
}

static void pm_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)ev; (void)bx; (void)by; (void)bw; (void)bh;
}

static void pm_close(void *win) {
    (void)win;
    if (g_pm) { g_api->free_fn(g_pm); g_pm = NULL; }
}

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_pm = (PerfMonApp *)api->malloc_fn(sizeof(PerfMonApp));
    m_set(g_pm, 0, sizeof(PerfMonApp));
    g_pm->fsec_ms = api->timer_ms_fn();
    api->win_create_fn("perfmon", "PerfMonitor 2.01", 440, 230, g_pm, pm_render, pm_ev, pm_close);
}
