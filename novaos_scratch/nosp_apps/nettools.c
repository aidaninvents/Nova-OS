#include "nosp_sdk.h"

typedef struct {
    char host[128];
    int  hlen;
    bool focus;
    char res[256];
} NetToolsApp;
static NetToolsApp *g_nt = NULL;

static void run_ping(NetToolsApp *nt) {
    int rtt = 0;
    if (g_api->ping_fn(nt->host, &rtt)) {
        char nb[16]; i_toa(rtt, nb, sizeof(nb));
        s_copy(nt->res, "ICMP Echo Reply from ", sizeof(nt->res)); s_cat(nt->res, nt->host, sizeof(nt->res));
        s_cat(nt->res, " time=", sizeof(nt->res)); s_cat(nt->res, nb, sizeof(nt->res)); s_cat(nt->res, " ms", sizeof(nt->res));
    } else s_copy(nt->res, "Ping timed out / DNS unresolved.", sizeof(nt->res));
}

static void nt_render(void *win, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    NetToolsApp *nt = g_nt; if (!nt) return;
    bool dk = g_api->is_dark_fn();
    uint32_t fg = dk ? C_TXT_DK : C_TXT_LT;
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);

    g_api->draw_text_fn(F22_BLD, bx + 20, by + 14, fg, "NetTools (ICMP Ping + HTTPS)");
    g_api->fill_rrect_fn(bx + 20, by + 64, bw - 160, 34, 6, dk ? 0xFF1E293BU : 0xFFFFFFFFU);
    g_api->draw_text_fn(F14_REG, bx + 28, by + 72, fg, nt->host);
    g_api->draw_button_fn(bx + bw - 128, by + 64, 108, 34, "Ping Host", 1, mx, my);
    g_api->draw_button_fn(bx + 20, by + 112, 160, 32, "HTTPS Probe GitHub", 0, mx, my);
    g_api->draw_text_fn(F14_BLD, bx + 20, by + 166, C_ACCENT, nt->res);
}

static void nt_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    NetToolsApp *nt = g_nt; if (!nt) return;
    if (ev->type == EV_KEY_DOWN && nt->focus) {
        if (ev->ch == '\n') run_ping(nt);
        else if (ev->ch == '\b') { if (nt->hlen > 0) nt->host[--nt->hlen] = '\0'; }
        else if (ev->ch >= 0x20 && ev->ch < 0x7F && nt->hlen < 120) {
            nt->host[nt->hlen++] = ev->ch; nt->host[nt->hlen] = '\0';
        }
        return;
    }
    if (ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;
    nt->focus = pt_in(ev->mx, ev->my, bx + 20, by + 64, bw - 160, 34);
    if (pt_in(ev->mx, ev->my, bx + bw - 128, by + 64, 108, 34)) run_ping(nt);
    else if (pt_in(ev->mx, ev->my, bx + 20, by + 112, 160, 32)) {
        uint8_t *d = NULL; size_t sz = 0; int st = 0; char err[64] = {0};
        if (g_api->http_get_fn("https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo-27500/catalog.json",
                               &d, &sz, &st, err, sizeof(err))) {
            char nb[16]; i_toa((int64_t)sz, nb, sizeof(nb));
            s_copy(nt->res, "HTTPS TLS 1.2 OK (", sizeof(nt->res)); s_cat(nt->res, nb, sizeof(nt->res));
            s_cat(nt->res, " B received)", sizeof(nt->res));
            g_api->free_fn(d);
        } else s_copy(nt->res, err[0] ? err : "HTTPS probe failed", sizeof(nt->res));
    }
}
static void nt_close(void *win) { (void)win; if (g_nt) { g_api->free_fn(g_nt); g_nt = NULL; } }
void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg; g_api = api;
    g_nt = (NetToolsApp *)api->malloc_fn(sizeof(NetToolsApp));
    m_set(g_nt, 0, sizeof(NetToolsApp));
    s_copy(g_nt->host, "github.com", sizeof(g_nt->host));
    g_nt->hlen = (int)s_len(g_nt->host);
    s_copy(g_nt->res, "Ready.", sizeof(g_nt->res));
    api->win_create_fn("nettools", "NetTools (.NOSP)", 540, 280, g_nt, nt_render, nt_ev, nt_close);
}
