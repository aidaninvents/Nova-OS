#include "nosp_sdk.h"

typedef struct {
    int r, g, b;
} ColorApp;

static ColorApp *g_cs = NULL;
static void hex_byte(int v, char *o) {
    static const char *H = "0123456789ABCDEF";
    o[0] = H[(v >> 4) & 15];
    o[1] = H[v & 15];
}

static void cs_render(void *win, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    ColorApp *c = g_cs; if (!c) return;
    bool dk = g_api->is_dark_fn();
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);

    uint32_t col = 0xFF000000U | ((uint32_t)c->r << 16) | ((uint32_t)c->g << 8) | (uint32_t)c->b;
    uint32_t comp = 0xFF000000U | ((uint32_t)(255 - c->r) << 16) | ((uint32_t)(255 - c->g) << 8) | (uint32_t)(255 - c->b);
    g_api->fill_rrect_fn(bx + 18, by + 16, bw - 36, 92, 12, col);

    char hex[16] = "#000000";
    hex_byte(c->r, hex + 1); hex_byte(c->g, hex + 3); hex_byte(c->b, hex + 5); hex[7] = '\0';
    int lum = (c->r * 299 + c->g * 587 + c->b * 114) / 1000;
    g_api->draw_text_fn(F22_BLD, bx + 32, by + 46, lum > 140 ? 0xFF0F172AU : 0xFFFFFFFFU, hex);

    int vals[3] = {c->r, c->g, c->b};
    const char *lbls[3] = {"Red", "Green", "Blue"};
    for (int i = 0; i < 3; i++) {
        int ry = by + 124 + i * 48;
        char sl[24], nb[8];
        s_copy(sl, lbls[i], sizeof(sl)); s_cat(sl, ": ", sizeof(sl));
        i_toa(vals[i], nb, sizeof(nb)); s_cat(sl, nb, sizeof(sl));
        g_api->draw_text_fn(F14_BLD, bx + 18, ry + 8, dk ? C_TXT_DK : C_TXT_LT, sl);
        g_api->draw_button_fn(bx + 126, ry, 54, 34, "-16", false, mx, my);
        g_api->draw_button_fn(bx + 186, ry, 54, 34, "-1",  false, mx, my);
        g_api->draw_button_fn(bx + 246, ry, 54, 34, "+1",  false, mx, my);
        g_api->draw_button_fn(bx + 306, ry, 54, 34, "+16", true,  mx, my);
    }

    g_api->draw_text_fn(F12_REG, bx + 18, by + 276, dk ? 0xFF94A3B8U : 0xFF64748BU, "Complementary & Preset Swatches:");
    uint32_t sws[6] = {comp, 0xFF0078D4U, 0xFFE11D48U, 0xFF10B981U, 0xFFF97316U, 0xFF8B5CF6U};
    for (int k = 0; k < 6; k++) g_api->fill_rrect_fn(bx + 18 + k * 58, by + 298, 50, 34, 8, sws[k]);
}

static int clamp255(int v) { return v < 0 ? 0 : (v > 255 ? 255 : v); }

static void cs_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bw; (void)bh;
    ColorApp *c = g_cs; if (!c || ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;
    int *ptrs[3] = {&c->r, &c->g, &c->b};
    int ds[4] = {-16, -1, 1, 16};
    for (int i = 0; i < 3; i++) {
        int ry = by + 124 + i * 48;
        for (int b = 0; b < 4; b++) {
            if (pt_in(ev->mx, ev->my, bx + 126 + b * 60, ry, 54, 34)) {
                *ptrs[i] = clamp255(*ptrs[i] + ds[b]);
                return;
            }
        }
    }
    uint32_t comp = 0xFF000000U | ((uint32_t)(255 - c->r) << 16) | ((uint32_t)(255 - c->g) << 8) | (uint32_t)(255 - c->b);
    uint32_t sws[6] = {comp, 0xFF0078D4U, 0xFFE11D48U, 0xFF10B981U, 0xFFF97316U, 0xFF8B5CF6U};
    for (int k = 0; k < 6; k++) {
        if (pt_in(ev->mx, ev->my, bx + 18 + k * 58, by + 298, 50, 34)) {
            c->r = (int)((sws[k] >> 16) & 255);
            c->g = (int)((sws[k] >> 8) & 255);
            c->b = (int)(sws[k] & 255);
            return;
        }
    }
}

static void cs_close(void *win) { (void)win; if (g_cs) { g_api->free_fn(g_cs); g_cs = NULL; } }

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_cs = (ColorApp *)api->malloc_fn(sizeof(ColorApp));
    g_cs->r = 0; g_cs->g = 120; g_cs->b = 212;
    api->win_create_fn("colorstudio", "Color Studio (.NOSP)", 392, 360, g_cs, cs_render, cs_ev, cs_close);
}
