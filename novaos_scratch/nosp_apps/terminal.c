#include "nosp_sdk.h"

typedef struct {
    char cmd[256];
    int  clen;
    char cwd[128];
    char out[4096];
    char hist[12][128];
    int  hist_cnt;
    int  hist_pos;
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

static bool eq_ci(const char *a, const char *b) {
    while (*a && *b) {
        if (lo_c(*a) != lo_c(*b)) return false;
        a++; b++;
    }
    return *a == '\0' && *b == '\0';
}

static const char *skip_ws(const char *p) {
    while (*p == ' ' || *p == '\t') p++;
    return p;
}

static void extract_arg(const char *p, char *out, size_t max, const char **next_out) {
    out[0] = '\0';
    p = skip_ws(p);
    char q = 0;
    if (*p == '"' || *p == '\'') q = *p++;
    size_t i = 0;
    while (*p && i + 1 < max) {
        if (q && *p == q) { p++; break; }
        if (!q && (*p == ' ' || *p == '\t')) break;
        out[i++] = *p++;
    }
    out[i] = '\0';
    if (next_out) *next_out = skip_ws(p);
}

static void resolve_path(const TermApp *t, const char *in, char *out, size_t max) {
    if (!in || !*in) { s_copy(out, t->cwd, max); return; }
    if ((in[0] >= 'A' && in[0] <= 'Z' && in[1] == ':') ||
        (in[0] >= 'a' && in[0] <= 'z' && in[1] == ':')) {
        s_copy(out, in, max);
    } else if (in[0] == '\\' || in[0] == '/') {
        s_copy(out, "C:", max);
        s_cat(out, in, max);
    } else if (s_cmp(in, "..") == 0) {
        s_copy(out, t->cwd, max);
        size_t n = s_len(out);
        if (n > 3 && out[n - 1] == '\\') out[--n] = '\0';
        while (n > 3 && out[n - 1] != '\\') out[--n] = '\0';
        if (n <= 3) s_copy(out, "C:\\", max);
    } else if (s_cmp(in, ".") == 0) {
        s_copy(out, t->cwd, max);
    } else {
        s_copy(out, t->cwd, max);
        size_t n = s_len(out);
        if (n > 0 && out[n - 1] != '\\') s_cat(out, "\\", max);
        s_cat(out, in, max);
    }
    for (size_t i = 0; out[i]; i++) if (out[i] == '/') out[i] = '\\';
}

static void call_ctl(TermApp *t, const char *cmd, const char *arg, const char *fallback) {
    if (g_api && g_api->app_ctl_fn) {
        char buf[384] = {0};
        g_api->app_ctl_fn(cmd, arg, buf, sizeof(buf));
        if (buf[0]) { term_append(t, buf); term_append(t, "\n"); return; }
    }
    if (fallback) { term_append(t, fallback); term_append(t, "\n"); }
}

static void cmd_ls(TermApp *t, const char *arg) {
    char path[128]; resolve_path(t, arg, path, sizeof(path));
    VfsEntry *ents = (VfsEntry *)g_api->malloc_fn(sizeof(VfsEntry) * 48);
    int n = g_api->vfs_list_fn(path, ents, 48);
    if (n <= 0) { term_append(t, "(empty or not found)\n"); g_api->free_fn(ents); return; }
    for (int i = 0; i < n; i++) {
        term_append(t, ents[i].is_dir ? "[DIR]  " : "       ");
        term_append(t, ents[i].name);
        if (!ents[i].is_dir) {
            char nb[24]; s_copy(nb, " (", sizeof(nb));
            char sb[16]; i_toa((int64_t)ents[i].size, sb, sizeof(sb));
            s_cat(nb, sb, sizeof(nb)); s_cat(nb, " B)", sizeof(nb));
            term_append(t, nb);
        }
        term_append(t, "\n");
    }
    g_api->free_fn(ents);
}

static void cmd_tree_rec(TermApp *t, const char *path, int depth) {
    if (depth > 2) return;
    VfsEntry *ents = (VfsEntry *)g_api->malloc_fn(sizeof(VfsEntry) * 24);
    int n = g_api->vfs_list_fn(path, ents, 24);
    for (int i = 0; i < n; i++) {
        for (int d = 0; d < depth; d++) term_append(t, "  ");
        term_append(t, ents[i].is_dir ? "+- [DIR] " : "+- ");
        term_append(t, ents[i].name); term_append(t, "\n");
        if (ents[i].is_dir && ents[i].name[0] != '.') {
            char sub[160]; s_copy(sub, path, sizeof(sub));
            size_t ln = s_len(sub);
            if (ln > 0 && sub[ln - 1] != '\\') s_cat(sub, "\\", sizeof(sub));
            s_cat(sub, ents[i].name, sizeof(sub));
            cmd_tree_rec(t, sub, depth + 1);
        }
    }
    g_api->free_fn(ents);
}

static void term_exec(TermApp *t, const char *raw) {
    const char *c = skip_ws(raw);
    term_append(t, t->cwd); term_append(t, "> "); term_append(t, c); term_append(t, "\n");
    if (!*c) return;

    if (t->hist_cnt < 12) s_copy(t->hist[t->hist_cnt++], c, 128);
    else {
        for (int i = 0; i < 11; i++) s_copy(t->hist[i], t->hist[i + 1], 128);
        s_copy(t->hist[11], c, 128);
    }
    t->hist_pos = t->hist_cnt;

    char verb[32]; const char *rest = NULL;
    extract_arg(c, verb, sizeof(verb), &rest);

    if (eq_ci(verb, "help") || eq_ci(verb, "?")) {
        term_append(t,
            "Nova OS Console (40+ Commands):\n"
            "  FS:   ls, dir, cd, pwd, tree, cat, type, head, tail, wc, touch,\n"
            "        write, echo, mkdir, rm, del, cp, copy, mv, ren, grep, find, hexdump\n"
            "  SYS:  ver, uname, neofetch, whoami, hostname, date, time, uptime,\n"
            "        free, mem, disks, lsblk, beep, theme, lock, reboot, shutdown\n"
            "  NET:  ping, curl, wget, ipconfig, ifconfig, eol, appshop, open\n"
            "  UTIL: calc, cal, history, clear, cls\n");
    } else if (eq_ci(verb, "clear") || eq_ci(verb, "cls")) {
        t->out[0] = '\0';
    } else if (eq_ci(verb, "pwd")) {
        term_append(t, t->cwd); term_append(t, "\n");
    } else if (eq_ci(verb, "cd")) {
        char a[128]; extract_arg(rest, a, sizeof(a), NULL);
        if (!a[0]) { term_append(t, t->cwd); term_append(t, "\n"); }
        else resolve_path(t, a, t->cwd, sizeof(t->cwd));
    } else if (eq_ci(verb, "ls") || eq_ci(verb, "dir")) {
        char a[128]; extract_arg(rest, a, sizeof(a), NULL);
        cmd_ls(t, a);
    } else if (eq_ci(verb, "tree")) {
        char a[128]; extract_arg(rest, a, sizeof(a), NULL);
        char p[128]; resolve_path(t, a, p, sizeof(p));
        term_append(t, p); term_append(t, "\n");
        cmd_tree_rec(t, p, 0);
    } else if (eq_ci(verb, "cat") || eq_ci(verb, "type") || eq_ci(verb, "head") || eq_ci(verb, "tail")) {
        char a[128]; extract_arg(rest, a, sizeof(a), NULL);
        char p[128]; resolve_path(t, a, p, sizeof(p));
        uint8_t *d = NULL; size_t sz = 0;
        if (g_api->vfs_read_fn(p, &d, &sz)) {
            char buf[640];
            size_t off = 0, cp = sz;
            if (eq_ci(verb, "head") && cp > 256) cp = 256;
            else if (eq_ci(verb, "tail") && sz > 256) { off = sz - 256; cp = 256; }
            else if (cp > 600) cp = 600;
            memcpy(buf, d + off, cp); buf[cp] = '\0';
            term_append(t, buf); term_append(t, "\n");
            g_api->free_fn(d);
        } else term_append(t, "File not found.\n");
    } else if (eq_ci(verb, "wc")) {
        char a[128]; extract_arg(rest, a, sizeof(a), NULL);
        char p[128]; resolve_path(t, a, p, sizeof(p));
        uint8_t *d = NULL; size_t sz = 0;
        if (g_api->vfs_read_fn(p, &d, &sz)) {
            int lines = 0, words = 0; bool inw = false;
            for (size_t i = 0; i < sz; i++) {
                if (d[i] == '\n') lines++;
                if (d[i] == ' ' || d[i] == '\n' || d[i] == '\t' || d[i] == '\r') inw = false;
                else if (!inw) { inw = true; words++; }
            }
            char nb[16];
            term_append(t, "lines="); i_toa(lines, nb, sizeof(nb)); term_append(t, nb);
            term_append(t, " words="); i_toa(words, nb, sizeof(nb)); term_append(t, nb);
            term_append(t, " bytes="); i_toa((int64_t)sz, nb, sizeof(nb)); term_append(t, nb);
            term_append(t, "\n");
            g_api->free_fn(d);
        } else term_append(t, "File not found.\n");
    } else if (eq_ci(verb, "touch")) {
        char a[128]; extract_arg(rest, a, sizeof(a), NULL);
        char p[128]; resolve_path(t, a, p, sizeof(p));
        term_append(t, g_api->vfs_write_fn(p, "", 0) ? "[OK] Created.\n" : "Failed.\n");
    } else if (eq_ci(verb, "write")) {
        char a[128]; const char *txt = NULL;
        extract_arg(rest, a, sizeof(a), &txt);
        char p[128]; resolve_path(t, a, p, sizeof(p));
        term_append(t, (a[0] && g_api->vfs_write_fn(p, txt ? txt : "", txt ? s_len(txt) : 0))
                       ? "[OK] Written.\n" : "Usage: write <file> <text>\n");
    } else if (eq_ci(verb, "echo")) {
        term_append(t, rest); term_append(t, "\n");
    } else if (eq_ci(verb, "mkdir")) {
        char a[128]; extract_arg(rest, a, sizeof(a), NULL);
        char p[128]; resolve_path(t, a, p, sizeof(p));
        term_append(t, g_api->vfs_mkdir_fn(p) ? "[OK] Created directory.\n" : "Failed.\n");
    } else if (eq_ci(verb, "rm") || eq_ci(verb, "del")) {
        char a[128]; extract_arg(rest, a, sizeof(a), NULL);
        char p[128]; resolve_path(t, a, p, sizeof(p));
        term_append(t, g_api->vfs_delete_fn(p) ? "[OK] Deleted.\n" : "Delete failed.\n");
    } else if (eq_ci(verb, "cp") || eq_ci(verb, "copy") || eq_ci(verb, "mv") || eq_ci(verb, "ren")) {
        char a1[128], a2[128]; const char *r2 = NULL;
        extract_arg(rest, a1, sizeof(a1), &r2);
        extract_arg(r2 ? r2 : "", a2, sizeof(a2), NULL);
        char p1[128], p2[128]; resolve_path(t, a1, p1, sizeof(p1)); resolve_path(t, a2, p2, sizeof(p2));
        uint8_t *d = NULL; size_t sz = 0;
        if (a1[0] && a2[0] && g_api->vfs_read_fn(p1, &d, &sz)) {
            bool ok = g_api->vfs_write_fn(p2, d, sz);
            g_api->free_fn(d);
            if (ok && (eq_ci(verb, "mv") || eq_ci(verb, "ren"))) g_api->vfs_delete_fn(p1);
            term_append(t, ok ? "[OK] Done.\n" : "Write failed.\n");
        } else term_append(t, "Source not found.\n");
    } else if (eq_ci(verb, "grep")) {
        char pat[64], a[128]; const char *r2 = NULL;
        extract_arg(rest, pat, sizeof(pat), &r2);
        extract_arg(r2 ? r2 : "", a, sizeof(a), NULL);
        char p[128]; resolve_path(t, a, p, sizeof(p));
        uint8_t *d = NULL; size_t sz = 0;
        if (pat[0] && g_api->vfs_read_fn(p, &d, &sz)) {
            int hits = 0;
            size_t i = 0;
            while (i < sz && hits < 12) {
                char line[160]; size_t k = 0;
                while (i < sz && d[i] != '\n' && k < 150) { if (d[i] != '\r') line[k++] = (char)d[i]; i++; }
                while (i < sz && d[i] != '\n') i++;
                if (i < sz) i++;
                line[k] = '\0';
                if (has_tok_ci(line, pat)) { term_append(t, line); term_append(t, "\n"); hits++; }
            }
            if (hits == 0) term_append(t, "(no matches)\n");
            g_api->free_fn(d);
        } else term_append(t, "Usage: grep <pattern> <file>\n");
    } else if (eq_ci(verb, "find")) {
        char pat[64]; extract_arg(rest, pat, sizeof(pat), NULL);
        VfsEntry *ents = (VfsEntry *)g_api->malloc_fn(sizeof(VfsEntry) * 48);
        int n = g_api->vfs_list_fn(t->cwd, ents, 48);
        for (int i = 0; i < n; i++) {
            if (!pat[0] || has_tok_ci(ents[i].name, pat)) {
                term_append(t, ents[i].name); term_append(t, "\n");
            }
        }
        g_api->free_fn(ents);
    } else if (eq_ci(verb, "hexdump")) {
        char a[128]; extract_arg(rest, a, sizeof(a), NULL);
        char p[128]; resolve_path(t, a, p, sizeof(p));
        uint8_t *d = NULL; size_t sz = 0;
        if (g_api->vfs_read_fn(p, &d, &sz)) {
            static const char HX[] = "0123456789ABCDEF";
            size_t lim = sz < 128 ? sz : 128;
            for (size_t off = 0; off < lim; off += 16) {
                char row[80]; int rp = 0;
                for (int b = 0; b < 16 && off + (size_t)b < lim; b++) {
                    uint8_t v = d[off + (size_t)b];
                    row[rp++] = HX[v >> 4]; row[rp++] = HX[v & 0xF]; row[rp++] = ' ';
                }
                row[rp] = '\0';
                term_append(t, row); term_append(t, "\n");
            }
            g_api->free_fn(d);
        } else term_append(t, "File not found.\n");
    } else if (eq_ci(verb, "ver") || eq_ci(verb, "uname")) {
        call_ctl(t, "ver", "", "Nova OS Bare-Metal x86_64/x86 Kernel");
    } else if (eq_ci(verb, "neofetch")) {
        term_append(t, "   _   _                  ___  ____  \n");
        term_append(t, "  | \\ | | _____   ____ _ / _ \\/ ___| \n");
        term_append(t, "  |  \\| |/ _ \\ \\ / / _` | | | \\___ \\ \n");
        term_append(t, "  |_|\\__|\\___/\\_/ \\__,_|\\___/|____/ \n");
        call_ctl(t, "ver", "", "Nova OS 2.00 Final Beta");
        term_append(t, "  Kernel: Bare-Metal Zero-Linux ELF64/32\n  Audio:  AC'97 + Intel HD Audio (HDA)\n");
    } else if (eq_ci(verb, "whoami")) {
        term_append(t, "User (Administrator)\n");
    } else if (eq_ci(verb, "hostname")) {
        term_append(t, "NOVA-PC\n");
    } else if (eq_ci(verb, "date") || eq_ci(verb, "time")) {
        int y=2026, mo=12, d=13, h=0, m=0, s=0;
        g_api->rtc_fn(&y, &mo, &d, &h, &m, &s);
        char b[48], nb[16];
        i_toa(y, nb, sizeof(nb)); s_copy(b, nb, sizeof(b)); s_cat(b, "-", sizeof(b));
        i_toa(mo, nb, sizeof(nb)); s_cat(b, nb, sizeof(b)); s_cat(b, "-", sizeof(b));
        i_toa(d, nb, sizeof(nb)); s_cat(b, nb, sizeof(b)); s_cat(b, " ", sizeof(b));
        i_toa(h, nb, sizeof(nb)); s_cat(b, nb, sizeof(b)); s_cat(b, ":", sizeof(b));
        i_toa(m, nb, sizeof(nb)); s_cat(b, nb, sizeof(b)); s_cat(b, ":", sizeof(b));
        i_toa(s, nb, sizeof(nb)); s_cat(b, nb, sizeof(b)); s_cat(b, " UTC\n", sizeof(b));
        term_append(t, b);
    } else if (eq_ci(verb, "uptime")) {
        uint64_t sec = g_api->timer_ms_fn() / 1000ULL;
        char nb[24]; i_toa((int64_t)sec, nb, sizeof(nb));
        term_append(t, "Uptime: "); term_append(t, nb); term_append(t, "s\n");
    } else if (eq_ci(verb, "free") || eq_ci(verb, "mem")) {
        call_ctl(t, "ver", "", "Heap OK");
    } else if (eq_ci(verb, "disks") || eq_ci(verb, "lsblk")) {
        for (int i = 0; i < 4; i++) {
            char di[96]; g_api->disk_info_fn(i, di, sizeof(di));
            if (di[0]) { term_append(t, di); term_append(t, "\n"); }
        }
    } else if (eq_ci(verb, "beep")) {
        char a1[16], a2[16]; const char *r2 = NULL;
        extract_arg(rest, a1, sizeof(a1), &r2);
        extract_arg(r2 ? r2 : "", a2, sizeof(a2), NULL);
        int fq = a1[0] ? s_atoi(a1) : 660;
        int ms = a2[0] ? s_atoi(a2) : 140;
        g_api->audio_tone_fn(fq > 40 ? fq : 660, ms > 10 ? ms : 140);
        term_append(t, "[OK] Tone played.\n");
    } else if (eq_ci(verb, "ping")) {
        char host[96]; extract_arg(rest, host, sizeof(host), NULL);
        if (!host[0]) { term_append(t, "Usage: ping <host>\n"); return; }
        int rtt = 0;
        if (g_api->ping_fn(host, &rtt)) {
            char nb[16]; i_toa(rtt, nb, sizeof(nb));
            term_append(t, "Reply from "); term_append(t, host);
            term_append(t, ": rtt="); term_append(t, nb); term_append(t, " ms\n");
        } else term_append(t, "Request timed out.\n");
    } else if (eq_ci(verb, "curl") || eq_ci(verb, "wget")) {
        char url[192], dst[128]; const char *r2 = NULL;
        extract_arg(rest, url, sizeof(url), &r2);
        extract_arg(r2 ? r2 : "", dst, sizeof(dst), NULL);
        if (!url[0]) { term_append(t, "Usage: curl <url>\n"); return; }
        uint8_t *dat = NULL; size_t sz = 0; int st = 0; char err[96] = {0};
        if (g_api->http_get_fn(url, &dat, &sz, &st, err, sizeof(err)) && dat) {
            if (eq_ci(verb, "wget") && dst[0]) {
                char p[128]; resolve_path(t, dst, p, sizeof(p));
                g_api->vfs_write_fn(p, dat, sz);
                term_append(t, "[OK] Saved to file.\n");
            } else {
                char buf[384]; size_t cp = sz < 360 ? sz : 360;
                memcpy(buf, dat, cp); buf[cp] = '\0';
                term_append(t, buf); term_append(t, "\n");
            }
            g_api->free_fn(dat);
        } else {
            term_append(t, err[0] ? err : "HTTP request failed.\n"); term_append(t, "\n");
        }
    } else if (eq_ci(verb, "ipconfig") || eq_ci(verb, "ifconfig")) {
        term_append(t, "Interface eth0 (Intel PRO/1000 MT): DHCP Active\n");
    } else if (eq_ci(verb, "calc")) {
        char a[24], op[8], b[24]; const char *r2 = NULL, *r3 = NULL;
        extract_arg(rest, a, sizeof(a), &r2);
        extract_arg(r2 ? r2 : "", op, sizeof(op), &r3);
        extract_arg(r3 ? r3 : "", b, sizeof(b), NULL);
        int64_t x = s_atoi(a), y = s_atoi(b), res = 0;
        if (op[0] == '+') res = x + y;
        else if (op[0] == '-') res = x - y;
        else if (op[0] == '*') res = x * y;
        else if (op[0] == '/' && y != 0) res = x / y;
        else if (op[0] == '%' && y != 0) res = x % y;
        char nb[24]; i_toa(res, nb, sizeof(nb));
        term_append(t, "= "); term_append(t, nb); term_append(t, "\n");
    } else if (eq_ci(verb, "cal")) {
        term_append(t, "   December 2026\nSu Mo Tu We Th Fr Sa\n       1  2  3  4  5\n 6  7  8  9 10 11 12\n13 14 15 16 17 18 19\n20 21 22 23 24 25 26\n27 28 29 30 31\n");
    } else if (eq_ci(verb, "history")) {
        for (int i = 0; i < t->hist_cnt; i++) {
            char nb[8]; i_toa(i + 1, nb, sizeof(nb));
            term_append(t, nb); term_append(t, ": "); term_append(t, t->hist[i]); term_append(t, "\n");
        }
    } else if (eq_ci(verb, "open")) {
        char target[96]; extract_arg(rest, target, sizeof(target), NULL);
        bool is_shop = (has_tok_ci(target, "appshop") || has_tok_ci(target, "appstore"));
        if (is_shop) {
            if (has_tok_ci(rest, "revive")) call_ctl(t, "appshop_revive", "", "[OK] App Shop revived.");
            else if (has_tok_ci(rest, "status")) call_ctl(t, "appshop_status", "", "App Shop status unavailable.");
            else if (has_tok_ci(rest, "lock")) call_ctl(t, "appshop_lock", "", "App Shop locked.");
            else call_ctl(t, "open_app", "appstore", "Opening App Shop...");
        } else if (target[0]) {
            call_ctl(t, "open_app", target, "Launched package.");
        } else {
            term_append(t, "Usage: open \"<app>.nosp\"\n");
        }
    } else if (eq_ci(verb, "appshop")) {
        if (has_tok_ci(rest, "revive")) call_ctl(t, "appshop_revive", "", NULL);
        else if (has_tok_ci(rest, "lock")) call_ctl(t, "appshop_lock", "", NULL);
        else if (has_tok_ci(rest, "status")) call_ctl(t, "appshop_status", "", NULL);
        else call_ctl(t, "open_app", "appstore", NULL);
    } else if (eq_ci(verb, "eol")) {
        if (has_tok_ci(rest, "update")) call_ctl(t, "eol_update", "", NULL);
        else if (has_tok_ci(rest, "revive")) call_ctl(t, "appshop_revive", "", NULL);
        else call_ctl(t, "eol_status", "", NULL);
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
    char pr[384]; s_copy(pr, t->cwd, sizeof(pr)); s_cat(pr, "> ", sizeof(pr)); s_cat(pr, t->cmd, sizeof(pr)); s_cat(pr, "_", sizeof(pr));
    g_api->draw_text_fn(F14_REG, bx + 20, by + bh - 32, 0xFF38BDF8U, pr);
}

static void term_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bx; (void)by; (void)bw; (void)bh;
    TermApp *t = g_tm; if (!t || ev->type != EV_KEY_DOWN) return;
    if (ev->ctrl && (ev->ch == 'v' || ev->ch == 'V' || ev->scancode == 0x2F)) {
        uint8_t *cb = NULL; size_t csz = 0;
        if (g_api->vfs_read_fn("C:\\SYSTEM\\CLIPBOARD.TXT", &cb, &csz) && cb && csz > 0) {
            for (size_t i = 0; i < csz && t->clen < 250; i++) {
                char ch = (char)cb[i];
                if (ch >= 0x20 && ch < 0x7F) t->cmd[t->clen++] = ch;
            }
            t->cmd[t->clen] = '\0';
            g_api->free_fn(cb);
        }
        return;
    }
    if (ev->ch == '\n') { term_exec(t, t->cmd); t->cmd[0] = '\0'; t->clen = 0; }
    else if (ev->ch == '\b') { if (t->clen > 0) t->cmd[--t->clen] = '\0'; }
    else if (ev->ch >= 0x20 && ev->ch < 0x7F && t->clen < 250) {
        t->cmd[t->clen++] = ev->ch; t->cmd[t->clen] = '\0';
    }
}

static void term_close(void *win) { (void)win; if (g_tm) { g_api->free_fn(g_tm); g_tm = NULL; } }

void app_main(const NovaAppApi *api, const char *arg) {
    bool is_admin = (arg && s_cmp(arg, "admin") == 0);
    g_api = api;
    g_tm = (TermApp *)api->malloc_fn(sizeof(TermApp));
    m_set(g_tm, 0, sizeof(TermApp));
    s_copy(g_tm->cwd, "C:\\", sizeof(g_tm->cwd));
    s_copy(g_tm->out, is_admin
        ? "Administrator: Nova OS Command Prompt\nElevated privileges active (Ctrl+V pastes copied file addresses).\n\n"
        : "Nova OS Bare-Metal Console (40+ Commands)\nType 'help' or Ctrl+V to paste copied file path\n\n", sizeof(g_tm->out));
    call_ctl(g_tm, "eol_status", "", NULL);
    api->win_create_fn("terminal", is_admin ? "Administrator: Command Prompt (.NOSP)" : "Terminal (.NOSP)",
                       700, 460, g_tm, term_render, term_ev, term_close);
}
