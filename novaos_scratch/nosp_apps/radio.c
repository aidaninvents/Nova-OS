#include "nosp_sdk.h"

typedef struct {
    int  station;
    bool playing;
    uint32_t last_ms;
    int  step;
} RadioApp;

static RadioApp *g_rd = NULL;
static const char *STATIONS[5] = { "Ambient Pad FM", "Lo-Fi Study Beats", "Chiptune 8-Bit", "Deep Space 432Hz", "Synthwave Night" };
static const int NOTES[5][4] = {
    { 261, 329, 392, 523 },
    { 220, 261, 329, 293 },
    { 523, 659, 784, 659 },
    { 196, 246, 293, 392 },
    { 293, 349, 440, 587 },
};

static void rd_render(void *win, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    RadioApp *r = g_rd; if (!r) return;
    bool dk = g_api->is_dark_fn();
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);

    if (r->playing) {
        uint32_t now = (uint32_t)g_api->timer_ms_fn();
        if (now - r->last_ms >= 550U) {
            r->last_ms = now;
            g_api->audio_tone_fn(NOTES[r->station][r->step & 3], 180);
            r->step++;
        }
    }

    g_api->draw_text_fn(F14_BLD, bx + 16, by + 14, dk ? C_TXT_DK : C_TXT_LT, "Nova Radio (AC97/HDA)");
    for (int i = 0; i < 5; i++) {
        int y = by + 48 + i * 36;
        bool act = (r->station == i);
        g_api->fill_rrect_fn(bx + 16, y, bw - 32, 30, 8, act ? 0xFF7C3AEDU : (dk ? 0xFF1E293BU : 0xFFEFF4FAU));
        g_api->draw_text_fn(F14_BLD, bx + 26, y + 8, act ? 0xFFFFFFFFU : (dk ? C_TXT_DK : C_TXT_LT), STATIONS[i]);
    }
    g_api->draw_button_fn(bx + 16, by + 236, 140, 34, r->playing ? "Stop Radio" : "Play Station", true, mx, my);
}

static void rd_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    RadioApp *r = g_rd; if (!r || ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;
    for (int i = 0; i < 5; i++) {
        if (pt_in(ev->mx, ev->my, bx + 16, by + 48 + i * 36, bw - 32, 30)) { r->station = i; return; }
    }
    if (pt_in(ev->mx, ev->my, bx + 16, by + 236, 140, 34)) {
        r->playing = !r->playing; r->last_ms = (uint32_t)g_api->timer_ms_fn();
    }
}

static void rd_close(void *win) { (void)win; if (g_rd) { g_api->free_fn(g_rd); g_rd = NULL; } }

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_rd = (RadioApp *)api->malloc_fn(sizeof(RadioApp));
    m_set(g_rd, 0, sizeof(RadioApp));
    api->win_create_fn("radio", "Nova Radio (.NOSP)", 340, 290, g_rd, rd_render, rd_ev, rd_close);
}
