#include "nosp_sdk.h"

typedef struct {
    uint8_t  cards[16];
    uint8_t  matched[16];
    int      open1, open2;
    uint32_t hide_at;
    int      moves;
    int      best_moves;
    int      pairs;
    uint32_t seed;
} MemoryApp;

static MemoryApp *g_mm = NULL;

static const uint32_t CARD_COLS[8] = {
    0xFFEF4444U, 0xFF3B82F6U, 0xFF10B981U, 0xFFF59E0BU,
    0xFF8B5CF6U, 0xFFEC4899U, 0xFF06B6D4U, 0xFFF97316U
};
static const char * const CARD_SYM[8] = {"A", "B", "C", "D", "E", "F", "G", "H"};

static uint32_t mm_rng(MemoryApp *m) {
    m->seed = m->seed * 1664525U + 1013904223U;
    return m->seed;
}

static void mm_reset(MemoryApp *m) {
    int best = m->best_moves;
    uint32_t seed = (uint32_t)g_api->timer_ms_fn() ^ m->seed ^ 0x517CC1B7U;
    m_set(m, 0, sizeof(*m));
    m->best_moves = best;
    m->seed = seed ? seed : 424242U;
    m->open1 = -1;
    m->open2 = -1;
    for (int i = 0; i < 16; i++) m->cards[i] = (uint8_t)(i / 2);
    for (int i = 15; i > 0; i--) {
        int j = (int)((mm_rng(m) >> 8) % (uint32_t)(i + 1));
        uint8_t t = m->cards[i]; m->cards[i] = m->cards[j]; m->cards[j] = t;
    }
}

static void mm_render(void *win, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    MemoryApp *m = g_mm; if (!m) return;
    bool dk = g_api->is_dark_fn();
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);

    if (m->open1 >= 0 && m->open2 >= 0 && g_api->timer_ms_fn() >= m->hide_at) {
        m->open1 = -1;
        m->open2 = -1;
    }

    g_api->fill_rrect_fn(bx + 12, by + 10, bw - 24, 46, 10, dk ? 0xFF1E293BU : 0xFFEFF4FAU);
    char hdr[64], nb[16];
    if (m->pairs == 8) s_copy(hdr, "YOU WIN! Moves: ", sizeof(hdr));
    else s_copy(hdr, "Moves: ", sizeof(hdr));
    i_toa(m->moves, nb, sizeof(nb)); s_cat(hdr, nb, sizeof(hdr));
    s_cat(hdr, "   Pairs: ", sizeof(hdr));
    i_toa(m->pairs, nb, sizeof(nb)); s_cat(hdr, nb, sizeof(hdr));
    s_cat(hdr, "/8", sizeof(hdr));
    if (m->best_moves > 0) {
        s_cat(hdr, "   Best: ", sizeof(hdr));
        i_toa(m->best_moves, nb, sizeof(nb)); s_cat(hdr, nb, sizeof(hdr));
    }
    g_api->draw_text_fn(F14_BLD, bx + 22, by + 24, m->pairs == 8 ? 0xFF16A34AU : (dk ? C_TXT_DK : C_TXT_LT), hdr);
    g_api->draw_button_fn(bx + bw - 106, by + 17, 84, 32, "New", true, mx, my);

    int cell = 78, gap = 10;
    int gx0 = bx + (bw - (4 * cell + 3 * gap)) / 2;
    int gy0 = by + 72;
    for (int i = 0; i < 16; i++) {
        int r = i / 4, c = i % 4;
        int cx = gx0 + c * (cell + gap), cy = gy0 + r * (cell + gap);
        bool up = m->matched[i] || (i == m->open1) || (i == m->open2);
        bool hov = pt_in(mx, my, cx, cy, cell, cell);
        uint32_t bg = up ? CARD_COLS[m->cards[i]] : (hov ? 0xFF38BDF8U : (dk ? 0xFF334155U : 0xFFCBD5E1U));
        g_api->fill_rrect_fn(cx, cy, cell, cell, 12, bg);
        if (up) {
            g_api->draw_text_fn(F22_BLD, cx + 30, cy + 24, 0xFFFFFFFFU, CARD_SYM[m->cards[i]]);
        } else {
            g_api->draw_text_fn(F22_BLD, cx + 31, cy + 24, dk ? 0xFF94A3B8U : 0xFF475569U, "?");
        }
    }
}

static void mm_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    MemoryApp *m = g_mm; if (!m || ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;
    if (pt_in(ev->mx, ev->my, bx + bw - 106, by + 17, 84, 32)) {
        mm_reset(m);
        return;
    }
    if (m->open1 >= 0 && m->open2 >= 0) {
        m->open1 = -1; m->open2 = -1;
    }
    int cell = 78, gap = 10;
    int gx0 = bx + (bw - (4 * cell + 3 * gap)) / 2;
    int gy0 = by + 72;
    for (int i = 0; i < 16; i++) {
        int r = i / 4, c = i % 4;
        int cx = gx0 + c * (cell + gap), cy = gy0 + r * (cell + gap);
        if (!pt_in(ev->mx, ev->my, cx, cy, cell, cell)) continue;
        if (m->matched[i] || i == m->open1) return;
        if (m->open1 < 0) {
            m->open1 = i;
        } else {
            m->open2 = i;
            m->moves++;
            if (m->cards[m->open1] == m->cards[m->open2]) {
                m->matched[m->open1] = 1;
                m->matched[m->open2] = 1;
                m->open1 = -1;
                m->open2 = -1;
                m->pairs++;
                g_api->audio_tone_fn(m->pairs == 8 ? 880 : 660, 100);
                if (m->pairs == 8 && (m->best_moves == 0 || m->moves < m->best_moves)) {
                    m->best_moves = m->moves;
                }
            } else {
                m->hide_at = (uint32_t)g_api->timer_ms_fn() + 700U;
            }
        }
        return;
    }
}

static void mm_close(void *win) { (void)win; if (g_mm) { g_api->free_fn(g_mm); g_mm = NULL; } }

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_mm = (MemoryApp *)api->malloc_fn(sizeof(MemoryApp));
    m_set(g_mm, 0, sizeof(MemoryApp));
    mm_reset(g_mm);
    api->win_create_fn("memory", "Memory Match (.NOSP)", 392, 444, g_mm, mm_render, mm_ev, mm_close);
}
