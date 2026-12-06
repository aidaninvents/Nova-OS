#include "nosp_sdk.h"

typedef struct {
    char cmd[256];
    int  clen;
    char out[3072];
} TermApp;

static TermApp *g_tm = NULL;

static void term_append(TermApp *t, const char *s) {
    if (!s || !*s) return;
    size_t add = s_len(s), cur = s_len(t->out);
    if (cur + add >= sizeof(t->out) - 4) {
        size_t keep = sizeof(t->out) / 2;
        if (keep > cur) keep = cur;
        memmove(t->out, t->out + cur - keep, keep + 1);
    }
    s_cat(t->out, s, sizeof(t->out));
}

static char lo_c(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }

static bool has_tok_ci(const char *s, const char *sub) {
    if (!s || !sub || !*sub) return false;
    for (; *s; s++) {
        const char *a = s, *b = sub;
        while (*a && *b && lo_c(*a) == lo_c(*b)) { a++; b++; }
        if (!*b) return true;
    }
    return false;
}

static const char *skip_ws(const char *p) {
    while (*p == ' ' || *p == '\t') p++;
    return p;
}

static void extract_first_arg(const char *p, char *out, size_t max) {
    out[0] = '\0';
    p = skip_ws(p);
    char q = 0;
    if (*p == '"' || *p == '\'') q = *p++;
    size_t i = 0;
    while (*p && i + 1 < max) {
        if (q && *p == q) break;
        if (!q && (*p == ' ' || *p == '\t')) break;
        out[i++] = *p++;
    }
    out[i] = '\0';
}

static void call_ctl(TermApp *t, const char *cmd, const char *arg, const char *fallback) {
    if (g_api && g_api->app_ctl_fn) {
        char buf[384] = {0};
        g_api->app_ctl_fn(cmd, arg, buf, sizeof(buf));
        if (buf[0]) { term_append(t, buf); term_append(t, "\n"); return; }
    }
    if (fallback) { term_append(t, fallback); term_append(t, "\n"); }
}

static void term_exec(TermApp *t, const char *raw) {
    const char *c = skip_ws(raw);
    term_append(t, "C:\\> "); term_append(t, c); term_append(t, "\n");
    if (!*c) return;

    if (s_cmp(c, "help") == 0) {
        term_append(t,
            "Nova OS Console Commands:\n"
            "  open \"appshop.nosp\" - revive  Revive App Shop after End of Support\n"
            "  open \"appshop.nosp\" - status  Check EOL & App Shop status\n"
            "  open \"appshop.nosp\" - lock    Restore App Shop EOL lock\n"
            "  open \"<app>.nosp\"             Launch app (chrome, clock, settings...)\n"
            "  eol [-status|-update|-revive] Lifecycle EOL status or final update\n"
            "  ver, dir [path], cat <file>, mkdir <path>, ping <host>, disks, clear\n");
    } else if (s_cmp(c, "ver") == 0) {
        call_ctl(t, "ver", "", "Nova OS Bare-Metal x86_64 Kernel");
    } else if (s_cmp(c, "clear") == 0) {
        t->out[0] = '\0';
    } else if (has_tok_ci(c, "open ") || has_tok_ci(c, "open\t")) {
        const char *rest = skip_ws(c + 4);
        char target[96];
        extract_first_arg(rest, target, sizeof(target));
        bool is_shop = (has_tok_ci(target, "appshop") || has_tok_ci(target, "appstore"));
        if (is_shop) {
            if (has_tok_ci(rest, "revive")) {
                call_ctl(t, "appshop_revive", "", "[OK] App Shop revived.");
            } else if (has_tok_ci(rest, "status")) {
                call_ctl(t, "appshop_status", "", "App Shop status unavailable.");
            } else if (has_tok_ci(rest, "lock")) {
                call_ctl(t, "appshop_lock", "", "App Shop locked.");
            } else {
                call_ctl(t, "open_app", "appstore", "Opening App Shop...");
            }
        } else if (target[0]) {
            call_ctl(t, "open_app", target, "Launched package.");
        } else {
            term_append(t, "Usage: open \"appshop.nosp\" - revive\n");
        }
    } else if (s_cmp(c, "appshop") == 0 || has_tok_ci(c, "appshop ")) {
        if (has_tok_ci(c, "revive")) call_ctl(t, "appshop_revive", "", NULL);
        else if (has_tok_ci(c, "lock")) call_ctl(t, "appshop_lock", "", NULL);
        else if (has_tok_ci(c, "status")) call_ctl(t, "appshop_status", "", NULL);
        else call_ctl(t, "open_app", "appstore", NULL);
    } else if (s_cmp(c, "eol") == 0 || has_tok_ci(c, "eol ")) {
        if (has_tok_ci(c, "update")) call_ctl(t, "eol_update", "", NULL);
        else if (has_tok_ci(c, "revive")) call_ctl(t, "appshop_revive", "", NULL);
        else call_ctl(t, "eol_status", "", NULL);
    } else if (s_cmp(c, "disks") == 0) {
        for (int i = 0; i < 4; i++) {
            char di[96]; g_api->disk_info_fn(i, di, sizeof(di));
            if (di[0]) { term_append(t, di); term_append(t, "\n"); }
        }
    } else if (memcmp(c, "dir", 3) == 0 && (c[3] == '\0' || c[3] == ' ')) {
        const char *p = (c[3] == ' ' && c[4]) ? skip_ws(c + 4) : "C:\\";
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
    } else {
        term_append(t, "Unknown command. Type 'help'.\n");
    }
}

static void term_render(void *win, int bx, int by, int bw, int bh) {
    (void)win;
    TermApp *t = g_tm; if (!t) return;
    g_api->fill_rect_fn(bx, by, bw, bh, 0xFF0C1220U);

    int max_lines = (bh - 58) / 18;
    if (max_lines < 4) max_lines = 4;
    int total_lines = 0;
    for (const char *q = t->out; *q; ) {
        int k = 0;
        while (*q && *q != '\n' && k < 84) { q++; k++; }
        if (*q == '\n') q++;
        total_lines++;
    }
    int skip = total_lines > max_lines ? (total_lines - max_lines) : 0;

    int y = by + 12, cur_l = 0;
    const char *p = t->out;
    while (*p && y < by + bh - 46) {
        char line[128]; int k = 0;
        while (*p && *p != '\n' && k < 84) line[k++] = *p++;
        line[k] = '\0';
        if (*p == '\n') p++;
        if (cur_l++ >= skip) {
            uint32_t col = has_tok_ci(line, "[OK]") || has_tok_ci(line, "revived") ? 0xFF4ADE80U : 0xFFE2E8F0U;
            g_api->draw_text_fn(F12_REG, bx + 14, y, col, line);
            y += 18;
        }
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
    s_copy(g_tm->out, "Nova OS Bare-Metal Console\nType 'help' or open \"appshop.nosp\" - revive\n\n", sizeof(g_tm->out));
    call_ctl(g_tm, "eol_status", "", NULL);
    api->win_create_fn("terminal", "Terminal (.NOSP)", 680, 440, g_tm, term_render, term_ev, term_close);
}
