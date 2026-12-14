#include "nosp_sdk.h"

typedef struct {
    int      preset_min;
    int      total_sec;
    int      rem_sec;
    bool     running;
    bool     finished;
    uint32_t last_tick_ms;
    int      sessions_done;
} PomodoroApp;

static PomodoroApp *g_po = NULL;

static void po_set_preset(PomodoroApp *p, int mins) {
    if (mins < 1) mins = 1;
    if (mins > 90) mins = 90;
    p->preset_min = mins;
    p->total_sec = mins * 60;
    p->rem_sec = p->total_sec;
    p->running = false;
    p->finished = false;
}

static void po_render(void *win, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    PomodoroApp *p = g_po; if (!p) return;
    bool dk = g_api->is_dark_fn();
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);

    if (p->running && !p->finished) {
        uint32_t now = (uint32_t)g_api->timer_ms_fn();
        if (now - p->last_tick_ms >= 1000U) {
            int steps = (int)((now - p->last_tick_ms) / 1000U);
            p->last_tick_ms += (uint32_t)steps * 1000U;
            p->rem_sec -= steps;
            if (p->rem_sec <= 0) {
                p->rem_sec = 0;
                p->running = false;
                p->finished = true;
                p->sessions_done++;
                g_api->audio_tone_fn(880, 200);
            }
        }
    }

    /* Presets */
    g_api->draw_button_fn(bx + 18, by + 16, 102, 32, "Focus 25m", p->preset_min == 25, mx, my);
    g_api->draw_button_fn(bx + 128, by + 16, 98, 32, "Break 5m", p->preset_min == 5, mx, my);
    g_api->draw_button_fn(bx + 234, by + 16, 108, 32, "Long 15m", p->preset_min == 15, mx, my);

    /* Big Clock Card */
    g_api->fill_rrect_fn(bx + 18, by + 62, bw - 36, 118, 14, dk ? 0xFF1E293BU : 0xFFEFF4FAU);
    int mm = p->rem_sec / 60, ss = p->rem_sec % 60;
    char tbuf[16];
    tbuf[0] = (char)('0' + (mm / 10));
    tbuf[1] = (char)('0' + (mm % 10));
    tbuf[2] = ':';
    tbuf[3] = (char)('0' + (ss / 10));
    tbuf[4] = (char)('0' + (ss % 10));
    tbuf[5] = '\0';
    int tw = g_api->measure_text_fn(F22_BLD, tbuf);
    g_api->draw_text_fn(F22_BLD, bx + (bw - tw) / 2, by + 88,
                        p->finished ? 0xFF16A34AU : (p->running ? 0xFF0078D4U : (dk ? C_TXT_DK : C_TXT_LT)), tbuf);

    /* Progress bar */
    int bar_w = bw - 76;
    int done_w = (p->total_sec > 0) ? ((p->total_sec - p->rem_sec) * bar_w) / p->total_sec : 0;
    g_api->fill_rrect_fn(bx + 38, by + 140, bar_w, 12, 6, dk ? 0xFF334155U : 0xFFCBD5E1U);
    if (done_w > 4) g_api->fill_rrect_fn(bx + 38, by + 140, done_w, 12, 6, p->finished ? 0xFF16A34AU : 0xFF0078D4U);

    char sub[48], nb[16];
    s_copy(sub, p->finished ? "Session complete!  Completed: " : "Completed sessions: ", sizeof(sub));
    i_toa(p->sessions_done, nb, sizeof(nb)); s_cat(sub, nb, sizeof(sub));
    g_api->draw_text_fn(F12_REG, bx + 38, by + 160, dk ? 0xFF94A3B8U : 0xFF64748BU, sub);

    /* Controls */
    g_api->draw_button_fn(bx + 18, by + 196, 110, 36, p->running ? "Pause" : "Start", true, mx, my);
    g_api->draw_button_fn(bx + 138, by + 196, 86, 36, "Reset", false, mx, my);
    g_api->draw_button_fn(bx + 234, by + 196, 50, 36, "-1m", false, mx, my);
    g_api->draw_button_fn(bx + 292, by + 196, 50, 36, "+1m", false, mx, my);
}

static void po_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bw; (void)bh;
    PomodoroApp *p = g_po; if (!p || ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;
    if (pt_in(ev->mx, ev->my, bx + 18, by + 16, 102, 32)) { po_set_preset(p, 25); return; }
    if (pt_in(ev->mx, ev->my, bx + 128, by + 16, 98, 32)) { po_set_preset(p, 5); return; }
    if (pt_in(ev->mx, ev->my, bx + 234, by + 16, 108, 32)) { po_set_preset(p, 15); return; }

    if (pt_in(ev->mx, ev->my, bx + 18, by + 196, 110, 36)) {
        if (p->finished) po_set_preset(p, p->preset_min);
        p->running = !p->running;
        p->last_tick_ms = (uint32_t)g_api->timer_ms_fn();
        return;
    }
    if (pt_in(ev->mx, ev->my, bx + 138, by + 196, 86, 36)) { po_set_preset(p, p->preset_min); return; }
    if (pt_in(ev->mx, ev->my, bx + 234, by + 196, 50, 36)) { po_set_preset(p, p->preset_min - 1); return; }
    if (pt_in(ev->mx, ev->my, bx + 292, by + 196, 50, 36)) { po_set_preset(p, p->preset_min + 1); return; }
}

static void po_close(void *win) { (void)win; if (g_po) { g_api->free_fn(g_po); g_po = NULL; } }

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_po = (PomodoroApp *)api->malloc_fn(sizeof(PomodoroApp));
    m_set(g_po, 0, sizeof(PomodoroApp));
    po_set_preset(g_po, 25);
    api->win_create_fn("pomodoro", "Focus Timer (.NOSP)", 360, 260, g_po, po_render, po_ev, po_close);
}
