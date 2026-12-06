#include "nosp_sdk.h"

typedef struct { int val; } ConvApp;
static ConvApp *g_cv = NULL;

static void cv_render(void *win, int bx, int by, int bw, int bh) {
    (void)win; (void)bw; (void)bh;
    ConvApp *c = g_cv; if (!c) return;
    bool dk = g_api->is_dark_fn();
    uint32_t fg = dk ? C_TXT_DK : C_TXT_LT;
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);

    g_api->draw_text_fn(F22_BLD, bx + 20, by + 14, fg, "Unit Converter (.NOSP)");
    char b[64], nb[24];
    i_toa(c->val, nb, sizeof(nb));
    s_copy(b, "Input Value: ", sizeof(b)); s_cat(b, nb, sizeof(b));
    g_api->draw_text_fn(F14_BLD, bx + 20, by + 62, C_ACCENT, b);
    g_api->draw_button_fn(bx + 200, by + 56, 56, 30, "+10", 1, mx, my);
    g_api->draw_button_fn(bx + 264, by + 56, 56, 30, "-10", 0, mx, my);

    i_toa((int64_t)c->val * 1024, nb, sizeof(nb));
    s_copy(b, "MB -> KB: ", sizeof(b)); s_cat(b, nb, sizeof(b)); s_cat(b, " KB", sizeof(b));
    g_api->draw_text_fn(F14_REG, bx + 20, by + 112, fg, b);

    i_toa((c->val * 9) / 5 + 32, nb, sizeof(nb));
    s_copy(b, "Celsius -> Fahrenheit: ", sizeof(b)); s_cat(b, nb, sizeof(b)); s_cat(b, " F", sizeof(b));
    g_api->draw_text_fn(F14_REG, bx + 20, by + 142, fg, b);

    i_toa((c->val * 621) / 1000, nb, sizeof(nb));
    s_copy(b, "km -> miles: ", sizeof(b)); s_cat(b, nb, sizeof(b)); s_cat(b, " mi", sizeof(b));
    g_api->draw_text_fn(F14_REG, bx + 20, by + 172, fg, b);
}

static void cv_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bw; (void)bh;
    ConvApp *c = g_cv; if (!c || ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;
    if (pt_in(ev->mx, ev->my, bx + 200, by + 56, 56, 30)) c->val += 10;
    else if (pt_in(ev->mx, ev->my, bx + 264, by + 56, 56, 30)) c->val -= 10;
}
static void cv_close(void *win) { (void)win; if (g_cv) { g_api->free_fn(g_cv); g_cv = NULL; } }
void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg; g_api = api;
    g_cv = (ConvApp *)api->malloc_fn(sizeof(ConvApp));
    g_cv->val = 100;
    api->win_create_fn("converter", "Converter (.NOSP)", 400, 260, g_cv, cv_render, cv_ev, cv_close);
}
