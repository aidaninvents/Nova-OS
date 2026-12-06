#include "nosp_sdk.h"
#define GW 18
#define GH 14

typedef struct {
    int sx[256], sy[256], len;
    int dx, dy, fx, fy, score;
    bool over;
    uint64_t last_tick;
} SnakeApp;
static SnakeApp *g_sk = NULL;

static void snake_reset(SnakeApp *s) {
    s->len = 4; s->dx = 1; s->dy = 0; s->score = 0; s->over = false;
    for (int i = 0; i < 4; i++) { s->sx[i] = 6 - i; s->sy[i] = 7; }
    s->fx = 12; s->fy = 7;
    s->last_tick = g_api->timer_ms_fn();
}

static void snake_render(void *win, int bx, int by, int bw, int bh) {
    (void)win; (void)bw; (void)bh;
    SnakeApp *s = g_sk; if (!s) return;
    uint64_t now = g_api->timer_ms_fn();
    if (!s->over && now - s->last_tick >= 160) {
        s->last_tick = now;
        int nx = s->sx[0] + s->dx, ny = s->sy[0] + s->dy;
        if (nx < 0 || ny < 0 || nx >= GW || ny >= GH) s->over = true;
        for (int i = 0; i < s->len; i++) if (s->sx[i] == nx && s->sy[i] == ny) s->over = true;
        if (!s->over) {
            bool eat = (nx == s->fx && ny == s->fy);
            int mv = eat ? s->len : s->len - 1;
            for (int i = mv; i > 0; i--) { s->sx[i] = s->sx[i-1]; s->sy[i] = s->sy[i-1]; }
            s->sx[0] = nx; s->sy[0] = ny;
            if (eat) {
                if (s->len < 250) s->len++;
                s->score += 10;
                s->fx = (int)((now * 7 + nx * 3) % GW);
                s->fy = (int)((now * 11 + ny * 5) % GH);
            }
        }
    }
    char hd[48], nb[16]; i_toa(s->score, nb, sizeof(nb));
    s_copy(hd, "Score: ", sizeof(hd)); s_cat(hd, nb, sizeof(hd));
    if (s->over) s_cat(hd, "  [GAME OVER - Press R]", sizeof(hd));
    g_api->draw_text_fn(F14_BLD, bx + 18, by + 10, C_ACCENT, hd);

    int ox = bx + 18, oy = by + 40;
    g_api->fill_rect_fn(ox, oy, GW * 22, GH * 22, 0xFF0F172AU);
    g_api->fill_rrect_fn(ox + s->fx * 22 + 2, oy + s->fy * 22 + 2, 18, 18, 6, 0xFFEF4444U);
    for (int i = 0; i < s->len; i++) {
        g_api->fill_rrect_fn(ox + s->sx[i] * 22 + 1, oy + s->sy[i] * 22 + 1, 20, 20, 4,
                             i == 0 ? 0xFF22C55EU : 0xFF16A34AU);
    }
}

static void snake_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bx; (void)by; (void)bw; (void)bh;
    SnakeApp *s = g_sk; if (!s || ev->type != EV_KEY_DOWN) return;
    if ((ev->ch == 'w' || ev->scancode == 0x48) && s->dy == 0) { s->dx = 0; s->dy = -1; }
    else if ((ev->ch == 's' || ev->scancode == 0x50) && s->dy == 0) { s->dx = 0; s->dy = 1; }
    else if ((ev->ch == 'a' || ev->scancode == 0x4B) && s->dx == 0) { s->dx = -1; s->dy = 0; }
    else if ((ev->ch == 'd' || ev->scancode == 0x4D) && s->dx == 0) { s->dx = 1; s->dy = 0; }
    else if (ev->ch == 'r' || ev->ch == 'R') snake_reset(s);
}
static void snake_close(void *win) { (void)win; if (g_sk) { g_api->free_fn(g_sk); g_sk = NULL; } }
void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg; g_api = api;
    g_sk = (SnakeApp *)api->malloc_fn(sizeof(SnakeApp));
    snake_reset(g_sk);
    api->win_create_fn("snake", "Snake (.NOSP)", 432, 396, g_sk, snake_render, snake_ev, snake_close);
}
