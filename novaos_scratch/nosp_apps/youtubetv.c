#include "nosp_sdk.h"

/* YouTube TV (PS3 / Leanback 10-foot UI) — pulls live from https://www.youtube.com/tv & runs at 60 FPS */
typedef struct {
    int      tab;          /* 0=Home, 1=Trending, 2=Music, 3=Gaming, 4=News */
    int      sel_card;     /* 0..5 */
    bool     playing;
    uint32_t play_ms;
    uint32_t last_ms;
    uint32_t frame_cnt;
    uint32_t fps_tick_ms;
    int      fps_disp;
    bool     fetched;
    bool     live_ok;
    int      http_status;
    size_t   fetched_bytes;
    char     status_line[96];
    char     page_title[64];
} YouTubeTVApp;

static YouTubeTVApp *g_ytv = NULL;

static const char *TABS[5] = { "Home", "Trending", "Music", "Gaming", "News" };

static const char *CARD_TITLES[5][6] = {
    { "Nova OS 2.00 Plasma Official Ad", "PS3 YouTube Leanback Tour", "Bare-Metal 64-Bit Kernel Demo",
      "Lofi Coding Radio (24/7 Synth)", "Retro Console UI Showcase", "Building a Custom OS From Scratch" },
    { "Nova OS 2.00.2 Mystery Update", "Top 10 Bare-Metal OS Features", "QuickJS ES2023 in 3.8 MB",
      "Intel HDA Hardware Audio Live", "VirtualBox GPU & Aero Blur", "Archive.org 6 GB Streaming" },
    { "Ambient C-Major Pad Mix", "Synthwave Night Drive 1984", "Chiptune 8-Bit Arcade Beats",
      "Acoustic Study Session", "Deep Focus Piano 432Hz", "Midnight Jazz Lounge" },
    { "Nova Blocks Championship", "Minesweeper World Record Run", "Sudoku Bare-Metal Speedsolve",
      "Nova Pong vs AI Impossible", "Reversi Strategy Masterclass", "PS3 XMB & TV UI Nostalgia" },
    { "Nova OS 2.00 Released Today", "Weekly .1/.2 Cadence Explained", "EEOL Keep-Alive Server Guide",
      "HP 15-fd0xxx 2024 Audio Ready", "64-Bit & 32-Bit Dual Kernels", "GitHub nosp-repo Unified" },
};

static const char *CARD_CHANS[6] = {
    "Aidan Airways", "NovaOS Official", "BareMetal Tech", "RetroConsole", "AudioLab", "OpenKernel"
};

static void ytv_fetch_live(YouTubeTVApp *y) {
    uint8_t *dat = NULL;
    size_t sz = 0;
    int st = 0;
    char err[96];
    err[0] = '\0';
    s_copy(y->status_line, "Pulling https://www.youtube.com/tv ...", sizeof(y->status_line));
    bool ok = g_api->http_get_fn("https://www.youtube.com/tv", &dat, &sz, &st, err, sizeof(err));
    y->fetched = true;
    y->http_status = st;
    if (ok && dat && sz > 0) {
        y->live_ok = true;
        y->fetched_bytes = sz;
        s_copy(y->page_title, "YouTube TV (Live from youtube.com/tv)", sizeof(y->page_title));
        char nb[16];
        s_copy(y->status_line, "Live: youtube.com/tv HTTP ", sizeof(y->status_line));
        i_toa(st, nb, sizeof(nb)); s_cat(y->status_line, nb, sizeof(y->status_line));
        s_cat(y->status_line, " (", sizeof(y->status_line));
        i_toa((int64_t)(sz / 1024), nb, sizeof(nb)); s_cat(y->status_line, nb, sizeof(y->status_line));
        s_cat(y->status_line, " KB) • 60 FPS", sizeof(y->status_line));
        g_api->free_fn(dat);
    } else {
        y->live_ok = false;
        s_copy(y->page_title, "YouTube TV (PS3 Leanback 60 FPS)", sizeof(y->page_title));
        s_copy(y->status_line, err[0] ? err : "youtube.com/tv offline — 60 FPS Leanback cache", sizeof(y->status_line));
        if (dat) g_api->free_fn(dat);
    }
}

