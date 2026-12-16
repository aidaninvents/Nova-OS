#include "nosp_sdk.h"

typedef struct {
    int  page;
} DocViewerApp;

static DocViewerApp *g_dv = NULL;
static const char *TITLES[3] = { "Nova OS 2.00 Plasma Guide", "Terminal 40+ Commands", "Shortcuts & Tips" };
static const char *LINES[3][4] = {
    { "Welcome to Nova OS 2.00 Plasma (Build 28000+).",
      "100% Bare-Metal 64-bit & 32-bit OS with Zero Linux.",
      "Includes Intel HDA + AC97 audio, FAT32 LFN, and BearSSL.",
      "Weekly .1/.2 updates arrive via Settings -> Update." },
    { "Files: ls, cd, pwd, tree, cat, touch, write, mkdir, rm, cp, mv",
      "Search & System: grep, find, hexdump, ver, uname, neofetch, free",
      "Network: ping, curl, wget, ipconfig, eol",
      "Apps: open <app>.nosp, appshop, calc, cal, beep" },
    { "Ctrl+D: Show / Restore Desktop",
      "Ctrl+T: Open Terminal   |   Ctrl+L: Lock Screen",
      "F9: Toggle Dark / Light Theme",
      "Ctrl+Tab: Aero Window Switcher" }
};

static void dv_render(void *win, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    DocViewerApp *d = g_dv; if (!d) return;
    bool dk = g_api->is_dark_fn();
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);

    for (int i = 0; i < 3; i++) {
        g_api->draw_button_fn(bx + 16 + i * 144, by + 14, 136, 30, TITLES[i], d->page == i, mx, my);
    }
    g_api->fill_rrect_fn(bx + 16, by + 56, bw - 32, 160, 12, dk ? 0xFF1E293BU : 0xFFF8FAFCU);
    g_api->draw_text_fn(F14_BLD, bx + 28, by + 70, 0xFF0078D4U, TITLES[d->page]);
    for (int i = 0; i < 4; i++) {
        g_api->draw_text_fn(F12_REG, bx + 28, by + 104 + i * 24, dk ? C_TXT_DK : C_TXT_LT, LINES[d->page][i]);
    }
}

static void dv_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bw; (void)bh;
    DocViewerApp *d = g_dv; if (!d || ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;
    for (int i = 0; i < 3; i++) {
        if (pt_in(ev->mx, ev->my, bx + 16 + i * 144, by + 14, 136, 30)) { d->page = i; return; }
    }
}

static void dv_close(void *win) { (void)win; if (g_dv) { g_api->free_fn(g_dv); g_dv = NULL; } }

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_dv = (DocViewerApp *)api->malloc_fn(sizeof(DocViewerApp));
    m_set(g_dv, 0, sizeof(DocViewerApp));
    api->win_create_fn("docviewer", "DocViewer (.NOSP)", 470, 236, g_dv, dv_render, dv_ev, dv_close);
}
