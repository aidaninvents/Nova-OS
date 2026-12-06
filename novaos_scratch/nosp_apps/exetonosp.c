#include "nosp_sdk.h"

static inline uint16_t rd16(const uint8_t *p) { uint16_t v; memcpy(&v, p, 2); return v; }
static inline uint32_t rd32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static inline uint64_t rd64(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }

static void h_toa(uint64_t v, char *buf, size_t max) {
    const char *hx = "0123456789abcdef";
    char tmp[20]; int n = 0;
    if (v == 0) tmp[n++] = '0';
    else while (v > 0 && n < 16) { tmp[n++] = hx[v & 0xF]; v >>= 4; }
    size_t p = 0;
    if (p + 2 < max) { buf[p++] = '0'; buf[p++] = 'x'; }
    while (n > 0 && p + 1 < max) buf[p++] = tmp[--n];
    buf[p] = '\0';
}

static const char *SUP_APIS[] = {
    "ExitProcess", "GetStdHandle", "WriteFile", "WriteConsoleA", "GetTickCount",
    "GetLastError", "GetModuleHandleA", "GetCommandLineA", "GetProcessHeap",
    "HeapAlloc", "HeapFree", "VirtualAlloc", "MessageBoxA", "puts", "printf", "exit", NULL
};

static bool sup_api(const char *nm) {
    for (int i = 0; SUP_APIS[i]; i++) if (s_cmp(SUP_APIS[i], nm) == 0) return true;
    return false;
}

static uint32_t pe_r2o(const uint8_t *b, size_t len, uint32_t sec_off, int nsec, uint32_t rva) {
    for (int i = 0; i < nsec; i++) {
        uint32_t o = sec_off + (uint32_t)i * 40;
        if (o + 40 > len) break;
        uint32_t va = rd32(b + o + 12), vsz = rd32(b + o + 8);
        uint32_t rsz = rd32(b + o + 16), rptr = rd32(b + o + 20);
        uint32_t sp = (vsz > rsz) ? vsz : rsz;
        if (rva >= va && rva < va + sp) return rptr + (rva - va);
    }
    return 0;
}

static char *g_con = NULL;
static size_t g_con_sz = 0;
static char g_mb_t[64], g_mb_b[192];

static void __attribute__((ms_abi)) w32_exit(uint32_t c) { (void)c; }
static uint64_t __attribute__((ms_abi)) w32_stdh(uint32_t id) { (void)id; return 1; }
static int __attribute__((ms_abi)) w32_wfile(uint64_t h, const char *buf, uint32_t n, uint32_t *w, void *ov) {
    (void)h; (void)ov;
    if (g_con && buf && n > 0) {
        size_t cur = s_len(g_con);
        size_t cp = (cur + n < g_con_sz - 1) ? n : (g_con_sz - 1 - cur);
        memcpy(g_con + cur, buf, cp);
        g_con[cur + cp] = '\0';
    }
    if (w) *w = n;
    return 1;
}
static int __attribute__((ms_abi)) w32_wcon(uint64_t h, const char *b, uint32_t n, uint32_t *w, void *r) {
    return w32_wfile(h, b, n, w, r);
}
static int __attribute__((ms_abi)) w32_msgbox(void *hw, const char *txt, const char *cap, uint32_t typ) {
    (void)hw; (void)typ;
    if (cap) s_copy(g_mb_t, cap, sizeof(g_mb_t));
    if (txt) s_copy(g_mb_b, txt, sizeof(g_mb_b));
    return 1;
}
static uint32_t __attribute__((ms_abi)) w32_tick(void) { return (uint32_t)g_api->timer_ms_fn(); }
static uint32_t __attribute__((ms_abi)) w32_lerr(void) { return 0; }
static void *__attribute__((ms_abi)) w32_heap(void) { return (void *)1; }
static void *__attribute__((ms_abi)) w32_halloc(void *h, uint32_t f, size_t sz) {
    (void)h; (void)f; void *p = g_api->malloc_fn(sz); if (p) m_set(p, 0, sz); return p;
}
static void *__attribute__((ms_abi)) w32_valloc(void *a, size_t sz, uint32_t f, uint32_t p) {
    (void)a; (void)p; return w32_halloc(NULL, f, sz);
}
static int __attribute__((ms_abi)) w32_hfree(void *h, uint32_t f, void *p) {
    (void)h; (void)f; g_api->free_fn(p); return 1;
}

