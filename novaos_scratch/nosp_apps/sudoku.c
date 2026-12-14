#include "nosp_sdk.h"

typedef struct {
    uint8_t board[9][9];
    uint8_t sol[9][9];
    uint8_t fixed[9][9];
    int     sel_r, sel_c;
    int     diff; /* 0=Easy, 1=Medium, 2=Hard */
    int     mistakes;
    bool    won;
    uint32_t seed;
    uint32_t start_ms;
    uint32_t elapsed_s;
} SudokuApp;

static SudokuApp *g_su = NULL;

static const uint8_t BASE_SOL[9][9] = {
    {5,3,4,6,7,8,9,1,2},
    {6,7,2,1,9,5,3,4,8},
    {1,9,8,3,4,2,5,6,7},
    {8,5,9,7,6,1,4,2,3},
    {4,2,6,8,5,3,7,9,1},
    {7,1,3,9,2,4,8,5,6},
    {9,6,1,5,3,7,2,8,4},
    {2,8,7,4,1,9,6,3,5},
    {3,4,5,2,8,6,1,7,9}
};

static uint32_t su_rng(SudokuApp *s) {
    s->seed = s->seed * 1664525U + 1013904223U;
    return s->seed;
}

static void su_new(SudokuApp *s, int diff) {
    uint32_t keep = (uint32_t)g_api->timer_ms_fn() ^ s->seed ^ 0xA5A55A5AU;
    m_set(s, 0, sizeof(*s));
    s->seed = keep ? keep : 9876543U;
    s->diff = diff;
    s->sel_r = -1; s->sel_c = -1;
    s->start_ms = (uint32_t)g_api->timer_ms_fn();

    uint8_t perm[9] = {1,2,3,4,5,6,7,8,9};
    for (int i = 8; i > 0; i--) {
        int j = (int)((su_rng(s) >> 8) % (uint32_t)(i + 1));
        uint8_t t = perm[i]; perm[i] = perm[j]; perm[j] = t;
    }
    int band_swap = (int)((su_rng(s) >> 8) % 3U);
    for (int r = 0; r < 9; r++) {
        int rr = (r + band_swap * 3) % 9;
        for (int c = 0; c < 9; c++) {
            s->sol[r][c] = perm[BASE_SOL[rr][c] - 1];
            s->board[r][c] = s->sol[r][c];
            s->fixed[r][c] = 1;
        }
    }
    int holes = (diff == 0) ? 32 : (diff == 1 ? 44 : 54);
    while (holes > 0) {
        uint32_t rv = su_rng(s);
        int r = (int)((rv >> 8) % 9U), c = (int)((rv >> 16) % 9U);
        if (s->board[r][c] != 0) {
            s->board[r][c] = 0;
            s->fixed[r][c] = 0;
            holes--;
        }
    }
}

static bool su_conflict(const SudokuApp *s, int r, int c) {
    uint8_t v = s->board[r][c];
    if (v == 0) return false;
    for (int i = 0; i < 9; i++) {
        if (i != c && s->board[r][i] == v) return true;
        if (i != r && s->board[i][c] == v) return true;
    }
    int br = (r / 3) * 3, bc = (c / 3) * 3;
    for (int rr = br; rr < br + 3; rr++)
        for (int cc = bc; cc < bc + 3; cc++)
            if ((rr != r || cc != c) && s->board[rr][cc] == v) return true;
    return false;
}

static void su_check_win(SudokuApp *s) {
    for (int r = 0; r < 9; r++) for (int c = 0; c < 9; c++) {
        if (s->board[r][c] == 0 || su_conflict(s, r, c)) return;
    }
    s->won = true;
    g_api->audio_tone_fn(880, 120);
}

static void su_place(SudokuApp *s, uint8_t val) {
    if (s->won || s->sel_r < 0 || s->sel_c < 0) return;
    if (s->fixed[s->sel_r][s->sel_c]) return;
    s->board[s->sel_r][s->sel_c] = val;
    if (val != 0 && su_conflict(s, s->sel_r, s->sel_c)) {
        s->mistakes++;
        g_api->audio_tone_fn(220, 80);
    } else if (val != 0) {
        su_check_win(s);
    }
}

