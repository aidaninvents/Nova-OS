#include "nosp_sdk.h"

typedef struct {
    char    disp[32];
    int64_t acc;
    char    op;
    bool    clear_next;
} CalcApp;

static CalcApp *g_c = NULL;

static const char *BTNS[20] = {
    "C", "<", "%", "/",
    "7", "8", "9", "*",
    "4", "5", "6", "-",
    "1", "2", "3", "+",
    "+/-", "0", ".", "="
};

static void calc_press(CalcApp *c, const char *k) {
    if (s_cmp(k, "C") == 0) {
        s_copy(c->disp, "0", sizeof(c->disp)); c->acc = 0; c->op = 0; c->clear_next = false; return;
    }
    if (s_cmp(k, "<") == 0) {
        size_t l = s_len(c->disp);
        if (l > 1) c->disp[l - 1] = '\0'; else s_copy(c->disp, "0", sizeof(c->disp));
        return;
    }
    if (k[0] >= '0' && k[0] <= '9' && k[1] == '\0') {
        if (c->clear_next || s_cmp(c->disp, "0") == 0) { c->disp[0] = k[0]; c->disp[1] = '\0'; c->clear_next = false; }
        else if (s_len(c->disp) < 16) s_cat(c->disp, k, sizeof(c->disp));
        return;
    }
    if (s_cmp(k, "+/-") == 0) {
        int64_t v = -s_atoi(c->disp); i_toa(v, c->disp, sizeof(c->disp)); return;
    }
    int64_t cur = s_atoi(c->disp);
    if (c->op && !c->clear_next) {
        if (c->op == '+') c->acc += cur;
        else if (c->op == '-') c->acc -= cur;
        else if (c->op == '*') c->acc *= cur;
        else if (c->op == '/' && cur != 0) c->acc /= cur;
        else if (c->op == '%' && cur != 0) c->acc %= cur;
        i_toa(c->acc, c->disp, sizeof(c->disp));
    } else {
        c->acc = cur;
    }
    c->op = (k[0] == '=') ? 0 : k[0];
    c->clear_next = true;
}

static void calc_render(void *win, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    CalcApp *c = g_c; if (!c) return;
    bool dk = g_api->is_dark_fn();
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);

    g_api->fill_rrect_fn(bx + 16, by + 16, bw - 32, 64, 10, dk ? 0xFF1E293BU : 0xFFEFF4FAU);
    int tw = g_api->measure_text_fn(F22_BLD, c->disp);
    g_api->draw_text_fn(F22_BLD, bx + bw - 32 - tw, by + 34, dk ? C_TXT_DK : C_TXT_LT, c->disp);

    int cw = (bw - 56) / 4, ch = 52;
    for (int i = 0; i < 20; i++) {
        int r = i / 4, col = i % 4;
        int x = bx + 16 + col * (cw + 8);
        int y = by + 96 + r * (ch + 8);
        g_api->draw_button_fn(x, y, cw, ch, BTNS[i], s_cmp(BTNS[i], "=") == 0, mx, my);
    }
}

static void calc_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    CalcApp *c = g_c; if (!c) return;
    if (ev->type == EV_KEY_DOWN) {
        if (ev->ch >= '0' && ev->ch <= '9') { char s[2] = {ev->ch, 0}; calc_press(c, s); }
        else if (ev->ch == '+' || ev->ch == '-' || ev->ch == '*' || ev->ch == '/' || ev->ch == '%') {
            char s[2] = {ev->ch, 0}; calc_press(c, s);
        } else if (ev->ch == '\n' || ev->ch == '=') calc_press(c, "=");
        else if (ev->ch == '\b') calc_press(c, "<");
        else if (ev->ch == 'c' || ev->ch == 'C') calc_press(c, "C");
        return;
    }
    if (ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;
    int cw = (bw - 56) / 4, ch = 52;
    for (int i = 0; i < 20; i++) {
        int r = i / 4, col = i % 4;
        int x = bx + 16 + col * (cw + 8), y = by + 96 + r * (ch + 8);
        if (pt_in(ev->mx, ev->my, x, y, cw, ch)) { calc_press(c, BTNS[i]); return; }
    }
}

static void calc_close(void *win) { (void)win; if (g_c) { g_api->free_fn(g_c); g_c = NULL; } }

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_c = (CalcApp *)api->malloc_fn(sizeof(CalcApp));
    m_set(g_c, 0, sizeof(CalcApp));
    s_copy(g_c->disp, "0", sizeof(g_c->disp));
    api->win_create_fn("calculator", "Calculator (.NOSP)", 340, 440, g_c, calc_render, calc_ev, calc_close);
}
