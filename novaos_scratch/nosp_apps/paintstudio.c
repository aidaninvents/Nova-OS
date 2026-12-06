#include "nosp_sdk.h"
#define CW 64
#define CH 44

typedef struct {
    uint32_t grid[CH][CW];
    uint32_t color;
    bool drawing;
} PaintApp;
static PaintApp *g_pt = NULL;
static const uint32_t PAL[6] = {0xFF000000U, 0xFF0078D4U, 0xFFDC2626U, 0xFF16A34AU, 0xFFF59E0BU, 0xFFFFFFFFU};

static void pt_render(void *win, int bx, int by, int bw, int bh) {
    (void)win; (void)bw; (void)bh;
    PaintApp *p = g_pt; if (!p) return;
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);
    for (int i = 0; i < 6; i++) g_api->fill_rrect_fn(bx + 14 + i * 36, by + 10, 28, 28, 6, PAL[i]);
    g_api->draw_button_fn(bx + 240, by + 10, 84, 28, "Clear", 0, mx, my);

    int ox = bx + 14, oy = by + 48;
    for (int y = 0; y < CH; y++) {
        for (int x = 0; x < CW; x++) {
            g_api->fill_rect_fn(ox + x * 8, oy + y * 8, 8, 8, p->grid[y][x]);
        }
    }
}

static void pt_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bw; (void)bh;
    PaintApp *p = g_pt; if (!p) return;
    if (ev->type == EV_MOUSE_DOWN && ev->btn == 1) {
        for (int i = 0; i < 6; i++) {
            if (pt_in(ev->mx, ev->my, bx + 14 + i * 36, by + 10, 28, 28)) { p->color = PAL[i]; return; }
        }
        if (pt_in(ev->mx, ev->my, bx + 240, by + 10, 84, 28)) {
            for (int y = 0; y < CH; y++) for (int x = 0; x < CW; x++) p->grid[y][x] = 0xFFFFFFFFU;
            return;
        }
        p->drawing = true;
    } else if (ev->type == EV_MOUSE_UP) p->drawing = false;

    if ((ev->type == EV_MOUSE_DOWN || ev->type == EV_MOUSE_MOVE) && p->drawing) {
        int gx = (ev->mx - (bx + 14)) / 8, gy = (ev->my - (by + 48)) / 8;
        if (gx >= 0 && gx < CW && gy >= 0 && gy < CH) p->grid[gy][gx] = p->color;
    }
}
static void pt_close(void *win) { (void)win; if (g_pt) { g_api->free_fn(g_pt); g_pt = NULL; } }
void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg; g_api = api;
    g_pt = (PaintApp *)api->malloc_fn(sizeof(PaintApp));
    for (int y = 0; y < CH; y++) for (int x = 0; x < CW; x++) g_pt->grid[y][x] = 0xFFFFFFFFU;
    g_pt->color = 0xFF0078D4U; g_pt->drawing = false;
    api->win_create_fn("paintstudio", "Paint Studio (.NOSP)", 540, 440, g_pt, pt_render, pt_ev, pt_close);
}