static void su_render(void *win, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    SudokuApp *s = g_su; if (!s) return;
    bool dk = g_api->is_dark_fn();
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);

    if (!s->won) {
        uint32_t now = (uint32_t)g_api->timer_ms_fn();
        s->elapsed_s = (now >= s->start_ms) ? ((now - s->start_ms) / 1000U) : 0U;
    }

    g_api->fill_rrect_fn(bx + 12, by + 10, bw - 24, 44, 10, dk ? 0xFF1E293BU : 0xFFEFF4FAU);
    char hdr[64], tb[16];
    s_copy(hdr, s->won ? "SOLVED! " : "Time: ", sizeof(hdr));
    i_toa((int64_t)s->elapsed_s, tb, sizeof(tb)); s_cat(hdr, tb, sizeof(hdr));
    s_cat(hdr, "s   Mistakes: ", sizeof(hdr));
    i_toa((int64_t)s->mistakes, tb, sizeof(tb)); s_cat(hdr, tb, sizeof(hdr));
    g_api->draw_text_fn(F14_BLD, bx + 22, by + 24, s->won ? 0xFF16A34AU : (dk ? C_TXT_DK : C_TXT_LT), hdr);

    const char *dlbl[3] = {"Easy", "Med", "Hard"};
    for (int d = 0; d < 3; d++) {
        g_api->draw_button_fn(bx + bw - 246 + d * 54, by + 16, 48, 30, dlbl[d], s->diff == d, mx, my);
    }
    g_api->draw_button_fn(bx + bw - 78, by + 16, 56, 30, "Hint", false, mx, my);

    int cell = 38;
    int gx0 = bx + (bw - (9 * cell + 8)) / 2;
    int gy0 = by + 64;
    g_api->fill_rrect_fn(gx0 - 4, gy0 - 4, 9 * cell + 16, 9 * cell + 16, 8, dk ? 0xFF0F172AU : 0xFF334155U);

    for (int r = 0; r < 9; r++) {
        for (int c = 0; c < 9; c++) {
            int cx = gx0 + c * cell + (c / 3) * 4;
            int cy = gy0 + r * cell + (r / 3) * 4;
            bool sel = (r == s->sel_r && c == s->sel_c);
            bool same = (s->sel_r >= 0 && (r == s->sel_r || c == s->sel_c));
            bool bad = su_conflict(s, r, c);
            uint32_t bg = sel ? 0xFF0078D4U :
                          bad ? 0xFFEF4444U :
                          same ? (dk ? 0xFF283548U : 0xFFDBEAFEU) :
                          (s->fixed[r][c] ? (dk ? 0xFF1E293BU : 0xFFF1F5F9U) : (dk ? 0xFF0F172AU : 0xFFFFFFFFU));
            g_api->fill_rect_fn(cx, cy, cell - 1, cell - 1, bg);
            uint8_t v = s->board[r][c];
            if (v > 0) {
                char ns[2] = {(char)('0' + v), 0};
                uint32_t tc = (sel || bad) ? 0xFFFFFFFFU :
                              (s->fixed[r][c] ? (dk ? 0xFFF8FAFCU : 0xFF0F172AU) : 0xFF0284C7U);
                g_api->draw_text_fn(s->fixed[r][c] ? F14_BLD : F14_REG, cx + 14, cy + 10, tc, ns);
            }
        }
    }

    int py = gy0 + 9 * cell + 18;
    int pw = 34, pgap = 4;
    int px0 = bx + (bw - (10 * pw + 9 * pgap)) / 2;
    for (int n = 1; n <= 9; n++) {
        char ns[2] = {(char)('0' + n), 0};
        g_api->draw_button_fn(px0 + (n - 1) * (pw + pgap), py, pw, 34, ns, false, mx, my);
    }
    g_api->draw_button_fn(px0 + 9 * (pw + pgap), py, pw, 34, "X", false, mx, my);
}

static void su_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    SudokuApp *s = g_su; if (!s) return;
    if (ev->type == EV_KEY_DOWN) {
        if (ev->ch >= '1' && ev->ch <= '9') su_place(s, (uint8_t)(ev->ch - '0'));
        else if (ev->ch == '0' || ev->ch == '\b' || ev->ch == 'x' || ev->ch == 'X') su_place(s, 0);
        return;
    }
    if (ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;

    for (int d = 0; d < 3; d++) {
        if (pt_in(ev->mx, ev->my, bx + bw - 246 + d * 54, by + 16, 48, 30)) {
            su_new(s, d);
            return;
        }
    }
    if (pt_in(ev->mx, ev->my, bx + bw - 78, by + 16, 56, 30)) {
        if (s->sel_r >= 0 && s->sel_c >= 0 && !s->fixed[s->sel_r][s->sel_c]) {
            su_place(s, s->sol[s->sel_r][s->sel_c]);
        } else {
            for (int r = 0; r < 9; r++) for (int c = 0; c < 9; c++) {
                if (s->board[r][c] == 0) {
                    s->sel_r = r; s->sel_c = c;
                    su_place(s, s->sol[r][c]);
                    return;
                }
            }
        }
        return;
    }

    int cell = 38;
    int gx0 = bx + (bw - (9 * cell + 8)) / 2;
    int gy0 = by + 64;
    for (int r = 0; r < 9; r++) {
        for (int c = 0; c < 9; c++) {
            int cx = gx0 + c * cell + (c / 3) * 4;
            int cy = gy0 + r * cell + (r / 3) * 4;
            if (pt_in(ev->mx, ev->my, cx, cy, cell - 1, cell - 1)) {
                s->sel_r = r; s->sel_c = c;
                return;
            }
        }
    }

    int py = gy0 + 9 * cell + 18;
    int pw = 34, pgap = 4;
    int px0 = bx + (bw - (10 * pw + 9 * pgap)) / 2;
    for (int n = 1; n <= 10; n++) {
        if (pt_in(ev->mx, ev->my, px0 + (n - 1) * (pw + pgap), py, pw, 34)) {
            su_place(s, (uint8_t)(n <= 9 ? n : 0));
            return;
        }
    }
}

static void su_close(void *win) { (void)win; if (g_su) { g_api->free_fn(g_su); g_su = NULL; } }

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_su = (SudokuApp *)api->malloc_fn(sizeof(SudokuApp));
    m_set(g_su, 0, sizeof(SudokuApp));
    su_new(g_su, 0);
    api->win_create_fn("sudoku", "Sudoku (.NOSP)", 424, 488, g_su, su_render, su_ev, su_close);
}
