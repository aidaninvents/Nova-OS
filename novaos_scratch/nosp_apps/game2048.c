#include "nosp_sdk.h"

typedef struct {
    int b[4][4];
    int score;
} G2048App;
static G2048App *g_2 = NULL;

static void spawn2(G2048App *g) {
    uint64_t r = g_api->timer_ms_fn();
    for (int t = 0; t < 32; t++) {
        int i = (int)((r + (uint64_t)t * 7) % 16);
        if (g->b[i / 4][i % 4] == 0) { g->b[i / 4][i % 4] = 2; return; }
    }
}

static bool slide_line(int v[4], int *sc) {
    int out[4] = {0}, p = 0; bool ch = false;
    for (int i = 0; i < 4; i++) if (v[i]) out[p++] = v[i];
    for (int i = 0; i < 3; i++) {
        if (out[i] && out[i] == out[i + 1]) {
            out[i] *= 2; *sc += out[i];
            for (int j = i + 1; j < 3; j++) out[j] = out[j + 1];
            out[3] = 0;
        }
    }
    for (int i = 0; i < 4; i++) { if (v[i] != out[i]) ch = true; v[i] = out[i]; }
    return ch;
}

static void g2_render(void *win, int bx, int by, int bw, int bh) {
    (void)win; (void)bw; (void)bh;
    G2048App *g = g_2; if (!g) return;
    bool dk = g_api->is_dark_fn();
    char sh[32], nb[16]; i_toa(g->score, nb, sizeof(nb));
    s_copy(sh, "Score: ", sizeof(sh)); s_cat(sh, nb, sizeof(sh)); s_cat(sh, " (WASD/Arrows)", sizeof(sh));
    g_api->draw_text_fn(F14_BLD, bx + 18, by + 12, dk ? C_TXT_DK : C_TXT_LT, sh);

    int ox = bx + 18, oy = by + 44;
    g_api->fill_rrect_fn(ox, oy, 304, 304, 10, 0xFFBBADA0U);
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            int val = g->b[r][c];
            uint32_t bg = val ? 0xFF0078D4U : 0xFFCDC1B4U;
            if (val == 2) bg = 0xFFEEE4DAU;
            else if (val == 4) bg = 0xFFEDE0C8U;
            else if (val == 8) bg = 0xFFF2B179U;
            g_api->fill_rrect_fn(ox + 8 + c * 74, oy + 8 + r * 74, 66, 66, 8, bg);
            if (val) {
                char vb[12]; i_toa(val, vb, sizeof(vb));
                g_api->draw_text_fn(F14_BLD, ox + 28 + c * 74, oy + 32 + r * 74, val <= 4 ? 0xFF1E293BU : 0xFFFFFFFFU, vb);
            }
        }
    }
}

static void g2_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bx; (void)by; (void)bw; (void)bh;
    G2048App *g = g_2; if (!g || ev->type != EV_KEY_DOWN) return;
    bool mv = false;
    int dir = -1;
    if (ev->ch == 'a' || ev->scancode == 0x4B) dir = 0;
    else if (ev->ch == 'd' || ev->scancode == 0x4D) dir = 1;
    else if (ev->ch == 'w' || ev->scancode == 0x48) dir = 2;
    else if (ev->ch == 's' || ev->scancode == 0x50) dir = 3;
    if (dir < 0) return;
    for (int i = 0; i < 4; i++) {
        int line[4];
        for (int j = 0; j < 4; j++) {
            line[j] = (dir == 0) ? g->b[i][j] : (dir == 1) ? g->b[i][3 - j] : (dir == 2) ? g->b[j][i] : g->b[3 - j][i];
        }
        if (slide_line(line, &g->score)) mv = true;
        for (int j = 0; j < 4; j++) {
            if (dir == 0) g->b[i][j] = line[j];
            else if (dir == 1) g->b[i][3 - j] = line[j];
            else if (dir == 2) g->b[j][i] = line[j];
            else g->b[3 - j][i] = line[j];
        }
    }
    if (mv) spawn2(g);
}
static void g2_close(void *win) { (void)win; if (g_2) { g_api->free_fn(g_2); g_2 = NULL; } }
void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg; g_api = api;
    g_2 = (G2048App *)api->malloc_fn(sizeof(G2048App));
    m_set(g_2, 0, sizeof(G2048App));
    spawn2(g_2); spawn2(g_2);
    api->win_create_fn("game2048", "2048 (.NOSP)", 340, 400, g_2, g2_render, g2_ev, g2_close);
}
