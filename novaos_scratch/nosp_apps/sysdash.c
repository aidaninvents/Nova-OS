#include "nosp_sdk.h"

typedef struct {
    char disk0[96];
    char disk1[96];
    int  ping_ms;
    bool ping_ok;
} SysDashApp;

static SysDashApp *g_sd = NULL;

static void sd_refresh(SysDashApp *s) {
    if (g_api->disk_info_fn) {
        g_api->disk_info_fn(0, s->disk0, sizeof(s->disk0));
        g_api->disk_info_fn(1, s->disk1, sizeof(s->disk1));
    }
    if (g_api->ping_fn) {
        s->ping_ok = g_api->ping_fn("1.1.1.1", &s->ping_ms);
    }
}

static void sd_render(void *win, int bx, int by, int bw, int bh) {
    (void)win;
    SysDashApp *s = g_sd; if (!s) return;
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);
    bool dk = g_api->is_dark_fn();
    uint32_t fg = dk ? 0xFFF8FAFCU : 0xFF0F172AU;
    uint32_t sub = dk ? 0xFF94A3B8U : 0xFF475569U;

    g_api->fill_rect_fn(bx, by, bw, bh, dk ? 0xFF0F172AU : 0xFFF1F5F9U);
    g_api->draw_text_fn(F14_BLD, bx + 18, by + 14, fg, "Nova OS System Dashboard");
    g_api->draw_button_fn(bx + bw - 108, by + 10, 92, 28, "Refresh", true, mx, my);

    int y = 0, mo = 0, d = 0, h = 0, mi = 0, sec = 0;
    if (g_api->rtc_fn) g_api->rtc_fn(&y, &mo, &d, &h, &mi, &sec);
    uint64_t up = g_api->timer_ms_fn() / 1000ULL;
    char tb[64], nb[16];
    s_copy(tb, "Uptime: ", sizeof(tb)); i_toa((int64_t)up, nb, sizeof(nb)); s_cat(tb, nb, sizeof(tb));
    s_cat(tb, "s  |  Theme: ", sizeof(tb)); s_cat(tb, dk ? "Dark" : "Light", sizeof(tb));

    g_api->fill_rrect_fn(bx + 16, by + 50, bw - 32, 68, 8, dk ? 0xFF1E293BU : 0xFFFFFFFFU);
    g_api->draw_text_fn(F14_BLD, bx + 28, by + 60, 0xFF38BDF8U, tb);
    g_api->draw_text_fn(F12_REG, bx + 28, by + 88, sub, s->ping_ok ? "Internet Ping (1.1.1.1): Online" : "Internet Ping: Offline / NAT");

    g_api->fill_rrect_fn(bx + 16, by + 130, bw - 32, 92, 8, dk ? 0xFF1E293BU : 0xFFFFFFFFU);
    g_api->draw_text_fn(F14_BLD, bx + 28, by + 140, fg, "Storage Devices");
    g_api->draw_text_fn(F12_REG, bx + 28, by + 166, sub, s->disk0[0] ? s->disk0 : "Disk 0: C:\\ (FAT32)");
    g_api->draw_text_fn(F12_REG, bx + 28, by + 190, sub, s->disk1[0] ? s->disk1 : "Disk 1: None");
}

static void sd_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    SysDashApp *s = g_sd; if (!s) return;
    if (ev->type == EV_MOUSE_DOWN && ev->btn == 1) {
        if (pt_in(ev->mx, ev->my, bx + bw - 108, by + 10, 92, 28)) sd_refresh(s);
    }
}

static void sd_close(void *win) {
    (void)win;
    if (g_sd) { g_api->free_fn(g_sd); g_sd = NULL; }
}

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_sd = (SysDashApp *)api->malloc_fn(sizeof(SysDashApp));
    m_set(g_sd, 0, sizeof(SysDashApp));
    sd_refresh(g_sd);
    api->win_create_fn("sysdash", "System Dashboard", 460, 248, g_sd, sd_render, sd_ev, sd_close);
}
