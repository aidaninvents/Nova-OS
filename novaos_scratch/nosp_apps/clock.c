#include "nosp_sdk.h"

typedef struct {
    bool     sw_run;
    uint64_t sw_start;
    uint64_t sw_acc;
} ClockApp;

static ClockApp *g_ck = NULL;

static void two(int v, char *out) {
    out[0] = (char)('0' + (v / 10) % 10);
    out[1] = (char)('0' + (v % 10));
    out[2] = '\0';
}

static void ck_render(void *win, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    ClockApp *ck = g_ck; if (!ck) return;
    bool dk = g_api->is_dark_fn();
    uint32_t fg = dk ? C_TXT_DK : C_TXT_LT;
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);

    int y, mo, d, h, mi, s;
    g_api->rtc_fn(&y, &mo, &d, &h, &mi, &s);
    char tbuf[32], p[4];
    two(h, p); s_copy(tbuf, p, sizeof(tbuf)); s_cat(tbuf, ":", sizeof(tbuf));
    two(mi, p); s_cat(tbuf, p, sizeof(tbuf)); s_cat(tbuf, ":", sizeof(tbuf));
    two(s, p); s_cat(tbuf, p, sizeof(tbuf));

    char dbuf[32], yb[8];
    i_toa(y, yb, sizeof(yb)); s_copy(dbuf, yb, sizeof(dbuf)); s_cat(dbuf, "-", sizeof(dbuf));
    two(mo, p); s_cat(dbuf, p, sizeof(dbuf)); s_cat(dbuf, "-", sizeof(dbuf));
    two(d, p); s_cat(dbuf, p, sizeof(dbuf));

    g_api->fill_rrect_fn(bx + 20, by + 20, bw - 40, 120, 12, dk ? 0xFF1E293BU : 0xFFEFF4FAU);
    g_api->draw_text_fn(F14_BLD, bx + 36, by + 32, C_ACCENT, "CMOS Real-Time Clock");
    g_api->draw_text_fn(F22_BLD, bx + 36, by + 62, fg, tbuf);
    g_api->draw_text_fn(F14_REG, bx + 36, by + 102, dk ? C_MUTED_DK : C_MUTED_LT, dbuf);

    uint64_t ms = ck->sw_acc + (ck->sw_run ? (g_api->timer_ms_fn() - ck->sw_start) : 0);
    uint64_t sec = ms / 1000, cs = (ms % 1000) / 10;
    char sw[32], nb[16];
    i_toa((int64_t)sec, nb, sizeof(nb)); s_copy(sw, nb, sizeof(sw)); s_cat(sw, ".", sizeof(sw));
    two((int)cs, p); s_cat(sw, p, sizeof(sw)); s_cat(sw, " s", sizeof(sw));

    g_api->draw_text_fn(F14_BLD, bx + 24, by + 160, fg, "Stopwatch:");
    g_api->draw_text_fn(F22_BLD, bx + 24, by + 186, C_ACCENT, sw);
    g_api->draw_button_fn(bx + 24, by + 230, 110, 34, ck->sw_run ? "Pause" : "Start", 1, mx, my);
    g_api->draw_button_fn(bx + 144, by + 230, 110, 34, "Reset", 0, mx, my);
}

static void ck_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bw; (void)bh;
    ClockApp *ck = g_ck; if (!ck || ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;
    if (pt_in(ev->mx, ev->my, bx + 24, by + 230, 110, 34)) {
        if (ck->sw_run) { ck->sw_acc += g_api->timer_ms_fn() - ck->sw_start; ck->sw_run = false; }
        else { ck->sw_start = g_api->timer_ms_fn(); ck->sw_run = true; }
    } else if (pt_in(ev->mx, ev->my, bx + 144, by + 230, 110, 34)) {
        ck->sw_run = false; ck->sw_acc = 0;
    }
}

static void ck_close(void *win) { (void)win; if (g_ck) { g_api->free_fn(g_ck); g_ck = NULL; } }

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_ck = (ClockApp *)api->malloc_fn(sizeof(ClockApp));
    m_set(g_ck, 0, sizeof(ClockApp));
    api->win_create_fn("clock", "Clock (.NOSP)", 380, 330, g_ck, ck_render, ck_ev, ck_close);
}