static void *resolve_api(const char *nm) {
    if (s_cmp(nm, "ExitProcess") == 0 || s_cmp(nm, "exit") == 0) return (void *)w32_exit;
    if (s_cmp(nm, "GetStdHandle") == 0) return (void *)w32_stdh;
    if (s_cmp(nm, "WriteFile") == 0) return (void *)w32_wfile;
    if (s_cmp(nm, "WriteConsoleA") == 0) return (void *)w32_wcon;
    if (s_cmp(nm, "MessageBoxA") == 0) return (void *)w32_msgbox;
    if (s_cmp(nm, "GetTickCount") == 0) return (void *)w32_tick;
    if (s_cmp(nm, "GetLastError") == 0) return (void *)w32_lerr;
    if (s_cmp(nm, "GetProcessHeap") == 0 || s_cmp(nm, "GetModuleHandleA") == 0) return (void *)w32_heap;
    if (s_cmp(nm, "HeapAlloc") == 0) return (void *)w32_halloc;
    if (s_cmp(nm, "VirtualAlloc") == 0) return (void *)w32_valloc;
    if (s_cmp(nm, "HeapFree") == 0) return (void *)w32_hfree;
    return NULL;
}

typedef struct {
    char input[512];
    int  ilen;
    bool focus;
    char status[200];
    char details[1280];
} ExeApp;

static ExeApp *g_ea = NULL;

