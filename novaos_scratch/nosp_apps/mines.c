#include "nosp_sdk.h"

#define GW 9
#define GH 9
#define MINES 10

typedef struct {
    uint8_t mine[GH][GW];
    uint8_t adj[GH][GW];
    uint8_t rev[GH][GW];
    uint8_t flag[GH][GW];
    bool    over;
    bool    won;
    bool    started;
    uint32_t seed;
    uint32_t start_ms;
    uint32_t elapsed_s;
} MinesApp;

static MinesApp *g_m = NULL;

static uint32_t m_rng(MinesApp *m) {
    m->seed = m->seed * 1664525U + 1013904223U;
    return m->seed;
}

static void m_reset(MinesApp *m) {
    uint32_t keep = (uint32_t)g_api->timer_ms_fn() ^ m->seed ^ 0x9E3779B9U;
    m_set(m, 0, sizeof(*m));
    m->seed = keep ? keep : 1234567U;
    int placed = 0;
    while (placed < MINES) {
        uint32_t r = m_rng(m);
        int x = (int)((r >> 8) % GW), y = (int)((r >> 16) % GH);
        if (!m->mine[y][x]) { m->mine[y][x] = 1; placed++; }
    }
    for (int y = 0; y < GH; y++) {
        for (int x = 0; x < GW; x++) {
            uint8_t c = 0;
            for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
                int nx = x + dx, ny = y + dy;
                if (nx >= 0 && nx < GW && ny >= 0 && ny < GH && m->mine[ny][nx]) c++;
            }
            m->adj[y][x] = c;
        }
    }
}

static void m_reveal(MinesApp *m, int x, int y) {
    if (x < 0 || x >= GW || y < 0 || y >= GH || m->rev[y][x] || m->flag[y][x]) return;
    m->rev[y][x] = 1;
    if (m->adj[y][x] == 0 && !m->mine[y][x]) {
        for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
            if (dx || dy) m_reveal(m, x + dx, y + dy);
        }
    }
}

static void m_check_win(MinesApp *m) {
    int left = 0;
    for (int y = 0; y < GH; y++) for (int x = 0; x < GW; x++) {
        if (!m->mine[y][x] && !m->rev[y][x]) left++;
    }
    if (left == 0) { m->over = true; m->won = true; }
}

static const uint32_t NUM_COLS[9] = {
    0xFF000000U, 0xFF2563EBU, 0xFF16A34AU, 0xFFDC2626U, 0xFF1E3A8AU,
    0xFF991B1BU, 0xFF0891B2U, 0xFF0F172AU, 0xFF475569U
};

