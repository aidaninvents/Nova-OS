#include "nosp_sdk.h"

typedef struct {
    int board[9]; /* 0=empty, 1=X, 2=O */
    int winner;
} TttApp;
static TttApp *g_t = NULL;

static int chk_win(const int b[9]) {
    const int w[8][3] = {{0,1,2},{3,4,5},{6,7,8},{0,3,6},{1,4,7},{2,5,8},{0,4,8},{2,4,6}};
    for (int i = 0; i < 8; i++) {
        if (b[w[i][0]] && b[w[i][0]] == b[w[i][1]] && b[w[i][1]] == b[w[i][2]]) return b[w[i][0]];
    }
    return 0;
}

static void ttt_render(void *win, int bx, int by, int bw, int bh) {
    (void)win; (void)bw; (void)bh;
    TttApp *t = g_t; if (!t) return;
    bool dk = g_api->is_dark_fn();
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);
    const char *st = (t->winner == 1) ? "You (X) Win!" : (t->winner == 2) ? "Nova CPU (O) Wins!" : "Your Turn (X)";
    g_api->draw_text_fn(F14_BLD, bx + 18, by + 12, C_ACCENT, st);
    g_api->draw_button_fn(bx + 210, by + 6, 86, 30, "Reset", 0, mx, my);

    for (int i = 0; i < 9; i++) {
        int r = i / 3, c = i % 3;
        int x = bx + 24 + c * 92, y = by + 50 + r * 92;
        g_api->fill_rrect_fn(x, y, 84, 84, 10, dk ? 0xFF1E293BU : 0xFFEFF4FAU);
        if (t->board[i]) {
            g_api->draw_text_fn(F22_BLD, x + 34, y + 28, t->board[i] == 1 ? C_ACCENT : 0xFFDC2626U,
                                t->board[i] == 1 ? "X" : "O");
        }
    }
}

static void ttt_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bw; (void)bh;
    TttApp *t = g_t; if (!t || ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;
    if (pt_in(ev->mx, ev->my, bx + 210, by + 6, 86, 30)) { m_set(t, 0, sizeof(*t)); return; }
    if (t->winner) return;
    for (int i = 0; i < 9; i++) {
        int x = bx + 24 + (i % 3) * 92, y = by + 50 + (i / 3) * 92;
        if (pt_in(ev->mx, ev->my, x, y, 84, 84) && t->board[i] == 0) {
            t->board[i] = 1;
            t->winner = chk_win(t->board);
            if (!t->winner) {
                for (int k = 0; k < 9; k++) if (t->board[k] == 0) { t->board[k] = 2; break; }
                t->winner = chk_win(t->board);
            }
            return;
        }
    }
}
static void ttt_close(void *win) { (void)win; if (g_t) { g_api->free_fn(g_t); g_t = NULL; } }
void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg; g_api = api;
    g_t = (TttApp *)api->malloc_fn(sizeof(TttApp));
    m_set(g_t, 0, sizeof(TttApp));
    api->win_create_fn("tictactoe", "Tic-Tac-Toe (.NOSP)", 320, 380, g_t, ttt_render, ttt_ev, ttt_close);
}
