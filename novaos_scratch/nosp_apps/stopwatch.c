#include "nosp_sdk.h"

typedef struct {
    bool     running;
    uint32_t elapsed_ms;
    uint32_t last_ms;
    uint32_t laps[6];
    int      lap_count;
} StopwatchApp;

static StopwatchApp *g_sw = NULL;

static void sw_fmt(uint32_t ms, char *out, size_t sz) {
    int sec = (int)(ms / 1000U);
    int mm = sec / 60, ss = sec % 60, ds = (int)((ms % 1000U) / 10U);
    char b[16];
    out[0] = (char)('0' + (mm / 10) % 10);
    out[1] = (char)('0' + (mm % 10));
    out[2] = ':';
    out[3] = (char)('0' + (ss / 10));
    out[4] = (char)('0' + (ss % 10));
    out[5] = '.';
    out[6] = (char)('0' + (ds / 10));
    out[7] = (char)('0' + (ds % 10));
    out[8] = '\0';
    (void)b; (void)sz;
}

static void sw_render(void *win, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    StopwatchApp *s = g_sw; if (!s) return;
    bool dk = g_api->is_dark_fn();
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);

    if (s->running) {
        uint32_t now = (uint32_t)g_api->timer_ms_fn();
        s->elapsed_ms += (now - s->last_ms);
        s->last_ms = now;
    }

    char tb[24]; sw_fmt(s->elapsed_ms, tb, sizeof(tb));
    g_api->fill_rrect_fn(bx + 16, by + 16, bw - 32, 68, 12, dk ? 0xFF1E293BU : 0xFFEFF4FAU);
    g_api->draw_text_fn(F22_BLD, bx + 95, by + 36, 0xFF0078D4U, tb);

    g_api->draw_button_fn(bx + 16, by + 96, 96, 34, s->running ? "Pause" : "Start", true, mx, my);
    g_api->draw_button_fn(bx + 120, by + 96, 86, 34, "Lap", false, mx, my);
    g_api->draw_button_fn(bx + 214, by + 96, 86, 34, "Reset", false, mx, my);

    for (int i = 0; i < s->lap_count; i++) {
        char lb[32], nb[16], lt[24];
        s_copy(lb, "Lap ", sizeof(lb)); i_toa(i + 1, nb, sizeof(nb)); s_cat(lb, nb, sizeof(lb));
        s_cat(lb, ":  ", sizeof(lb)); sw_fmt(s->laps[i], lt, sizeof(lt)); s_cat(lb, lt, sizeof(lb));
        g_api->draw_text_fn(F12_REG, bx + 20, by + 144 + i * 20, dk ? C_TXT_DK : C_TXT_LT, lb);
    }
}

static void sw_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bw; (void)bh;
    StopwatchApp *s = g_sw; if (!s || ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;
    if (pt_in(ev->mx, ev->my, bx + 16, by + 96, 96, 34)) {
        s->running = !s->running; s->last_ms = (uint32_t)g_api->timer_ms_fn(); return;
    }
    if (pt_in(ev->mx, ev->my, bx + 120, by + 96, 86, 34)) {
        if (s->lap_count < 6) s->laps[s->lap_count++] = s->elapsed_ms;
        return;
    }
    if (pt_in(ev->mx, ev->my, bx + 214, by + 96, 86, 34)) {
        s->running = false; s->elapsed_ms = 0; s->lap_count = 0;
    }
}

static void sw_close(void *win) { (void)win; if (g_sw) { g_api->free_fn(g_sw); g_sw = NULL; } }

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_sw = (StopwatchApp *)api->malloc_fn(sizeof(StopwatchApp));
    m_set(g_sw, 0, sizeof(StopwatchApp));
    api->win_create_fn("stopwatch", "Stopwatch (.NOSP)", 320, 280, g_sw, sw_render, sw_ev, sw_close);
}