static void mines_render(void *win, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    MinesApp *m = g_m; if (!m) return;
    bool dk = g_api->is_dark_fn();
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);

    if (m->started && !m->over) {
        uint32_t now = (uint32_t)g_api->timer_ms_fn();
        m->elapsed_s = (now >= m->start_ms) ? ((now - m->start_ms) / 1000U) : 0U;
    }
    int flags = 0;
    for (int y = 0; y < GH; y++) for (int x = 0; x < GW; x++) if (m->flag[y][x]) flags++;

    g_api->fill_rrect_fn(bx + 12, by + 10, bw - 24, 46, 10, dk ? 0xFF1E293BU : 0xFFEFF4FAU);
    char hdr[48], tb[16];
    s_copy(hdr, "Mines: ", sizeof(hdr));
    i_toa(MINES - flags, tb, sizeof(tb)); s_cat(hdr, tb, sizeof(hdr));
    s_cat(hdr, "   Time: ", sizeof(hdr));
    i_toa((int64_t)m->elapsed_s, tb, sizeof(tb)); s_cat(hdr, tb, sizeof(hdr)); s_cat(hdr, "s", sizeof(hdr));
    g_api->draw_text_fn(F14_BLD, bx + 24, by + 25,
                        m->won ? 0xFF16A34AU : (m->over ? 0xFFDC2626U : (dk ? C_TXT_DK : C_TXT_LT)),
                        m->won ? "YOU WIN! All cleared" : (m->over ? "BOOM! Game Over" : hdr));
    g_api->draw_button_fn(bx + bw - 118, by + 17, 94, 32, "New Game", true, mx, my);

    int cell = 36, gap = 4;
    int gx0 = bx + (bw - (GW * cell + (GW - 1) * gap)) / 2;
    int gy0 = by + 70;
    for (int y = 0; y < GH; y++) {
        for (int x = 0; x < GW; x++) {
            int cx = gx0 + x * (cell + gap), cy = gy0 + y * (cell + gap);
            bool hov = pt_in(mx, my, cx, cy, cell, cell);
            uint32_t bg;
            if (m->rev[y][x]) bg = m->mine[y][x] ? 0xFFDC2626U : (dk ? 0xFF1E293BU : 0xFFE2E8F0U);
            else bg = m->flag[y][x] ? 0xFFF59E0BU : (hov ? 0xFF38BDF8U : (dk ? 0xFF334155U : 0xFFCBD5E1U));
            g_api->fill_rrect_fn(cx, cy, cell, cell, 6, bg);
            if (m->rev[y][x]) {
                if (m->mine[y][x]) g_api->draw_text_fn(F14_BLD, cx + 13, cy + 10, 0xFFFFFFFFU, "*");
                else if (m->adj[y][x] > 0) {
                    char ns[2] = {(char)('0' + m->adj[y][x]), 0};
                    g_api->draw_text_fn(F14_BLD, cx + 13, cy + 10, dk && m->adj[y][x] == 7 ? 0xFFF1F5F9U : NUM_COLS[m->adj[y][x]], ns);
                }
            } else if (m->flag[y][x]) {
                g_api->draw_text_fn(F14_BLD, cx + 13, cy + 10, 0xFF0F172AU, "F");
            }
        }
    }
    g_api->draw_text_fn(F12_REG, bx + 20, gy0 + GH * (cell + gap) + 8, dk ? 0xFF94A3B8U : 0xFF64748BU,
                        "Left-click: Reveal tile   |   Right-click: Flag mine (F)");
}

static void mines_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    MinesApp *m = g_m; if (!m || ev->type != EV_MOUSE_DOWN) return;
    if (ev->btn == 1 && pt_in(ev->mx, ev->my, bx + bw - 118, by + 17, 94, 32)) {
        m_reset(m);
        return;
    }
    if (m->over) return;
    int cell = 36, gap = 4;
    int gx0 = bx + (bw - (GW * cell + (GW - 1) * gap)) / 2;
    int gy0 = by + 70;
    for (int y = 0; y < GH; y++) {
        for (int x = 0; x < GW; x++) {
            int cx = gx0 + x * (cell + gap), cy = gy0 + y * (cell + gap);
            if (!pt_in(ev->mx, ev->my, cx, cy, cell, cell)) continue;
            if (!m->started) { m->started = true; m->start_ms = (uint32_t)g_api->timer_ms_fn(); }
            if (ev->btn == 2) {
                if (!m->rev[y][x]) m->flag[y][x] = !m->flag[y][x];
            } else if (ev->btn == 1 && !m->flag[y][x]) {
                if (m->mine[y][x]) {
                    m->over = true; m->won = false;
                    for (int ry = 0; ry < GH; ry++) for (int rx = 0; rx < GW; rx++) if (m->mine[ry][rx]) m->rev[ry][rx] = 1;
                } else {
                    m_reveal(m, x, y);
                    m_check_win(m);
                }
            }
            return;
        }
    }
}

static void mines_close(void *win) { (void)win; if (g_m) { g_api->free_fn(g_m); g_m = NULL; } }

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_m = (MinesApp *)api->malloc_fn(sizeof(MinesApp));
    m_set(g_m, 0, sizeof(MinesApp));
    m_reset(g_m);
    api->win_create_fn("mines", "Minesweeper (.NOSP)", 410, 466, g_m, mines_render, mines_ev, mines_close);
}
