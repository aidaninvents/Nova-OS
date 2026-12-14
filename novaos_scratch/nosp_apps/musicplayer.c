#include "nosp_sdk.h"

#define SR 22050
#define TRACK_CNT 4

typedef struct {
    int  track;
    bool playing;
    int  step;
    uint32_t last_ms;
    int16_t *pcm;
    uint8_t bars[16];
} MusicApp;

static MusicApp *g_mu = NULL;
static const char *TRACK_NAMES[TRACK_CNT] = {
    "Nova Horizon (Synth Wave)",
    "Aero Glass Chimes (Ambient)",
    "Retro Chip 8-Bit Groove",
    "Starlight Arpeggio (Keys)"
};
static const int NOTES[TRACK_CNT][16] = {
    {261, 329, 392, 523, 493, 392, 329, 293, 349, 440, 523, 659, 587, 493, 392, 329},
    {523, 659, 784, 987, 784, 659, 587, 740, 880, 987, 880, 740, 659, 587, 493, 523},
    {330, 330, 0,   330, 0,   262, 330, 392, 0,   196, 0,   262, 0,   196, 165, 220},
    {440, 523, 659, 880, 659, 523, 440, 392, 493, 587, 784, 987, 784, 587, 493, 440}
};

static void mu_play_step(MusicApp *m) {
    int hz = NOTES[m->track][m->step & 15];
    for (int i = 0; i < 16; i++) {
        m->bars[i] = (uint8_t)(16 + ((hz * (i + 3) + (m->step * 29)) % 76));
    }
    if (hz > 0 && m->pcm && g_api->audio_play_fn) {
        int frames = 4400; /* ~200 ms stereo 22050 Hz */
        int period = SR / hz;
        if (period < 4) period = 4;
        for (int i = 0; i < frames; i++) {
            int ph = i % period;
            int32_t v = (ph < period / 2) ? 5500 : -5500;
            if (m->track == 1 || m->track == 3) {
                int half = period / 2;
                int dist = (ph < half) ? ph : (period - ph);
                v = (dist * 12000) / half - 6000;
            }
            if (i > frames - 800) v = (v * (frames - i)) / 800;
            m->pcm[i * 2] = (int16_t)v;
            m->pcm[i * 2 + 1] = (int16_t)v;
        }
        g_api->audio_play_fn(m->pcm, (size_t)frames, SR, 2);
    }
    m->step = (m->step + 1) & 15;
}

static void mu_render(void *win, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    MusicApp *m = g_mu; if (!m) return;
    bool dk = g_api->is_dark_fn();
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);

    if (m->playing) {
        uint32_t now = (uint32_t)g_api->timer_ms_fn();
        if (now - m->last_ms >= 230U) { m->last_ms = now; mu_play_step(m); }
    }

    g_api->fill_rrect_fn(bx + 16, by + 12, bw - 32, 130, 12, 0xFF0F172AU);
    g_api->draw_text_fn(F14_BLD, bx + 28, by + 22, 0xFF38BDF8U, TRACK_NAMES[m->track]);
    g_api->draw_text_fn(F12_REG, bx + 28, by + 44, 0xFF94A3B8U,
                        m->playing ? "Intel AC'97 Hardware Synth Playing..." : "Paused - Press Play");

    for (int i = 0; i < 16; i++) {
        int h = m->playing ? (int)m->bars[i] : 14;
        uint32_t col = (i % 3 == 0) ? 0xFF38BDF8U : ((i % 3 == 1) ? 0xFF818CF8U : 0xFFE11D48U);
        g_api->fill_rrect_fn(bx + 32 + i * 24, by + 132 - h, 16, h, 4, col);
    }

    g_api->draw_button_fn(bx + 16, by + 154, 110, 34, m->playing ? "Pause" : "Play Track", true, mx, my);
    g_api->draw_button_fn(bx + 136, by + 154, 110, 34, "Stop", false, mx, my);

    for (int t = 0; t < TRACK_CNT; t++) {
        int ry = by + 200 + t * 38;
        bool cur = (t == m->track);
        g_api->fill_rrect_fn(bx + 16, ry, bw - 32, 32, 8, cur ? 0xFF0078D4U : (dk ? 0xFF1E293BU : 0xFFF1F5F9U));
        g_api->draw_text_fn(F14_REG, bx + 28, ry + 7, cur ? 0xFFFFFFFFU : (dk ? C_TXT_DK : C_TXT_LT), TRACK_NAMES[t]);
    }
}

static void mu_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bw; (void)bh;
    MusicApp *m = g_mu; if (!m || ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;
    if (pt_in(ev->mx, ev->my, bx + 16, by + 154, 110, 34)) {
        m->playing = !m->playing;
        m->last_ms = (uint32_t)g_api->timer_ms_fn();
        if (m->playing) mu_play_step(m);
    } else if (pt_in(ev->mx, ev->my, bx + 136, by + 154, 110, 34)) {
        m->playing = false; m->step = 0;
    } else {
        for (int t = 0; t < TRACK_CNT; t++) {
            if (pt_in(ev->mx, ev->my, bx + 16, by + 200 + t * 38, bw - 32, 32)) {
                m->track = t; m->step = 0; m->playing = true;
                m->last_ms = (uint32_t)g_api->timer_ms_fn();
                mu_play_step(m);
                return;
            }
        }
    }
}

static void mu_close(void *win) {
    (void)win;
    if (g_mu) {
        if (g_mu->pcm) g_api->free_fn(g_mu->pcm);
        g_api->free_fn(g_mu);
        g_mu = NULL;
    }
}

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_mu = (MusicApp *)api->malloc_fn(sizeof(MusicApp));
    m_set(g_mu, 0, sizeof(MusicApp));
    g_mu->pcm = (int16_t *)api->malloc_fn(4500U * 4U);
    api->win_create_fn("musicplayer", "Music Player (.NOSP)", 450, 376, g_mu, mu_render, mu_ev, mu_close);
}