static void analyze_and_run(ExeApp *ea, const char *name, const uint8_t *buf, size_t len) {
    if (!buf || len < 0x100 || rd16(buf) != 0x5A4D) {
        s_copy(ea->status, "Invalid DOS/PE file (missing MZ).", sizeof(ea->status));
        s_copy(ea->details, "Downloaded file is not a Windows PE executable.", sizeof(ea->details));
        return;
    }
    uint32_t pe_off = rd32(buf + 0x3C);
    if (pe_off + 24 > len || rd32(buf + pe_off) != 0x00004550U) {
        s_copy(ea->status, "Missing PE NT header.", sizeof(ea->status));
        return;
    }
    uint16_t nsec = rd16(buf + pe_off + 6);
    uint16_t opt_sz = rd16(buf + pe_off + 20);
    uint32_t opt_off = pe_off + 24;
    uint32_t sec_off = opt_off + opt_sz;
    uint16_t magic = rd16(buf + opt_off);
    bool is64 = (magic == 0x20B);
    uint32_t ep_rva = rd32(buf + opt_off + 16);
    uint64_t ibase = is64 ? rd64(buf + opt_off + 24) : rd32(buf + opt_off + 28);
    uint32_t isz = rd32(buf + opt_off + 56);
    uint32_t hdr_sz = rd32(buf + opt_off + 60);
    uint32_t dd_off = is64 ? (opt_off + 112) : (opt_off + 96);
    uint32_t imp_rva = (dd_off + 16 <= len) ? rd32(buf + dd_off + 8) : 0;

    char dlls[16][48]; int ndll = 0;
    char unsup[12][64]; int nunsup = 0;
    bool runnable = is64;

    if (imp_rva) {
        uint32_t ioff = pe_r2o(buf, len, sec_off, nsec, imp_rva);
        while (ioff && ioff + 20 <= len) {
            uint32_t nrva = rd32(buf + ioff + 12);
            if (!nrva) break;
            uint32_t noff = pe_r2o(buf, len, sec_off, nsec, nrva);
            if (noff && noff < len && ndll < 16) s_copy(dlls[ndll++], (const char *)(buf + noff), 48);
            uint32_t ilt_rva = rd32(buf + ioff);
            if (!ilt_rva) ilt_rva = rd32(buf + ioff + 16);
            uint32_t ilt_off = pe_r2o(buf, len, sec_off, nsec, ilt_rva);
            while (ilt_off) {
                if (is64) {
                    if (ilt_off + 8 > len) break;
                    uint64_t tv = rd64(buf + ilt_off);
                    if (!tv) break;
                    if (!(tv & (1ULL << 63))) {
                        uint32_t hoff = pe_r2o(buf, len, sec_off, nsec, (uint32_t)(tv & 0x7FFFFFFFU));
                        if (hoff && hoff + 2 < len) {
                            const char *an = (const char *)(buf + hoff + 2);
                            if (!sup_api(an)) {
                                runnable = false;
                                if (nunsup < 12) s_copy(unsup[nunsup++], an, 64);
                            }
                        }
                    }
                    ilt_off += 8;
                } else {
                    if (ilt_off + 4 > len) break;
                    uint32_t tv = rd32(buf + ilt_off);
                    if (!tv) break;
                    if (!(tv & (1U << 31))) {
                        uint32_t hoff = pe_r2o(buf, len, sec_off, nsec, tv);
                        if (hoff && hoff + 2 < len) {
                            const char *an = (const char *)(buf + hoff + 2);
                            if (!sup_api(an)) {
                                runnable = false;
                                if (nunsup < 12) s_copy(unsup[nunsup++], an, 64);
                            }
                        }
                    }
                    ilt_off += 4;
                }
            }
            ioff += 20;
        }
    }

    /* Save wrapped .NOSP metadata container onto FAT32 C:\Packages */
    g_api->vfs_mkdir_fn("C:\\Packages");
    char pkgp[128], nbuf[32];
    s_copy(pkgp, "C:\\Packages\\", sizeof(pkgp)); s_cat(pkgp, name, sizeof(pkgp)); s_cat(pkgp, ".NOSP", sizeof(pkgp));
    char hdr_txt[512];
    s_copy(hdr_txt, "format=NOSP-PE\nname=", sizeof(hdr_txt)); s_cat(hdr_txt, name, sizeof(hdr_txt));
    s_cat(hdr_txt, "\narch=", sizeof(hdr_txt)); s_cat(hdr_txt, is64 ? "PE32+" : "PE32", sizeof(hdr_txt));
    s_cat(hdr_txt, "\nentry=", sizeof(hdr_txt)); h_toa(ep_rva, nbuf, sizeof(nbuf)); s_cat(hdr_txt, nbuf, sizeof(hdr_txt));
    s_cat(hdr_txt, "\n", sizeof(hdr_txt));
    g_api->vfs_write_fn(pkgp, hdr_txt, s_len(hdr_txt));

    if (runnable && is64 && isz > 0 && isz <= 4 * 1024 * 1024) {
        uint8_t *raw_m = (uint8_t *)g_api->malloc_fn(isz + 4096);
        m_set(raw_m, 0, isz + 4096);
        uint8_t *img = (uint8_t *)(((uintptr_t)raw_m + 4095) & ~(uintptr_t)4095);
        memcpy(img, buf, hdr_sz < len ? hdr_sz : len);
        for (int i = 0; i < nsec; i++) {
            uint32_t o = sec_off + (uint32_t)i * 40;
            uint32_t va = rd32(buf + o + 12), rsz = rd32(buf + o + 16), rptr = rd32(buf + o + 20);
            if (va + rsz <= isz && rptr + rsz <= len) memcpy(img + va, buf + rptr, rsz);
        }
        uint32_t rel_rva = rd32(buf + dd_off + 5 * 8), rel_sz = rd32(buf + dd_off + 5 * 8 + 4);
        int64_t delta = (int64_t)(uintptr_t)img - (int64_t)ibase;
        if (rel_rva && rel_sz && delta != 0) {
            uint32_t p = rel_rva;
            while (p < rel_rva + rel_sz && p + 8 <= isz) {
                uint32_t br = rd32(img + p), bs = rd32(img + p + 4);
                if (bs < 8) break;
                int cnt = (int)(bs - 8) / 2;
                for (int k = 0; k < cnt; k++) {
                    uint16_t e = rd16(img + p + 8 + k * 2);
                    if ((e >> 12) == 10) {
                        uint64_t *pt = (uint64_t *)(img + br + (e & 0xFFF));
                        *pt = (uint64_t)((int64_t)*pt + delta);
                    }
                }
                p += bs;
            }
        }
        if (imp_rva) {
            uint32_t p = imp_rva;
            while (p + 20 <= isz && rd32(img + p + 12)) {
                uint32_t ilt_r = rd32(img + p), iat_r = rd32(img + p + 16);
                if (!ilt_r) ilt_r = iat_r;
                uint32_t k = 0;
                while (ilt_r + k * 8 + 8 <= isz) {
                    uint64_t tv = rd64(img + ilt_r + k * 8);
                    if (!tv) break;
                    const char *nm = (const char *)(img + (tv & 0x7FFFFFFFU) + 2);
                    void *fn = resolve_api(nm);
                    if (fn) {
                        uint64_t *sl = (uint64_t *)(img + iat_r + k * 8);
                        *sl = (uint64_t)(uintptr_t)fn;
                    }
                    k++;
                }
                p += 20;
            }
        }
        char con_buf[512]; con_buf[0] = '\0';
        g_mb_t[0] = '\0'; g_mb_b[0] = '\0';
        g_con = con_buf; g_con_sz = sizeof(con_buf);
        typedef void (__attribute__((ms_abi)) *PeEp)(void);
        PeEp ep = (PeEp)(uintptr_t)(img + ep_rva);
        ep();
        g_api->free_fn(raw_m);

        s_copy(ea->status, "Wrapped ", sizeof(ea->status));
        s_cat(ea->status, name, sizeof(ea->status));
        s_cat(ea->status, ".NOSP & executed PE32+ natively on bare metal!", sizeof(ea->status));

        s_copy(ea->details, "Format: PE32+ (x86_64) | Entry: ", sizeof(ea->details));
        h_toa(ep_rva, nbuf, sizeof(nbuf)); s_cat(ea->details, nbuf, sizeof(ea->details));
        s_cat(ea->details, "\nSaved: ", sizeof(ea->details)); s_cat(ea->details, pkgp, sizeof(ea->details));
        s_cat(ea->details, "\nConsole Output:\n", sizeof(ea->details));
        s_cat(ea->details, con_buf[0] ? con_buf : "(none)", sizeof(ea->details));
        if (g_mb_b[0]) {
            s_cat(ea->details, "\nMessageBoxA [", sizeof(ea->details)); s_cat(ea->details, g_mb_t, sizeof(ea->details));
            s_cat(ea->details, "]: ", sizeof(ea->details)); s_cat(ea->details, g_mb_b, sizeof(ea->details));
        }
        return;
    }

    s_copy(ea->status, "Downloaded & wrapped ", sizeof(ea->status));
    s_cat(ea->status, name, sizeof(ea->status));
    s_cat(ea->status, ".NOSP (", sizeof(ea->status));
    i_toa((int64_t)len, nbuf, sizeof(nbuf)); s_cat(ea->status, nbuf, sizeof(ea->status));
    s_cat(ea->status, " B) - blocked by missing Windows APIs", sizeof(ea->status));

    s_copy(ea->details, is64 ? "PE32+ (x64)" : "PE32 (x86 32-bit)", sizeof(ea->details));
    s_cat(ea->details, " | Sections: ", sizeof(ea->details)); i_toa(nsec, nbuf, sizeof(nbuf)); s_cat(ea->details, nbuf, sizeof(ea->details));
    s_cat(ea->details, " | Entry: ", sizeof(ea->details)); h_toa(ep_rva, nbuf, sizeof(nbuf)); s_cat(ea->details, nbuf, sizeof(ea->details));
    s_cat(ea->details, "\nImported DLLs: ", sizeof(ea->details));
    for (int i = 0; i < ndll; i++) {
        if (i > 0) s_cat(ea->details, ", ", sizeof(ea->details));
        s_cat(ea->details, dlls[i], sizeof(ea->details));
    }
    s_cat(ea->details, "\nUnsupported Win32 / Hyperion APIs:\n", sizeof(ea->details));
    for (int i = 0; i < nunsup; i++) {
        s_cat(ea->details, "  - ", sizeof(ea->details)); s_cat(ea->details, unsup[i], sizeof(ea->details));
        s_cat(ea->details, "\n", sizeof(ea->details));
    }
    s_cat(ea->details, "(Requires Windows NT / Direct3D11 / Roblox Hyperion anti-cheat.)", sizeof(ea->details));
}

