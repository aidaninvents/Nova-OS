#include "nosp_sdk.h"

typedef struct {
    bool     has_run;
    int64_t  cpu_score;
    int64_t  mem_mb_s;
    int64_t  disk_kb_s;
    int64_t  total_score;
    char     status[64];
} BenchApp;

static BenchApp *g_bn = NULL;

static void bn_run(BenchApp *b) {
    s_copy(b->status, "Running CPU + RAM + FAT32 benchmark...", sizeof(b->status));
    /* 1. CPU integer ALU benchmark */
    uint64_t t0 = g_api->timer_ms_fn();
    volatile uint32_t acc = 0x12345678U;
    for (uint32_t i = 1; i <= 4000000U; i++) {
        acc = (acc ^ i) * 2654435761U + (acc >> 3);
    }
    uint64_t dt_cpu = g_api->timer_ms_fn() - t0;
    if (dt_cpu == 0) dt_cpu = 1;
    b->cpu_score = (int64_t)(400000U / dt_cpu);

    /* 2. Memory bandwidth benchmark (16 x 256 KB copies = 4 MB) */
    size_t bsz = 256U * 1024U;
    uint8_t *src = (uint8_t *)g_api->malloc_fn(bsz);
    uint8_t *dst = (uint8_t *)g_api->malloc_fn(bsz);
    if (src && dst) {
        m_set(src, 0x5A, bsz);
        uint64_t tm0 = g_api->timer_ms_fn();
        for (int r = 0; r < 32; r++) {
            m_cpy(dst, src, bsz);
            src[0] = (uint8_t)r;
        }
        uint64_t dt_mem = g_api->timer_ms_fn() - tm0;
        if (dt_mem == 0) dt_mem = 1;
        /* 32 * 256 KB = 8 MB */
        b->mem_mb_s = (int64_t)((8000ULL) / dt_mem);
    }
    if (src) g_api->free_fn(src);
    if (dst) g_api->free_fn(dst);

    /* 3. FAT32 Disk Write+Read benchmark (64 KB file) */
    uint8_t *fbuf = (uint8_t *)g_api->malloc_fn(65536);
    if (fbuf) {
        m_set(fbuf, 0xA5, 65536);
        uint64_t td0 = g_api->timer_ms_fn();
        g_api->vfs_write_fn("C:\\SYSTEM\\BENCH.TMP", fbuf, 65536);
        uint8_t *rbuf = NULL; size_t rsz = 0;
        if (g_api->vfs_read_fn("C:\\SYSTEM\\BENCH.TMP", &rbuf, &rsz) && rbuf) g_api->free_fn(rbuf);
        g_api->vfs_delete_fn("C:\\SYSTEM\\BENCH.TMP");
        uint64_t dt_disk = g_api->timer_ms_fn() - td0;
        if (dt_disk == 0) dt_disk = 1;
        b->disk_kb_s = (int64_t)(128000ULL / dt_disk);
        g_api->free_fn(fbuf);
    }

    b->total_score = b->cpu_score + b->mem_mb_s + (b->disk_kb_s / 4);
    b->has_run = true;
    s_copy(b->status, "Benchmark complete (Bare-Metal x86/x64)", sizeof(b->status));
    g_api->audio_tone_fn(784, 90);
}

static void bn_draw_bar(int x, int y, int w, const char *lbl, int64_t val, int64_t max_v, const char *unit, uint32_t col, bool dk) {
    char txt[64], nb[24];
    s_copy(txt, lbl, sizeof(txt));
    s_cat(txt, ": ", sizeof(txt));
    i_toa(val, nb, sizeof(nb)); s_cat(txt, nb, sizeof(txt));
    s_cat(txt, " ", sizeof(txt)); s_cat(txt, unit, sizeof(txt));
    g_api->draw_text_fn(F14_BLD, x, y, dk ? C_TXT_DK : C_TXT_LT, txt);
    g_api->fill_rrect_fn(x, y + 22, w, 14, 7, dk ? 0xFF334155U : 0xFFCBD5E1U);
    int fw = (max_v > 0) ? (int)((val * w) / max_v) : 0;
    if (fw > w) fw = w;
    if (fw < 8 && val > 0) fw = 8;
    if (fw > 0) g_api->fill_rrect_fn(x, y + 22, fw, 14, 7, col);
}

static void bn_render(void *win, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    BenchApp *b = g_bn; if (!b) return;
    bool dk = g_api->is_dark_fn();
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);

    g_api->fill_rrect_fn(bx + 14, by + 12, bw - 28, 52, 10, dk ? 0xFF1E293BU : 0xFFEFF4FAU);
    g_api->draw_text_fn(F14_BLD, bx + 26, by + 20, dk ? C_TXT_DK : C_TXT_LT, "NovaBench System Benchmark");
    g_api->draw_text_fn(F12_REG, bx + 26, by + 40, dk ? 0xFF94A3B8U : 0xFF64748BU, b->status);
    g_api->draw_button_fn(bx + bw - 134, by + 21, 108, 34, b->has_run ? "Re-Run" : "Run Test", true, mx, my);

    if (b->has_run) {
        bn_draw_bar(bx + 22, by + 82, bw - 44, "CPU Integer ALU", b->cpu_score, 8000, "pts", 0xFF0078D4U, dk);
        bn_draw_bar(bx + 22, by + 132, bw - 44, "RAM Bandwidth", b->mem_mb_s, 4000, "MB/s", 0xFF10B981U, dk);
        bn_draw_bar(bx + 22, by + 182, bw - 44, "FAT32 Disk I/O", b->disk_kb_s, 10000, "KB/s", 0xFFF59E0BU, dk);

        g_api->fill_rrect_fn(bx + 22, by + 236, bw - 44, 52, 10, 0xFF0078D4U);
        char sc[48], nb[20];
        s_copy(sc, "Overall NovaBench Score: ", sizeof(sc));
        i_toa(b->total_score, nb, sizeof(nb)); s_cat(sc, nb, sizeof(sc));
        g_api->draw_text_fn(F14_BLD, bx + 38, by + 252, 0xFFFFFFFFU, sc);
    } else {
        g_api->draw_text_fn(F14_REG, bx + 26, by + 110, dk ? 0xFF94A3B8U : 0xFF475569U,
                            "Click 'Run Test' to measure CPU, RAM & FAT32 speed.");
    }
}

static void bn_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    BenchApp *b = g_bn; if (!b || ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;
    if (pt_in(ev->mx, ev->my, bx + bw - 134, by + 21, 108, 34)) {
        bn_run(b);
    }
}

static void bn_close(void *win) { (void)win; if (g_bn) { g_api->free_fn(g_bn); g_bn = NULL; } }

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_bn = (BenchApp *)api->malloc_fn(sizeof(BenchApp));
    m_set(g_bn, 0, sizeof(BenchApp));
    s_copy(g_bn->status, "Ready to benchmark bare-metal hardware", sizeof(g_bn->status));
    api->win_create_fn("sysbench", "NovaBench (.NOSP)", 430, 314, g_bn, bn_render, bn_ev, bn_close);
}
