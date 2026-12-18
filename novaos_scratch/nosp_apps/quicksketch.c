#include "nosp_sdk.h"

#define QS_W 120
#define QS_H 80

typedef struct {
    uint32_t pixels[QS_W * QS_H];
    uint32_t color;
    int      brush;
    bool     drawing;
    char     status[96];
} QuickSketchApp;

static QuickSketchApp *g_qs = NULL;
static const uint32_t QS_PAL[8] = {
    0xFF0F172AU, 0xFFEF4444U, 0xFFF97316U, 0xFFEAB308U,
    0xFF22C55EU, 0xFF0EA5E9U, 0xFF8B5CF6U, 0xFFFFFFFFU
};

static void qs_clear(QuickSketchApp *q) {
    for (int i = 0; i < QS_W * QS_H; i++) q->pixels[i] = 0xFFFFFFFFU;
}

static void qs_dot(QuickSketchApp *q, int px, int py) {
    int r = q->brush;
    for (int dy = -r; dy <= r; dy++) {
        for (int dx = -r; dx <= r; dx++) {
            int x = px + dx, y = py + dy;
            if (x >= 0 && x < QS_W && y >= 0 && y < QS_H) {
                q->pixels[y * QS_W + x] = q->color;
            }
        }
    }
}

static void qs_render(void *win, int bx, int by, int bw, int bh) {
    (void)win;
    QuickSketchApp *q = g_qs; if (!q) return;
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);
    bool dk = g_api->is_dark_fn();

    g_api->fill_rect_fn(bx, by, bw, bh, dk ? 0xFF0F172AU : 0xFFF1F5F9U);
    g_api->fill_rect_fn(bx, by, bw, 42, dk ? 0xFF1E293BU : 0xFFE2E8F0U);
    for (int i = 0; i < 8; i++) {
        int sx = bx + 10 + i * 32, sy = by + 7;
        g_api->fill_rrect_fn(sx, sy, 26, 28, 6, QS_PAL[i]);
        if (q->color == QS_PAL[i]) g_api->fill_rect_fn(sx + 4, sy + 24, 18, 3, 0xFF38BDF8U);
    }
    g_api->draw_button_fn(bx + 278, by + 7, 68, 28, q->brush == 1 ? "Size: S" : (q->brush == 2 ? "Size: M" : "Size: L"), false, mx, my);
    g_api->draw_button_fn(bx + 352, by + 7, 64, 28, "Clear", false, mx, my);
    g_api->draw_text_fn(F12_REG, bx + 426, by + 15, dk ? 0xFF94A3B8U : 0xFF475569U, q->status);

    int cx = bx + 16, cy = by + 54;
    for (int y = 0; y < QS_H; y++) {
        for (int x = 0; x < QS_W; x++) {
            g_api->fill_rect_fn(cx + x * 4, cy + y * 4, 4, 4, q->pixels[y * QS_W + x]);
        }
    }
    if (mb == 1 && pt_in(mx, my, cx, cy, QS_W * 4, QS_H * 4)) {
        qs_dot(q, (mx - cx) / 4, (my - cy) / 4);
    }
}

static void qs_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bw; (void)bh;
    QuickSketchApp *q = g_qs; if (!q) return;
    if (ev->type == EV_MOUSE_DOWN && ev->btn == 1) {
        for (int i = 0; i < 8; i++) {
            if (pt_in(ev->mx, ev->my, bx + 10 + i * 32, by + 7, 26, 28)) {
                q->color = QS_PAL[i];
                return;
            }
        }
        if (pt_in(ev->mx, ev->my, bx + 278, by + 7, 68, 28)) {
            q->brush = (q->brush % 3) + 1;
            return;
        }
        if (pt_in(ev->mx, ev->my, bx + 352, by + 7, 64, 28)) {
            qs_clear(q);
            s_copy(q->status, "Canvas cleared", sizeof(q->status));
            return;
        }
        int cx = bx + 16, cy = by + 54;
        if (pt_in(ev->mx, ev->my, cx, cy, QS_W * 4, QS_H * 4)) {
            qs_dot(q, (ev->mx - cx) / 4, (ev->my - cy) / 4);
        }
    }
}

static void qs_close(void *win) {
    (void)win;
    if (g_qs) { g_api->free_fn(g_qs); g_qs = NULL; }
}

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_qs = (QuickSketchApp *)api->malloc_fn(sizeof(QuickSketchApp));
    m_set(g_qs, 0, sizeof(QuickSketchApp));
    g_qs->color = QS_PAL[0];
    g_qs->brush = 2;
    qs_clear(g_qs);
    s_copy(g_qs->status, "Hold left-click on canvas to sketch", sizeof(g_qs->status));
    api->win_create_fn("quicksketch", "QuickSketch Studio", 520, 400, g_qs, qs_render, qs_ev, qs_close);
}