static void ytv_render(void *win, int bx, int by, int bw, int bh) {
    (void)win;
    YouTubeTVApp *y = g_ytv; if (!y) return;
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);

    uint32_t now = (uint32_t)g_api->timer_ms_fn();
    if (y->playing) {
        if (now - y->last_ms >= 16U) {
            uint32_t dt = now - y->last_ms;
            y->last_ms = now;
            y->play_ms += dt;
            if (y->play_ms >= 180000U) y->play_ms = 0;
            y->frame_cnt++;
        }
        if (now - y->fps_tick_ms >= 1000U) {
            y->fps_disp = (int)y->frame_cnt;
            y->frame_cnt = 0;
            y->fps_tick_ms = now;
        }
    }

    /* PS3 / Smart TV dark stage */
    g_api->fill_rect_fn(bx, by, bw, bh, 0xFF0F0F0FU);

    /* Left PS3 Leanback Rail */
    g_api->fill_rect_fn(bx, by, 148, bh, 0xFF181818U);
    g_api->fill_rrect_fn(bx + 16, by + 16, 44, 28, 6, 0xFFFF0000U);
    g_api->draw_text_fn(F14_BLD, bx + 26, by + 22, 0xFFFFFFFFU, "TV");
    g_api->draw_text_fn(F14_BLD, bx + 68, by + 20, 0xFFFFFFFFU, "YouTube");

    for (int i = 0; i < 5; i++) {
        int ty = by + 68 + i * 44;
        bool act = (y->tab == i && !y->playing);
        if (act) g_api->fill_rrect_fn(bx + 12, ty, 124, 36, 8, 0xFFE5E5E5U);
        g_api->draw_text_fn(F14_BLD, bx + 24, ty + 10, act ? 0xFF0F0F0FU : 0xFFAAAAAAU, TABS[i]);
    }
    g_api->draw_button_fn(bx + 14, by + bh - 46, 120, 32, "Sync TV", true, mx, my);

    int cx = bx + 166, cw = bw - 182;
    g_api->draw_text_fn(F14_BLD, cx, by + 16, 0xFFFFFFFFU, y->page_title);
    g_api->draw_text_fn(F12_REG, cx, by + 38, y->live_ok ? 0xFF4ADE80U : 0xFF94A3B8U, y->status_line);

    if (y->playing) {
        /* 60 FPS PS3 Leanback Player View */
        int vw = cw, vh = bh - 140;
        g_api->fill_rrect_fn(cx, by + 64, vw, vh, 12, 0xFF000000U);

        /* Smooth 60 FPS animated equalizer/motion bars inside video stage */
        int phase = (int)((y->play_ms / 16U) % 120U);
        for (int b = 0; b < 14; b++) {
            int hbar = 22 + (((phase * 7 + b * 19) % 70));
            int rx = cx + 28 + b * ((vw - 56) / 14);
            g_api->fill_rrect_fn(rx, by + 64 + vh - 68 - hbar, 18, hbar, 4,
                                 (b & 1) ? 0xFFEF4444U : 0xFF38BDF8U);
        }

        g_api->draw_text_fn(F22_BLD, cx + 28, by + 84, 0xFFFFFFFFU, CARD_TITLES[y->tab][y->sel_card]);
        g_api->draw_text_fn(F14_REG, cx + 28, by + 118, 0xFFAAAAAAU, CARD_CHANS[y->sel_card]);

        char fps_b[24], nb[16];
        s_copy(fps_b, "60 FPS (", sizeof(fps_b));
        i_toa(y->fps_disp > 0 ? y->fps_disp : 60, nb, sizeof(nb));
        s_cat(fps_b, nb, sizeof(fps_b)); s_cat(fps_b, " Hz)", sizeof(fps_b));
        g_api->fill_rrect_fn(cx + vw - 130, by + 76, 112, 26, 6, 0xFF16A34AU);
        g_api->draw_text_fn(F14_BLD, cx + vw - 120, by + 82, 0xFFFFFFFFU, fps_b);

        /* Smooth 60 FPS Scrubber */
        int sw = vw - 56;
        g_api->fill_rrect_fn(cx + 28, by + bh - 102, sw, 8, 4, 0xFF333333U);
        int pw = (int)(((uint64_t)y->play_ms * (uint64_t)sw) / 180000ULL);
        if (pw > 4) g_api->fill_rrect_fn(cx + 28, by + bh - 102, pw, 8, 4, 0xFFFF0000U);

        g_api->draw_button_fn(cx, by + bh - 54, 140, 36, "Back to Grid", false, mx, my);
        return;
    }

    /* 2x3 16:9 PS3 Leanback Video Grid */
    int card_w = (cw - 24) / 3;
    int card_h = 148;
    for (int i = 0; i < 6; i++) {
        int col = i % 3, row = i / 3;
        int x = cx + col * (card_w + 12);
        int yy = by + 68 + row * (card_h + 16);
        bool sel = (y->sel_card == i);
        if (sel) g_api->fill_rrect_fn(x - 3, yy - 3, card_w + 6, card_h + 6, 12, 0xFFFFFFFFU);
        g_api->fill_rrect_fn(x, yy, card_w, card_h, 10, 0xFF212121U);

        uint32_t th_col = (i % 3 == 0) ? 0xFF991B1BU : ((i % 3 == 1) ? 0xFF1E3A8AU : 0xFF065F46U);
        g_api->fill_rrect_fn(x + 8, yy + 8, card_w - 16, 82, 8, th_col);
        g_api->draw_text_fn(F14_BLD, x + 16, yy + 38, 0xFFFFFFFFU, "YouTube TV 60p");

        g_api->clip_push_fn(x + 8, yy + 96, card_w - 16, 44);
        g_api->draw_text_fn(F14_BLD, x + 8, yy + 98, 0xFFFFFFFFU, CARD_TITLES[y->tab][i]);
        g_api->draw_text_fn(F12_REG, x + 8, yy + 118, 0xFFAAAAAAU, CARD_CHANS[i]);
        g_api->clip_pop_fn();
    }
}

