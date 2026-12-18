#include "nosp_sdk.h"

typedef struct {
    bool     grid[4][8];
    bool     playing;
    int      step;
    int      bpm;
    uint64_t last_ms;
} SynthBeatApp;

static SynthBeatApp *g_sb = NULL;
static const char *SB_NAMES[4] = { "Bass", "Lead", "Chime", "Kick" };
static const int   SB_FREQS[4] = { 130, 330, 660, 90 };
static const uint32_t SB_COLS[4] = { 0xFF0EA5E9U, 0xFF22C55EU, 0xFFEAB308U, 0xFFEF4444U };

static void sb_render(void *win, int bx, int by, int bw, int bh) {
    (void)win;
    SynthBeatApp *s = g_sb; if (!s) return;
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);
    bool dk = g_api->is_dark_fn();

    if (s->playing) {
        uint64_t now = g_api->timer_ms_fn();
        uint64_t step_ms = (uint64_t)(15000 / (s->bpm > 40 ? s->bpm : 120));
        if (now - s->last_ms >= step_ms) {
            s->last_ms = now;
            s->step = (s->step + 1) % 8;
            if (g_api->audio_tone_fn) {
                for (int r = 0; r < 4; r++) {
                    if (s->grid[r][s->step]) { g_api->audio_tone_fn(SB_FREQS[r], 45); break; }
                }
            }
        }
    }

    g_api->fill_rect_fn(bx, by, bw, bh, dk ? 0xFF0F172AU : 0xFFF1F5F9U);
    g_api->draw_text_fn(F14_BLD, bx + 16, by + 14, dk ? 0xFFF8FAFCU : 0xFF0F172AU, "SynthBeat 8-Step Sequencer");
    g_api->draw_button_fn(bx + 16, by + 44, 96, 30, s->playing ? "Stop" : "Play", s->playing, mx, my);
    char bstr[24]; s_copy(bstr, "BPM: ", sizeof(bstr));
    char nb[12]; i_toa(s->bpm, nb, sizeof(nb)); s_cat(bstr, nb, sizeof(bstr));
    g_api->draw_button_fn(bx + 122, by + 44, 96, 30, bstr, false, mx, my);
    g_api->draw_button_fn(bx + 228, by + 44, 80, 30, "Clear", false, mx, my);

    for (int r = 0; r < 4; r++) {
        int ry = by + 92 + r * 44;
        g_api->draw_text_fn(F12_REG, bx + 16, ry + 11, dk ? 0xFFCBD5E1U : 0xFF334155U, SB_NAMES[r]);
        for (int c = 0; c < 8; c++) {
            int cx = bx + 78 + c * 46;
            bool on = s->grid[r][c];
            bool cur = s->playing && (s->step == c);
            uint32_t bg = on ? SB_COLS[r] : (dk ? 0xFF1E293BU : 0xFFE2E8F0U);
            g_api->fill_rrect_fn(cx, ry, 38, 34, 6, bg);
            if (cur) g_api->fill_rect_fn(cx + 6, ry + 28, 26, 3, 0xFFFFFFFFU);
        }
    }
}

static void sb_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bw; (void)bh;
    SynthBeatApp *s = g_sb; if (!s) return;
    if (ev->type == EV_MOUSE_DOWN && ev->btn == 1) {
        if (pt_in(ev->mx, ev->my, bx + 16, by + 44, 96, 30)) {
            s->playing = !s->playing;
            s->last_ms = g_api->timer_ms_fn();
            return;
        }
        if (pt_in(ev->mx, ev->my, bx + 122, by + 44, 96, 30)) {
            s->bpm += 20; if (s->bpm > 180) s->bpm = 80;
            return;
        }
        if (pt_in(ev->mx, ev->my, bx + 228, by + 44, 80, 30)) {
            m_set(s->grid, 0, sizeof(s->grid));
            return;
        }
        for (int r = 0; r < 4; r++) {
            int ry = by + 92 + r * 44;
            for (int c = 0; c < 8; c++) {
                int cx = bx + 78 + c * 46;
                if (pt_in(ev->mx, ev->my, cx, ry, 38, 34)) {
                    s->grid[r][c] = !s->grid[r][c];
                    if (s->grid[r][c] && g_api->audio_tone_fn) g_api->audio_tone_fn(SB_FREQS[r], 40);
                    return;
                }
            }
        }
    }
}

static void sb_close(void *win) {
    (void)win;
    if (g_sb) { g_api->free_fn(g_sb); g_sb = NULL; }
}

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_sb = (SynthBeatApp *)api->malloc_fn(sizeof(SynthBeatApp));
    m_set(g_sb, 0, sizeof(SynthBeatApp));
    g_sb->bpm = 120;
    g_sb->grid[3][0] = g_sb->grid[3][4] = true;
    g_sb->grid[0][2] = g_sb->grid[0][6] = true;
    g_sb->grid[2][1] = g_sb->grid[2][5] = true;
    api->win_create_fn("synthbeat", "SynthBeat Sequencer", 468, 286, g_sb, sb_render, sb_ev, sb_close);
}