static void run_target(ExeApp *ea) {
    const char *in = ea->input;
    if (!in[0]) return;
    if (memcmp(in, "http://", 7) == 0 || memcmp(in, "https://", 8) == 0) {
        s_copy(ea->status, "Downloading .exe from server...", sizeof(ea->status));
        uint8_t *dat = NULL; size_t len = 0; int st = 0; char err[96] = {0};
        if (!g_api->http_get_fn(in, &dat, &len, &st, err, sizeof(err))) {
            s_copy(ea->status, "Download failed: ", sizeof(ea->status));
            s_cat(ea->status, err, sizeof(ea->status));
            return;
        }
        const char *bn = in;
        for (const char *p = in; *p; p++) if (*p == '/' && p[1]) bn = p + 1;
        g_api->vfs_mkdir_fn("C:\\Downloads");
        char dp[160]; s_copy(dp, "C:\\Downloads\\", sizeof(dp)); s_cat(dp, bn, sizeof(dp));
        g_api->vfs_write_fn(dp, dat, len);
        analyze_and_run(ea, bn, dat, len);
        g_api->free_fn(dat);
    } else {
        uint8_t *dat = NULL; size_t len = 0;
        if (!g_api->vfs_read_fn(in, &dat, &len)) {
            s_copy(ea->status, "File not found on C:\\", sizeof(ea->status));
            return;
        }
        const char *bn = in;
        for (const char *p = in; *p; p++) if (*p == '\\' && p[1]) bn = p + 1;
        analyze_and_run(ea, bn, dat, len);
        g_api->free_fn(dat);
    }
}

