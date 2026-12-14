#include "nosp_sdk.h"

typedef struct {
    int  wave; /* 0=Square/AC97, 1=Bright, 2=Warm */
    int  last_key;
    char last_note[16];
} PianoApp;

static PianoApp *g_pi = NULL;

static const int NOTE_FREQ[14] = {
    262, 294, 330, 349, 392, 440, 494,
    523, 587, 659, 698, 784, 880, 988
};
static const char * const NOTE_NAME[14] = {
    "C4", "D4", "E4", "F4", "G4", "A4", "B4",
    "C5", "D5", "E5", "F5", "G5", "A5", "B5"
};
static const char KEY_MAP[14] = {
    'a', 's', 'd', 'f', 'g', 'h', 'j',
    'k', 'l', 'q', 'w', 'e', 'r', 't'
};

static void pi_play(PianoApp *p, int idx) {
    if (idx < 0 || idx >= 14) return;
    p->last_key = idx;
    s_copy(p->last_note, NOTE_NAME[idx], sizeof(p->last_note));
    int freq = NOTE_FREQ[idx];
    if (p->wave == 1) freq = freq * 2;
    else if (p->wave == 2 && freq > 160) freq = freq / 2;
    g_api->audio_tone_fn(freq, 180);
}

static void pi_render(void *win, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    PianoApp *p = g_pi; if (!p) return;
    bool dk = g_api->is_dark_fn();
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);

    g_api->fill_rrect_fn(bx + 12, by + 10, bw - 24, 46, 10, dk ? 0xFF1E293BU : 0xFFEFF4FAU);
    char hdr[48];
    s_copy(hdr, "AC'97 Synth   Note: ", sizeof(hdr));
    s_cat(hdr, p->last_note[0] ? p->last_note : "--", sizeof(hdr));
    g_api->draw_text_fn(F14_BLD, bx + 22, by + 24, dk ? C_TXT_DK : C_TXT_LT, hdr);

    const char *oct[3] = {"Mid", "High", "Low"};
    for (int w = 0; w < 3; w++) {
        g_api->draw_button_fn(bx + bw - 208 + w * 64, by + 16, 58, 32, oct[w], p->wave == w, mx, my);
    }

    int kw = 34, kh = 156, gap = 3;
    int kx0 = bx + (bw - (14 * kw + 13 * gap)) / 2;
    int ky0 = by + 68;
    for (int i = 0; i < 14; i++) {
        int kx = kx0 + i * (kw + gap);
        bool hov = pt_in(mx, my, kx, ky0, kw, kh);
        bool act = (p->last_key == i);
        uint32_t bg = act ? 0xFF38BDF8U : (hov ? 0xFFE0F2FEU : 0xFFFFFFFFU);
        g_api->fill_rrect_fn(kx, ky0, kw, kh, 6, bg);
        g_api->draw_text_fn(F14_BLD, kx + 9, ky0 + kh - 40, 0xFF0F172AU, NOTE_NAME[i]);
        char ks[2] = {(char)(KEY_MAP[i] - 32), 0};
        g_api->draw_text_fn(F12_REG, kx + 12, ky0 + kh - 20, 0xFF64748BU, ks);
    }

    /* Decorative black sharps */
    for (int i = 0; i < 13; i++) {
        int mod = i % 7;
        if (mod == 2 || mod == 6) continue;
        int sx = kx0 + i * (kw + gap) + kw - 9;
        g_api->fill_rrect_fn(sx, ky0, 20, 92, 4, 0xFF0F172AU);
    }
}

static void pi_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    PianoApp *p = g_pi; if (!p) return;
    if (ev->type == EV_KEY_DOWN) {
        char c = ev->ch;
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        for (int i = 0; i < 14; i++) {
            if (KEY_MAP[i] == c) { pi_play(p, i); return; }
        }
        return;
    }
    if (ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;
    for (int w = 0; w < 3; w++) {
        if (pt_in(ev->mx, ev->my, bx + bw - 208 + w * 64, by + 16, 58, 32)) {
            p->wave = w;
            return;
        }
    }
    int kw = 34, kh = 156, gap = 3;
    int kx0 = bx + (bw - (14 * kw + 13 * gap)) / 2;
    int ky0 = by + 68;
    for (int i = 0; i < 14; i++) {
        if (pt_in(ev->mx, ev->my, kx0 + i * (kw + gap), ky0, kw, kh)) {
            pi_play(p, i);
            return;
        }
    }
}

static void pi_close(void *win) { (void)win; if (g_pi) { g_api->free_fn(g_pi); g_pi = NULL; } }

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_pi = (PianoApp *)api->malloc_fn(sizeof(PianoApp));
    m_set(g_pi, 0, sizeof(PianoApp));
    g_pi->last_key = -1;
    api->win_create_fn("piano", "Nova Piano (.NOSP)", 548, 250, g_pi, pi_render, pi_ev, pi_close);
}
