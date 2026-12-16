#include "nosp_sdk.h"

typedef struct {
    int  cat; /* 0=Temp, 1=Length, 2=Data, 3=Mass */
    int  val;
} UnitsPlusApp;

static UnitsPlusApp *g_up = NULL;
static const char *CATS[4] = { "Temp", "Length", "Data", "Mass" };

static void up_render(void *win, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    UnitsPlusApp *u = g_up; if (!u) return;
    bool dk = g_api->is_dark_fn();
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);

    for (int i = 0; i < 4; i++) {
        g_api->draw_button_fn(bx + 14 + i * 84, by + 14, 78, 30, CATS[i], u->cat == i, mx, my);
    }
    char in_s[48], out_s[48], nb[16];
    i_toa(u->val, nb, sizeof(nb));
    if (u->cat == 0) {
        s_copy(in_s, nb, sizeof(in_s)); s_cat(in_s, " C", sizeof(in_s));
        i_toa((u->val * 9) / 5 + 32, nb, sizeof(nb));
        s_copy(out_s, nb, sizeof(out_s)); s_cat(out_s, " F", sizeof(out_s));
    } else if (u->cat == 1) {
        s_copy(in_s, nb, sizeof(in_s)); s_cat(in_s, " km", sizeof(in_s));
        i_toa((u->val * 621) / 1000, nb, sizeof(nb));
        s_copy(out_s, nb, sizeof(out_s)); s_cat(out_s, " mi", sizeof(out_s));
    } else if (u->cat == 2) {
        s_copy(in_s, nb, sizeof(in_s)); s_cat(in_s, " GB", sizeof(in_s));
        i_toa(u->val * 1024, nb, sizeof(nb));
        s_copy(out_s, nb, sizeof(out_s)); s_cat(out_s, " MB", sizeof(out_s));
    } else {
        s_copy(in_s, nb, sizeof(in_s)); s_cat(in_s, " kg", sizeof(in_s));
        i_toa((u->val * 2205) / 1000, nb, sizeof(nb));
        s_copy(out_s, nb, sizeof(out_s)); s_cat(out_s, " lb", sizeof(out_s));
    }
    g_api->fill_rrect_fn(bx + 14, by + 58, bw - 28, 90, 12, dk ? 0xFF1E293BU : 0xFFEFF4FAU);
    g_api->draw_text_fn(F14_BLD, bx + 28, by + 72, dk ? C_TXT_DK : C_TXT_LT, in_s);
    g_api->draw_text_fn(F22_BLD, bx + 28, by + 104, 0xFF0078D4U, out_s);

    g_api->draw_button_fn(bx + 14, by + 164, 70, 34, "-10", false, mx, my);
    g_api->draw_button_fn(bx + 92, by + 164, 70, 34, "-1", false, mx, my);
    g_api->draw_button_fn(bx + 170, by + 164, 70, 34, "+1", true, mx, my);
    g_api->draw_button_fn(bx + 248, by + 164, 70, 34, "+10", true, mx, my);
}

static void up_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bw; (void)bh;
    UnitsPlusApp *u = g_up; if (!u || ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;
    for (int i = 0; i < 4; i++) {
        if (pt_in(ev->mx, ev->my, bx + 14 + i * 84, by + 14, 78, 30)) { u->cat = i; return; }
    }
    if (pt_in(ev->mx, ev->my, bx + 14, by + 164, 70, 34)) u->val -= 10;
    else if (pt_in(ev->mx, ev->my, bx + 92, by + 164, 70, 34)) u->val -= 1;
    else if (pt_in(ev->mx, ev->my, bx + 170, by + 164, 70, 34)) u->val += 1;
    else if (pt_in(ev->mx, ev->my, bx + 248, by + 164, 70, 34)) u->val += 10;
}

static void up_close(void *win) { (void)win; if (g_up) { g_api->free_fn(g_up); g_up = NULL; } }

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_up = (UnitsPlusApp *)api->malloc_fn(sizeof(UnitsPlusApp));
    m_set(g_up, 0, sizeof(UnitsPlusApp));
    g_up->val = 25;
    api->win_create_fn("unitsplus", "Unit Studio (.NOSP)", 360, 218, g_up, up_render, up_ev, up_close);
}
