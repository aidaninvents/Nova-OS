#include "nosp_sdk.h"

#define SR 22050
#define TRACK_CNT 4

typedef struct {
    int      track;
    bool     playing;
    int      step;
    uint32_t last_ms;
    int16_t *pcm;
    uint8_t  bars[16];
    bool     wav_mode;
    uint8_t *wav_buf;
    size_t   wav_len;
    size_t   wav_data_off;
    size_t   wav_data_len;
    size_t   wav_pos;
    uint32_t wav_rate;
    int      wav_ch;
    int      wav_bits;
    char     wav_name[96];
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

static bool mu_load_wav(MusicApp *m, const char *path) {
    if (!path || !path[0] || !g_api->vfs_read_fn) return false;
    uint8_t *buf = NULL; size_t len = 0;
    if (!g_api->vfs_read_fn(path, &buf, &len) || !buf || len < 44) {
        if (buf) g_api->free_fn(buf);
        return false;
    }
    if (memcmp(buf, "RIFF", 4) != 0 || memcmp(buf + 8, "WAVE", 4) != 0) {
        g_api->free_fn(buf);
        return false;
    }
    uint32_t rate = 22050; int ch = 1, bits = 16;
    size_t doff = 0, dlen = 0, pos = 12;
    while (pos + 8 <= len) {
        uint32_t csz = (uint32_t)buf[pos+4] | ((uint32_t)buf[pos+5]<<8) | ((uint32_t)buf[pos+6]<<16) | ((uint32_t)buf[pos+7]<<24);
        if (memcmp(buf + pos, "fmt ", 4) == 0 && pos + 24 <= len) {
            ch = (int)(buf[pos+10] | (buf[pos+11]<<8));
            rate = (uint32_t)buf[pos+12] | ((uint32_t)buf[pos+13]<<8) | ((uint32_t)buf[pos+14]<<16) | ((uint32_t)buf[pos+15]<<24);
            bits = (int)(buf[pos+22] | (buf[pos+23]<<8));
        } else if (memcmp(buf + pos, "data", 4) == 0) {
            doff = pos + 8;
            dlen = (doff + csz <= len) ? csz : (len - doff);
            break;
        }
        pos += 8 + csz + (csz & 1);
    }
    if (!doff || !dlen) { g_api->free_fn(buf); return false; }
    if (m->wav_buf) g_api->free_fn(m->wav_buf);
    m->wav_buf = buf; m->wav_len = len;
    m->wav_data_off = doff; m->wav_data_len = dlen; m->wav_pos = 0;
    m->wav_rate = rate ? rate : 22050;
    m->wav_ch = (ch == 2) ? 2 : 1;
    m->wav_bits = (bits == 8) ? 8 : 16;
    m->wav_mode = true; m->playing = true;
    const char *sl = path;
    for (const char *p = path; *p; p++) if (*p == '\\' || *p == '/') sl = p + 1;
    s_copy(m->wav_name, sl, sizeof(m->wav_name));
    return true;
}

static void mu_play_step(MusicApp *m) {
    if (m->wav_mode && m->wav_buf && g_api->audio_play_fn) {
        size_t bps = (size_t)m->wav_ch * (size_t)(m->wav_bits / 8);
        size_t want_frames = m->wav_rate / 4U; /* ~250 ms chunk */
        if (want_frames < 512) want_frames = 512;
        if (want_frames > 12000) want_frames = 12000;
        size_t avail_bytes = (m->wav_pos < m->wav_data_len) ? (m->wav_data_len - m->wav_pos) : 0;
        size_t frames = avail_bytes / bps;
        if (frames > want_frames) frames = want_frames;
        if (frames == 0) { m->wav_pos = 0; m->playing = false; return; }
        const uint8_t *src = m->wav_buf + m->wav_data_off + m->wav_pos;
        if (m->wav_bits == 16 && m->pcm) {
            for (size_t i = 0; i < frames; i++) {
                int16_t l = (int16_t)((uint16_t)src[i*bps] | ((uint16_t)src[i*bps+1]<<8));
                int16_t r = (m->wav_ch == 2) ? (int16_t)((uint16_t)src[i*bps+2] | ((uint16_t)src[i*bps+3]<<8)) : l;
                m->pcm[i*2] = l; m->pcm[i*2+1] = r;
            }
            g_api->audio_play_fn(m->pcm, frames, m->wav_rate, 2);
        } else if (m->wav_bits == 8 && m->pcm) {
            for (size_t i = 0; i < frames; i++) {
                int16_t l = (int16_t)(((int)src[i*bps] - 128) << 8);
                int16_t r = (m->wav_ch == 2) ? (int16_t)(((int)src[i*bps+1] - 128) << 8) : l;
                m->pcm[i*2] = l; m->pcm[i*2+1] = r;
            }
            g_api->audio_play_fn(m->pcm, frames, m->wav_rate, 2);
        }
        m->wav_pos += frames * bps;
        for (int i = 0; i < 16; i++) m->bars[i] = (uint8_t)(20 + ((m->wav_pos + (size_t)i * 37) % 72));
        return;
    }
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
    g_api->draw_text_fn(F14_BLD, bx + 28, by + 22, 0xFF38BDF8U, m->wav_mode ? m->wav_name : TRACK_NAMES[m->track]);
    g_api->draw_text_fn(F12_REG, bx + 28, by + 44, 0xFF94A3B8U,
                        m->playing ? (m->wav_mode ? "Playing WAV Audio File (AC'97)..." : "Intel AC'97 Hardware Synth Playing...") : "Paused - Press Play");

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
        m->playing = false; m->step = 0; m->wav_pos = 0;
    } else {
        for (int t = 0; t < TRACK_CNT; t++) {
            if (pt_in(ev->mx, ev->my, bx + 16, by + 200 + t * 38, bw - 32, 32)) {
                m->wav_mode = false;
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
        if (g_mu->wav_buf) g_api->free_fn(g_mu->wav_buf);
        if (g_mu->pcm) g_api->free_fn(g_mu->pcm);
        g_api->free_fn(g_mu);
        g_mu = NULL;
    }
}

void app_main(const NovaAppApi *api, const char *arg) {
    g_api = api;
    g_mu = (MusicApp *)api->malloc_fn(sizeof(MusicApp));
    m_set(g_mu, 0, sizeof(MusicApp));
    g_mu->pcm = (int16_t *)api->malloc_fn(12000U * 4U);
    if (arg && arg[0]) {
        if (mu_load_wav(g_mu, arg)) {
            g_mu->playing = true;
            g_mu->last_ms = (uint32_t)api->timer_ms_fn();
            mu_play_step(g_mu);
        }
    }
    api->win_create_fn("musicplayer", "Music Player (.NOSP)", 450, 376, g_mu, mu_render, mu_ev, mu_close);
}
