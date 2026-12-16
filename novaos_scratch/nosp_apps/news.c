#include "nosp_sdk.h"

typedef struct {
    int  sel;
    char status[64];
} NewsApp;

static NewsApp *g_nw = NULL;
static const char *HEADLINES[5] = {
    "Nova OS 2.00 Plasma RTM Released (Build 28000)",
    "Nova OS 2.00.1 30 MB OTA Brings Mail.NOSP & Dynamic Cursors",
    "NovaServer.exe Keeps Legacy 1.00-1.02.5000.1 Builds Alive",
    "Intel HD Audio + HP 15-fd0xxx Support Now Live",
    "Unified nosp-repo Hosts All 64-bit & 32-bit .NOSP Apps",
};
static const char *BODIES[5] = {
    "Nova OS 2.00 Plasma ships with bare-metal 64-bit & 32-bit kernels, QuickJS ES2023, and 1,000+1,000 drivers.",
    "Update 2.00.1 adds Mail.NOSP (Gmail & Outlook), I-beam/Hand/Loading cursors, and MB/GB download progress.",
    "Self-host updates.json on Windows using any genuine NOVAOS_* ISO and connect via 'connect' or [S] NovaServer.",
    "PCI Class 04:03 CORB/RIRB + OSDMA driver brings hardware audio to 2024 HP 15-fd0xxx laptops.",
    "All .NOSP apps, drivers, and OTA feeds are now served from the single nosp-repo branch on GitHub.",
};

static void nw_render(void *win, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    NewsApp *n = g_nw; if (!n) return;
    bool dk = g_api->is_dark_fn();
    uint32_t fg = dk ? C_TXT_DK : C_TXT_LT;
    g_api->draw_text_fn(F14_BLD, bx + 16, by + 14, fg, "Nova News Reader");
    for (int i = 0; i < 5; i++) {
        int y = by + 48 + i * 36;
        bool act = (n->sel == i);
        g_api->fill_rrect_fn(bx + 16, y, bw - 32, 30, 8, act ? 0xFF0078D4U : (dk ? 0xFF1E293BU : 0xFFEFF4FAU));
        g_api->draw_text_fn(F14_BLD, bx + 26, y + 8, act ? 0xFFFFFFFFU : fg, HEADLINES[i]);
    }
    g_api->fill_rrect_fn(bx + 16, by + 236, bw - 32, 72, 10, dk ? 0xFF0F172AU : 0xFFF8FAFCU);
    g_api->clip_push_fn(bx + 24, by + 242, bw - 48, 60);
    g_api->draw_text_fn(F12_REG, bx + 24, by + 248, fg, BODIES[n->sel]);
    g_api->clip_pop_fn();
}

static void nw_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    NewsApp *n = g_nw; if (!n || ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;
    for (int i = 0; i < 5; i++) {
        if (pt_in(ev->mx, ev->my, bx + 16, by + 48 + i * 36, bw - 32, 30)) { n->sel = i; return; }
    }
}

static void nw_close(void *win) { (void)win; if (g_nw) { g_api->free_fn(g_nw); g_nw = NULL; } }

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_nw = (NewsApp *)api->malloc_fn(sizeof(NewsApp));
    m_set(g_nw, 0, sizeof(NewsApp));
    api->win_create_fn("news", "Nova News (.NOSP)", 540, 326, g_nw, nw_render, nw_ev, nw_close);
}
