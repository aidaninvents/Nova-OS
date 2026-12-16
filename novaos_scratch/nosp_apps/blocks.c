#include "nosp_sdk.h"

#define BW 10
#define BH 18
typedef struct {
    uint8_t  board[BH][BW];
    int      px, py, ptype, prot;
    int      score, lines;
    bool     over;
    uint32_t last_ms, seed;
} BlocksApp;

static BlocksApp *g_bl = NULL;
static const uint16_t SHAPES[7] = { 0x0F00, 0x0660, 0x0E40, 0x0E20, 0x0E80, 0x06C0, 0x0C60 };
static const uint32_t BCOLS[8]  = { 0, 0xFF06B6D4U, 0xFFFACC15U, 0xFFA855F7U, 0xFFF97316U, 0xFF3B82F6U, 0xFF22C55EU, 0xFFEF4444U };

static int bl_cell(int t, int r, int x, int y) {
    int rx = x, ry = y;
    if (r == 1) { rx = 3 - y; ry = x; }
    else if (r == 2) { rx = 3 - x; ry = 3 - y; }
    else if (r == 3) { rx = y; ry = 3 - x; }
    return (SHAPES[t] >> (15 - (ry * 4 + rx))) & 1;
}

static bool bl_fits(BlocksApp *b, int nx, int ny, int nr) {
    for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) {
        if (!bl_cell(b->ptype, nr, x, y)) continue;
        int gx = nx + x, gy = ny + y;
        if (gx < 0 || gx >= BW || gy >= BH) return false;
        if (gy >= 0 && b->board[gy][gx]) return false;
    }
    return true;
}

static void bl_spawn(BlocksApp *b) {
    b->seed = b->seed * 1664525U + 1013904223U;
    b->ptype = (int)((b->seed >> 16) % 7U);
    b->prot = 0; b->px = 3; b->py = 0;
    if (!bl_fits(b, b->px, b->py, b->prot)) b->over = true;
}

static void bl_lock(BlocksApp *b) {
    for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) {
        if (bl_cell(b->ptype, b->prot, x, y) && b->py + y >= 0)
            b->board[b->py + y][b->px + x] = (uint8_t)(b->ptype + 1);
    }
    for (int y = BH - 1; y >= 0; y--) {
        bool full = true;
        for (int x = 0; x < BW; x++) if (!b->board[y][x]) { full = false; break; }
        if (full) {
            for (int yy = y; yy > 0; yy--) for (int x = 0; x < BW; x++) b->board[yy][x] = b->board[yy - 1][x];
            for (int x = 0; x < BW; x++) b->board[0][x] = 0;
            b->lines++; b->score += 100; y++;
            g_api->audio_tone_fn(880, 60);
        }
    }
    bl_spawn(b);
}

static void bl_render(void *win, int bx, int by, int bw, int bh) {
    (void)win; (void)bw; (void)bh;
    BlocksApp *b = g_bl; if (!b) return;
    bool dk = g_api->is_dark_fn();
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);

    if (!b->over) {
        uint32_t now = (uint32_t)g_api->timer_ms_fn();
        if (now - b->last_ms >= 480U) {
            b->last_ms = now;
            if (bl_fits(b, b->px, b->py + 1, b->prot)) b->py++;
            else bl_lock(b);
        }
    }
    g_api->fill_rrect_fn(bx + 16, by + 16, BW * 18 + 4, BH * 18 + 4, 8, 0xFF0F172AU);
    for (int y = 0; y < BH; y++) for (int x = 0; x < BW; x++) {
        uint8_t c = b->board[y][x];
        if (!c && y >= b->py && y < b->py + 4 && x >= b->px && x < b->px + 4) {
            if (bl_cell(b->ptype, b->prot, x - b->px, y - b->py)) c = (uint8_t)(b->ptype + 1);
        }
        if (c) g_api->fill_rrect_fn(bx + 18 + x * 18, by + 18 + y * 18, 16, 16, 3, BCOLS[c]);
    }
    char sb[32], nb[16];
    s_copy(sb, "Score: ", sizeof(sb)); i_toa(b->score, nb, sizeof(nb)); s_cat(sb, nb, sizeof(sb));
    g_api->draw_text_fn(F14_BLD, bx + 220, by + 26, dk ? C_TXT_DK : C_TXT_LT, sb);
    if (b->over) g_api->draw_text_fn(F14_BLD, bx + 220, by + 60, 0xFFEF4444U, "GAME OVER");
    g_api->draw_button_fn(bx + 220, by + 100, 100, 34, "New Game", true, mx, my);
}

static void bl_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bw; (void)bh;
    BlocksApp *b = g_bl; if (!b) return;
    if (ev->type == EV_KEY_DOWN && !b->over) {
        if (ev->scancode == 0x4B && bl_fits(b, b->px - 1, b->py, b->prot)) b->px--;
        else if (ev->scancode == 0x4D && bl_fits(b, b->px + 1, b->py, b->prot)) b->px++;
        else if (ev->scancode == 0x50 && bl_fits(b, b->px, b->py + 1, b->prot)) b->py++;
        else if ((ev->scancode == 0x48 || ev->ch == ' ') && bl_fits(b, b->px, b->py, (b->prot + 1) & 3)) b->prot = (b->prot + 1) & 3;
        return;
    }
    if (ev->type == EV_MOUSE_DOWN && ev->btn == 1 && pt_in(ev->mx, ev->my, bx + 220, by + 100, 100, 34)) {
        m_set(b->board, 0, sizeof(b->board)); b->score = 0; b->lines = 0; b->over = false; bl_spawn(b);
    }
}

static void bl_close(void *win) { (void)win; if (g_bl) { g_api->free_fn(g_bl); g_bl = NULL; } }

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_bl = (BlocksApp *)api->malloc_fn(sizeof(BlocksApp));
    m_set(g_bl, 0, sizeof(BlocksApp));
    g_bl->seed = (uint32_t)api->timer_ms_fn() ^ 0x12345678U;
    g_bl->last_ms = (uint32_t)api->timer_ms_fn();
    bl_spawn(g_bl);
    api->win_create_fn("blocks", "Nova Blocks (.NOSP)", 340, 360, g_bl, bl_render, bl_ev, bl_close);
}
