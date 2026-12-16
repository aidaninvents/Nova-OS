#include "nosp_sdk.h"

typedef struct {
    int  ball_x, ball_y, vx, vy;
    int  p1_y, p2_y;
    int  s1, s2;
    uint32_t last_ms;
} PongApp;

static PongApp *g_pg = NULL;

static void pg_reset(PongApp *p) {
    p->ball_x = 200; p->ball_y = 120;
    p->vx = (p->vx >= 0) ? -4 : 4; p->vy = 3;
}

static void pg_render(void *win, int bx, int by, int bw, int bh) {
    (void)win;
    PongApp *p = g_pg; if (!p) return;
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);

    uint32_t now = (uint32_t)g_api->timer_ms_fn();
    if (now - p->last_ms >= 25U) {
        p->last_ms = now;
        int rel_y = my - by - 25;
        if (rel_y >= 10 && rel_y <= bh - 60) p->p1_y = rel_y;
        if (p->p2_y + 25 < p->ball_y && p->p2_y < bh - 60) p->p2_y += 3;
        else if (p->p2_y + 25 > p->ball_y && p->p2_y > 10) p->p2_y -= 3;
        p->ball_x += p->vx; p->ball_y += p->vy;
        if (p->ball_y <= 10 || p->ball_y >= bh - 18) p->vy = -p->vy;
        if (p->ball_x <= 28 && p->ball_y >= p->p1_y && p->ball_y <= p->p1_y + 50) { p->vx = 4; g_api->audio_tone_fn(520, 30); }
        if (p->ball_x >= bw - 36 && p->ball_y >= p->p2_y && p->ball_y <= p->p2_y + 50) { p->vx = -4; g_api->audio_tone_fn(440, 30); }
        if (p->ball_x < 0) { p->s2++; pg_reset(p); }
        if (p->ball_x > bw) { p->s1++; pg_reset(p); }
    }

    g_api->fill_rect_fn(bx, by, bw, bh, 0xFF0F172AU);
    g_api->fill_rrect_fn(bx + 16, by + p->p1_y, 10, 50, 4, 0xFF38BDF8U);
    g_api->fill_rrect_fn(bx + bw - 26, by + p->p2_y, 10, 50, 4, 0xFFF43F5EU);
    g_api->fill_rrect_fn(bx + p->ball_x, by + p->ball_y, 10, 10, 5, 0xFFFFFFFFU);

    char sb[32], nb[16];
    i_toa(p->s1, nb, sizeof(nb)); s_copy(sb, nb, sizeof(sb)); s_cat(sb, " : ", sizeof(sb));
    i_toa(p->s2, nb, sizeof(nb)); s_cat(sb, nb, sizeof(sb));
    g_api->draw_text_fn(F22_BLD, bx + bw / 2 - 28, by + 14, 0xFFFFFFFFU, sb);
}

static void pg_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)ev; (void)bx; (void)by; (void)bw; (void)bh;
}

static void pg_close(void *win) { (void)win; if (g_pg) { g_api->free_fn(g_pg); g_pg = NULL; } }

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_pg = (PongApp *)api->malloc_fn(sizeof(PongApp));
    m_set(g_pg, 0, sizeof(PongApp));
    g_pg->p1_y = 95; g_pg->p2_y = 95; g_pg->vx = 4; g_pg->vy = 3;
    g_pg->ball_x = 200; g_pg->ball_y = 120;
    api->win_create_fn("pong", "Nova Pong (.NOSP)", 420, 260, g_pg, pg_render, pg_ev, pg_close);
}