static void exe_render(void *win, int bx, int by, int bw, int bh) {
    (void)win;
    ExeApp *ea = g_ea; if (!ea) return;
    bool dk = g_api->is_dark_fn();
    uint32_t fg = dk ? C_TXT_DK : C_TXT_LT;
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);

    g_api->draw_text_fn(F22_BLD, bx + 18, by + 12, fg, "EXE to NOSP (.NOSP PE Loader)");
    g_api->draw_text_fn(F12_REG, bx + 18, by + 44, dk ? C_MUTED_DK : C_MUTED_LT,
                        "Enter HTTP/HTTPS .exe URL or C:\\Downloads\\app.exe:");
    g_api->fill_rrect_fn(bx + 18, by + 66, bw - 190, 34, 6, dk ? 0xFF1E293BU : 0xFFFFFFFFU);
    g_api->clip_push_fn(bx + 24, by + 68, bw - 204, 30);
    g_api->draw_text_fn(F14_REG, bx + 26, by + 74, fg, ea->input);
    g_api->clip_pop_fn();
    g_api->draw_button_fn(bx + bw - 162, by + 66, 144, 34, "Fetch & Run EXE", 1, mx, my);

    g_api->draw_button_fn(bx + 18, by + 110, 210, 30, "Test Official Roblox URL", 0, mx, my);
    g_api->draw_button_fn(bx + 238, by + 110, 210, 30, "Test Win32 Subset EXE", 0, mx, my);

    g_api->draw_text_fn(F14_BLD, bx + 18, by + 152, C_ACCENT, ea->status);
    g_api->fill_rrect_fn(bx + 18, by + 180, bw - 36, bh - 198, 10, dk ? 0xFF1E293BU : 0xFFF1F5F9U);
    int y = by + 194;
    const char *p = ea->details;
    while (*p && y < by + bh - 26) {
        char line[128]; int k = 0;
        while (*p && *p != '\n' && k < 86) line[k++] = *p++;
        line[k] = '\0';
        if (*p == '\n') p++;
        g_api->draw_text_fn(F12_REG, bx + 30, y, fg, line);
        y += 20;
    }
}

static void exe_event(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    ExeApp *ea = g_ea; if (!ea) return;
    if (ev->type == EV_KEY_DOWN) {
        if (ev->ch == '\n' && ea->focus) run_target(ea);
        else if (ev->ch == '\b' && ea->focus) { if (ea->ilen > 0) ea->input[--ea->ilen] = '\0'; }
        else if (ea->focus && ev->ctrl && (ev->ch == 'a' || ev->ch == 'A' || ev->scancode == 0x1E)) {
            ea->ilen = 0; ea->input[0] = '\0';
        } else if (ea->focus && ev->ch >= 0x20 && ev->ch < 0x7F && ea->ilen < 500) {
            ea->input[ea->ilen++] = ev->ch;
            ea->input[ea->ilen] = '\0';
        }
        return;
    }
    if (ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;
    ea->focus = pt_in(ev->mx, ev->my, bx + 18, by + 66, bw - 190, 34);
    if (pt_in(ev->mx, ev->my, bx + bw - 162, by + 66, 144, 34)) run_target(ea);
    else if (pt_in(ev->mx, ev->my, bx + 18, by + 110, 210, 30)) {
        s_copy(ea->input, "https://setup.rbxcdn.com/RobloxPlayerLauncher.exe", sizeof(ea->input));
        ea->ilen = (int)s_len(ea->input);
        run_target(ea);
    } else if (pt_in(ev->mx, ev->my, bx + 238, by + 110, 210, 30)) {
        s_copy(ea->input, "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo-27500/win32_hello.exe", sizeof(ea->input));
        ea->ilen = (int)s_len(ea->input);
        run_target(ea);
    }
}

static void exe_close(void *win) {
    (void)win;
    if (g_ea) { g_api->free_fn(g_ea); g_ea = NULL; }
}

void app_main(const NovaAppApi *api, const char *arg) {
    g_api = api;
    g_ea = (ExeApp *)api->malloc_fn(sizeof(ExeApp));
    m_set(g_ea, 0, sizeof(ExeApp));
    if (arg && *arg) s_copy(g_ea->input, arg, sizeof(g_ea->input));
    else s_copy(g_ea->input, "https://setup.rbxcdn.com/RobloxPlayerLauncher.exe", sizeof(g_ea->input));
    g_ea->ilen = (int)s_len(g_ea->input);
    s_copy(g_ea->status, "Ready to download, inspect PE headers, wrap .NOSP, and run PE32+ EXEs.", sizeof(g_ea->status));
    api->win_create_fn("exetonosp", "EXE to NOSP (.NOSP)", 740, 480, g_ea, exe_render, exe_event, exe_close);
}
