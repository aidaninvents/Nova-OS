#include "nosp_sdk.h"

typedef struct {
    char cmd[256];
    int  clen;
    char out[2048];
} TermApp;

static TermApp *g_tm = NULL;

static void term_append(TermApp *t, const char *s) {
    if (s_len(t->out) + s_len(s) >= sizeof(t->out) - 4) {
        size_t keep = sizeof(t->out) / 2;
        memmove(t->out, t->out + s_len(t->out) - keep, keep + 1);
    }
    s_cat(t->out, s, sizeof(t->out));
}

static void term_exec(TermApp *t, const char *c) {
    term_append(t, "C:\\> "); term_append(t, c); term_append(t, "\n");
    if (s_cmp(c, "help") == 0) {
        term_append(t, "Commands: ver, dir [path], cat <file>, mkdir <path>, ping <host>, disks, clear\n");
    } else if (s_cmp(c, "ver") == 0) {
        term_append(t, "Nova OS 2.00 Beta 6 Build 27500 (Bare-Metal x86_64 Kernel + FAT32)\n");
    } else if (s_cmp(c, "clear") == 0) {
        t->out[0] = '\0';
    } else if (s_cmp(c, "disks") == 0) {
        for (int i = 0; i < 4; i++) {
            char di[96]; g_api->disk_info_fn(i, di, sizeof(di));
            if (di[0]) { term_append(t, di); term_append(t, "\n"); }
        }
    } else if (memcmp(c, "dir", 3) == 0) {
        const char *p = (c[3] == ' ' && c[4]) ? c + 4 : "C:\\";
        VfsEntry *ents = (VfsEntry *)g_api->malloc_fn(sizeof(VfsEntry) * 24);
        int n = g_api->vfs_list_fn(p, ents, 24);
        for (int i = 0; i < n; i++) {
            term_append(t, ents[i].is_dir ? "[DIR]  " : "       ");
            term_append(t, ents[i].name);
            term_append(t, "\n");
        }
        g_api->free_fn(ents);
    } else if (memcmp(c, "cat ", 4) == 0) {
        uint8_t *d = NULL; size_t sz = 0;
        if (g_api->vfs_read_fn(c + 4, &d, &sz)) {
            char buf[512]; size_t cp = sz < 500 ? sz : 500;
            memcpy(buf, d, cp); buf[cp] = '\0';
            term_append(t, buf); term_append(t, "\n");
            g_api->free_fn(d);
        } else term_append(t, "File not found.\n");
    } else if (memcmp(c, "mkdir ", 6) == 0) {
        term_append(t, g_api->vfs_mkdir_fn(c + 6) ? "Created.\n" : "Failed.\n");
    } else if (memcmp(c, "ping ", 5) == 0) {
        int rtt = 0;
        if (g_api->ping_fn(c + 5, &rtt)) {
            char nb[16]; i_toa(rtt, nb, sizeof(nb));
            term_append(t, "Reply from "); term_append(t, c + 5);
            term_append(t, ": rtt="); term_append(t, nb); term_append(t, " ms\n");
        } else term_append(t, "Request timed out.\n");
    } else if (c[0]) {
        term_append(t, "Unknown command. Type 'help'.\n");
    }
}

static void term_render(void *win, int bx, int by, int bw, int bh) {
    (void)win;
    TermApp *t = g_tm; if (!t) return;
    g_api->fill_rect_fn(bx, by, bw, bh, 0xFF0C1220U);
    int y = by + 12;
    const char *p = t->out;
    while (*p && y < by + bh - 46) {
        char line[128]; int k = 0;
        while (*p && *p != '\n' && k < 84) line[k++] = *p++;
        line[k] = '\0';
        if (*p == '\n') p++;
        g_api->draw_text_fn(F12_REG, bx + 14, y, 0xFFE2E8F0U, line);
        y += 18;
    }
    g_api->fill_rrect_fn(bx + 12, by + bh - 38, bw - 24, 30, 6, 0xFF1E293BU);
    char pr[280]; s_copy(pr, "C:\\> ", sizeof(pr)); s_cat(pr, t->cmd, sizeof(pr)); s_cat(pr, "_", sizeof(pr));
    g_api->draw_text_fn(F14_REG, bx + 20, by + bh - 32, 0xFF38BDF8U, pr);
}

static void term_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bx; (void)by; (void)bw; (void)bh;
    TermApp *t = g_tm; if (!t || ev->type != EV_KEY_DOWN) return;
    if (ev->ch == '\n') { term_exec(t, t->cmd); t->cmd[0] = '\0'; t->clen = 0; }
    else if (ev->ch == '\b') { if (t->clen > 0) t->cmd[--t->clen] = '\0'; }
    else if (ev->ch >= 0x20 && ev->ch < 0x7F && t->clen < 250) {
        t->cmd[t->clen++] = ev->ch; t->cmd[t->clen] = '\0';
    }
}

static void term_close(void *win) { (void)win; if (g_tm) { g_api->free_fn(g_tm); g_tm = NULL; } }

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_tm = (TermApp *)api->malloc_fn(sizeof(TermApp));
    m_set(g_tm, 0, sizeof(TermApp));
    s_copy(g_tm->out, "Nova OS 2.00 Beta 6 Build 27500 Bare-Metal Shell\nType 'help' for commands.\n\n", sizeof(g_tm->out));
    api->win_create_fn("terminal", "Terminal (.NOSP)", 680, 440, g_tm, term_render, term_ev, term_close);
}