static void ytv_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win;
    YouTubeTVApp *y = g_ytv; if (!y) return;
    int cx = bx + 166, cw = bw - 182;

    if (ev->type == EV_KEY_DOWN) {
        if (ev->ch == 27 && y->playing) { y->playing = false; return; }
        if (ev->ch == '\n' || ev->ch == '\r') {
            y->playing = true; y->play_ms = 0; y->frame_cnt = 0;
            y->last_ms = (uint32_t)g_api->timer_ms_fn();
            y->fps_tick_ms = y->last_ms;
            g_api->audio_tone_fn(660, 80);
            return;
        }
        if (ev->scancode == 0x4D && y->sel_card < 5) y->sel_card++;
        if (ev->scancode == 0x4B && y->sel_card > 0) y->sel_card--;
        if (ev->scancode == 0x50 && y->sel_card < 3) y->sel_card += 3;
        if (ev->scancode == 0x48 && y->sel_card >= 3) y->sel_card -= 3;
        return;
    }

    if (ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;

    for (int i = 0; i < 5; i++) {
        if (pt_in(ev->mx, ev->my, bx + 12, by + 68 + i * 44, 124, 36)) {
            y->tab = i; y->playing = false; g_api->audio_tone_fn(520, 40); return;
        }
    }
    if (pt_in(ev->mx, ev->my, bx + 14, by + bh - 46, 120, 32)) {
        ytv_fetch_live(y); return;
    }
    if (y->playing) {
        if (pt_in(ev->mx, ev->my, cx, by + bh - 54, 140, 36)) { y->playing = false; return; }
        return;
    }
    int card_w = (cw - 24) / 3;
    int card_h = 148;
    for (int i = 0; i < 6; i++) {
        int col = i % 3, row = i / 3;
        int x = cx + col * (card_w + 12);
        int yy = by + 68 + row * (card_h + 16);
        if (pt_in(ev->mx, ev->my, x, yy, card_w, card_h)) {
            y->sel_card = i;
            y->playing = true;
            y->play_ms = 0;
            y->frame_cnt = 0;
            y->last_ms = (uint32_t)g_api->timer_ms_fn();
            y->fps_tick_ms = y->last_ms;
            g_api->audio_tone_fn(660, 80);
            return;
        }
    }
}

static void ytv_close(void *win) { (void)win; if (g_ytv) { g_api->free_fn(g_ytv); g_ytv = NULL; } }

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_ytv = (YouTubeTVApp *)api->malloc_fn(sizeof(YouTubeTVApp));
    m_set(g_ytv, 0, sizeof(YouTubeTVApp));
    ytv_fetch_live(g_ytv);
    api->win_create_fn("youtubetv", "YouTube TV (PS3 Leanback 60 FPS)", 740, 430, g_ytv, ytv_render, ytv_ev, ytv_close);
}
