#include "nosp_sdk.h"

typedef struct {
    int8_t b[8][8]; /* 0=empty, 1=black(player), 2=white(AI) */
    int    turn;
    bool   over;
} ReversiApp;

static ReversiApp *g_rv = NULL;
static const int DR[8] = { -1,-1,-1, 0, 0, 1, 1, 1 };
static const int DC[8] = { -1, 0, 1,-1, 1,-1, 0, 1 };

static void rv_init(ReversiApp *r) {
    m_set(r->b, 0, sizeof(r->b));
    r->b[3][3] = 2; r->b[4][4] = 2;
    r->b[3][4] = 1; r->b[4][3] = 1;
    r->turn = 1; r->over = false;
}

static int rv_flips(ReversiApp *r, int row, int col, int who, bool apply) {
    if (r->b[row][col] != 0) return 0;
    int opp = (who == 1) ? 2 : 1, tot = 0;
    for (int d = 0; d < 8; d++) {
        int rr = row + DR[d], cc = col + DC[d], cnt = 0;
        while (rr >= 0 && rr < 8 && cc >= 0 && cc < 8 && r->b[rr][cc] == opp) {
            rr += DR[d]; cc += DC[d]; cnt++;
        }
        if (cnt > 0 && rr >= 0 && rr < 8 && cc >= 0 && cc < 8 && r->b[rr][cc] == who) {
            tot += cnt;
            if (apply) {
                int pr = row + DR[d], pc = col + DC[d];
                for (int k = 0; k < cnt; k++) { r->b[pr][pc] = (int8_t)who; pr += DR[d]; pc += DC[d]; }
            }
        }
    }
    if (apply && tot > 0) r->b[row][col] = (int8_t)who;
    return tot;
}

static void rv_ai(ReversiApp *r) {
    int br = -1, bc = -1, best = 0;
    for (int row = 0; row < 8; row++) for (int col = 0; col < 8; col++) {
        int f = rv_flips(r, row, col, 2, false);
        if (f > best) { best = f; br = row; bc = col; }
    }
    if (best > 0) rv_flips(r, br, bc, 2, true);
    r->turn = 1;
}

static void rv_render(void *win, int bx, int by, int bw, int bh) {
    (void)win; (void)bw; (void)bh;
    ReversiApp *r = g_rv; if (!r) return;
    bool dk = g_api->is_dark_fn();
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);

    int bcnt = 0, wcnt = 0;
    g_api->fill_rrect_fn(bx + 16, by + 16, 256, 256, 8, 0xFF15803DU);
    for (int row = 0; row < 8; row++) for (int col = 0; col < 8; col++) {
        int x = bx + 16 + col * 32, y = by + 16 + row * 32;
        g_api->fill_rect_fn(x + 1, y + 1, 30, 30, 0xFF16A34AU);
        if (r->b[row][col] == 1) { bcnt++; g_api->fill_rrect_fn(x + 5, y + 5, 22, 22, 11, 0xFF0F172AU); }
        else if (r->b[row][col] == 2) { wcnt++; g_api->fill_rrect_fn(x + 5, y + 5, 22, 22, 11, 0xFFFFFFFFU); }
        else if (rv_flips(r, row, col, 1, false) > 0) {
            g_api->fill_rrect_fn(x + 13, y + 13, 6, 6, 3, 0x80FDE047U);
        }
    }
    char sb[32], nb[16];
    s_copy(sb, "You: ", sizeof(sb)); i_toa(bcnt, nb, sizeof(nb)); s_cat(sb, nb, sizeof(sb));
    s_cat(sb, " | AI: ", sizeof(sb)); i_toa(wcnt, nb, sizeof(nb)); s_cat(sb, nb, sizeof(sb));
    g_api->draw_text_fn(F14_BLD, bx + 16, by + 284, dk ? C_TXT_DK : C_TXT_LT, sb);
    g_api->draw_button_fn(bx + 186, by + 278, 86, 30, "Reset", true, mx, my);
}

static void rv_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bw; (void)bh;
    ReversiApp *r = g_rv; if (!r || ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;
    if (pt_in(ev->mx, ev->my, bx + 186, by + 278, 86, 30)) { rv_init(r); return; }
    int col = (ev->mx - (bx + 16)) / 32, row = (ev->my - (by + 16)) / 32;
    if (row >= 0 && row < 8 && col >= 0 && col < 8) {
        if (rv_flips(r, row, col, 1, true) > 0) {
            g_api->audio_tone_fn(560, 40);
            rv_ai(r);
        }
    }
}

static void rv_close(void *win) { (void)win; if (g_rv) { g_api->free_fn(g_rv); g_rv = NULL; } }

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_rv = (ReversiApp *)api->malloc_fn(sizeof(ReversiApp));
    m_set(g_rv, 0, sizeof(ReversiApp));
    rv_init(g_rv);
    api->win_create_fn("reversi", "Nova Reversi (.NOSP)", 288, 320, g_rv, rv_render, rv_ev, rv_close);
}
