#include "nova_ui.h"
#include "nova_nosp.h"
#include "nova_fat32.h"
#include "nova_net.h"

/* ============================================================================
 * 1. NOTEPAD & BMP IMAGE VIEWER (Inspects PrtSc BMPs & FAT32 Text Files)
 * ============================================================================ */
typedef struct {
    char path[256];
    char *text;
    size_t len;
} NoteCtx;

static void note_render(NovaWin *w, int bx, int by, int bw, int bh) {
    NoteCtx *nc = (NoteCtx *)w->user_data;
    bool dark = (strcmp(g_state.theme, "dark") == 0);
    uint32_t fg = dark ? 0xFFF1F5F9U : 0xFF0F172AU;
    gfx_draw_text(FONT_14_BLD, bx + 14, by + 10, 0xFF0078D4U, nc->path);
    gfx_fill_rect(bx + 10, by + 34, bw - 20, 1, 0xFFCBD5E1U);

    int y = by + 44;
    const char *p = nc->text ? nc->text : "";
    while (*p && y < by + bh - 20) {
        char line[128]; int k = 0;
        while (*p && *p != '\n' && k < 120) {
            if (*p != '\r') line[k++] = *p;
            p++;
        }
        line[k] = '\0';
        if (*p == '\n') p++;
        gfx_draw_text(FONT_14_REG, bx + 14, y, fg, line);
        y += 22;
    }
}
static void note_close(NovaWin *w) {
    NoteCtx *nc = (NoteCtx *)w->user_data;
    if (nc) { free(nc->text); free(nc); }
    w->user_data = NULL;
}

void app_open_notepad(const char *file_path) {
    NoteCtx *nc = calloc(1, sizeof(*nc));
    snprintf(nc->path, sizeof(nc->path), "%s", file_path ? file_path : "C:\\Documents\\Welcome.txt");
    uint8_t *raw = NULL; size_t sz = 0;
    if (vfs_read_file(nc->path, &raw, &sz)) { nc->text = (char *)raw; nc->len = sz; }
    else nc->text = strdup("(Empty or unreadable file)");
    ui_create_window("notepad", "Notepad", 620, 440, nc, note_render, NULL, note_close);
}

typedef struct {
    char path[256];
    NovaImg img;
} ImgViewCtx;

static void imgview_render(NovaWin *w, int bx, int by, int bw, int bh) {
    ImgViewCtx *iv = (ImgViewCtx *)w->user_data;
    gfx_draw_text(FONT_12_REG, bx + 12, by + 8, 0xFF64748BU, iv->path);
    if (iv->img.argb) {
        int dw = bw - 24, dh = bh - 40;
        if (dw > 16 && dh > 16) {
            uint32_t *sc = img_scale_bilinear(iv->img.argb, iv->img.w, iv->img.h, dw, dh);
            if (sc) {
                NovaImg tmp = {dw, dh, sc};
                gfx_draw_img(&tmp, bx + 12, by + 28);
                free(sc);
            }
        }
    }
}
static void imgview_close(NovaWin *w) {
    ImgViewCtx *iv = (ImgViewCtx *)w->user_data;
    if (iv) { free(iv->img.argb); free(iv); }
    w->user_data = NULL;
}

void app_open_imageviewer(const char *bmp_path) {
    uint8_t *raw = NULL; size_t sz = 0;
    if (!vfs_read_file(bmp_path, &raw, &sz) || sz < 54 || raw[0] != 'B' || raw[1] != 'M') {
        free(raw); return;
    }
    int32_t w = 0, h = 0; uint16_t bpp = 0; uint32_t off = 0;
    memcpy(&off, raw + 10, 4); memcpy(&w, raw + 18, 4); memcpy(&h, raw + 22, 4); memcpy(&bpp, raw + 28, 2);
    if (w <= 0 || h <= 0 || bpp != 24) { free(raw); return; }
    ImgViewCtx *iv = calloc(1, sizeof(*iv));
    snprintf(iv->path, sizeof(iv->path), "%s (%dx%d BMP)", bmp_path, w, h);
    iv->img.w = w; iv->img.h = h;
    iv->img.argb = malloc((size_t)w * (size_t)h * 4U);
    uint32_t row_pad = (((uint32_t)w * 3U) + 3U) & ~3U;
    for (int y = 0; y < h; y++) {
        const uint8_t *sr = raw + off + (size_t)(h - 1 - y) * row_pad;
        if (off + (size_t)(h - 1 - y) * row_pad + (size_t)w * 3U > sz) break;
        for (int x = 0; x < w; x++) {
            iv->img.argb[(size_t)y * w + x] = 0xFF000000U | ((uint32_t)sr[x*3+2] << 16) |
                                              ((uint32_t)sr[x*3+1] << 8) | sr[x*3+0];
        }
    }
    free(raw);
    ui_create_window("imageviewer", "Photos", 680, 480, iv, imgview_render, NULL, imgview_close);
}

/* ============================================================================
 * 2. NATIVE CHROME WEB BROWSER (Pure C HTML/HTTP/HTTPS over e1000+BearSSL)
 * ============================================================================ */
typedef struct {
    UiInput url_in;
    char    title[96];
    char    status[96];
    char   *text;
} BrowserCtx;

static void html_to_readable(const char *html, char *out, size_t osz, char *title_out, size_t tsz) {
    const char *ts = strstr(html, "<title>");
    const char *te = ts ? strstr(ts + 7, "</title>") : NULL;
    if (ts && te && (size_t)(te - (ts + 7)) < tsz) {
        size_t l = (size_t)(te - (ts + 7));
        memcpy(title_out, ts + 7, l); title_out[l] = '\0';
    }
    size_t op = 0;
    bool in_tag = false, skip_blk = false;
    for (const char *p = html; *p && op + 2 < osz; p++) {
        if (strncasecmp(p, "<script", 7) == 0 || strncasecmp(p, "<style", 6) == 0) { skip_blk = true; continue; }
        if (strncasecmp(p, "</script>", 9) == 0 || strncasecmp(p, "</style>", 8) == 0) { skip_blk = false; p += 8; continue; }
        if (skip_blk) continue;
        if (*p == '<') {
            if (strncasecmp(p, "<br", 3) == 0 || strncasecmp(p, "<p", 2) == 0 ||
                strncasecmp(p, "<h", 2) == 0 || strncasecmp(p, "<li", 3) == 0 || strncasecmp(p, "<tr", 3) == 0) {
                if (op > 0 && out[op - 1] != '\n') out[op++] = '\n';
            }
            in_tag = true; continue;
        }
        if (*p == '>') { in_tag = false; continue; }
        if (in_tag) continue;
        if (*p == '\r' || *p == '\n' || *p == '\t') {
            if (op > 0 && out[op - 1] != ' ' && out[op - 1] != '\n') out[op++] = ' ';
        } else {
            out[op++] = *p;
        }
    }
    out[op] = '\0';
}

static void browser_go(BrowserCtx *bc, const char *url) {
    char full[512];
    bool has_dot = strchr(url, '.') != NULL, has_sp = strchr(url, ' ') != NULL;
    if (strncmp(url, "http://", 7) != 0 && strncmp(url, "https://", 8) != 0) {
        if (!has_dot || has_sp) snprintf(full, sizeof(full), "https://lite.duckduckgo.com/lite/?q=%s", url);
        else snprintf(full, sizeof(full), "https://%s", url);
    } else {
        snprintf(full, sizeof(full), "%s", url);
    }
    ui_input_set(&bc->url_in, full);
    snprintf(bc->status, sizeof(bc->status), "Loading...");
    uint8_t *dat = NULL; size_t len = 0; int st = 0; char err[128] = {0};
    if (!net_http_get(full, &dat, &len, &st, NULL, NULL, err, sizeof(err))) {
        free(bc->text);
        bc->text = malloc(512);
        snprintf(bc->text, 512, "Failed to load %s\nError: %s", full, err);
        snprintf(bc->status, sizeof(bc->status), "Error");
        return;
    }
    free(bc->text);
    bc->text = malloc(65536);
    snprintf(bc->title, sizeof(bc->title), "Nova Chrome");
    html_to_readable((const char *)dat, bc->text, 65536, bc->title, sizeof(bc->title));
    free(dat);
    snprintf(bc->status, sizeof(bc->status), "HTTP %d (%u B)", st, (unsigned)len);
}

static void browser_render(NovaWin *w, int bx, int by, int bw, int bh) {
    BrowserCtx *bc = (BrowserCtx *)w->user_data;
    bool dark = (strcmp(g_state.theme, "dark") == 0);
    uint32_t fg = dark ? 0xFFF1F5F9U : 0xFF0F172AU;
    int mx = 0, my = 0, mb = 0; input_get_mouse(&mx, &my, &mb);

    gfx_fill_rect(bx, by, bw, 44, dark ? 0xFF111D33U : 0xFFF1F5F9U);
    ui_draw_input(&bc->url_in, bx + 10, by + 6, bw - 260, 32, dark);
    ui_draw_button(bx + bw - 242, by + 6, 54, 32, "Go", true, dark, mx, my);
    ui_draw_button(bx + bw - 180, by + 6, 62, 32, "Wiki", false, dark, mx, my);
    gfx_draw_text(FONT_12_REG, bx + bw - 110, by + 13, 0xFF64748BU, bc->status);

    int y = by + 56;
    const char *p = bc->text ? bc->text : "";
    while (*p && y < by + bh - 20) {
        char line[128]; int k = 0;
        while (*p && *p != '\n' && k < 92) line[k++] = *p++;
        line[k] = '\0';
        if (*p == '\n') p++;
        gfx_draw_text(FONT_14_REG, bx + 16, y, fg, line);
        y += 20;
    }
}

static void browser_event(NovaWin *w, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)bh;
    BrowserCtx *bc = (BrowserCtx *)w->user_data;
    if (ev->type == EV_KEY_DOWN) {
        if (ev->ch == '\n' && bc->url_in.focused) browser_go(bc, bc->url_in.buf);
        else ui_input_handle_key(&bc->url_in, ev);
        return;
    }
    if (ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;
    bc->url_in.focused = pt_in_rect(ev->mx, ev->my, bx + 10, by + 6, bw - 260, 32);
    if (pt_in_rect(ev->mx, ev->my, bx + bw - 242, by + 6, 54, 32)) browser_go(bc, bc->url_in.buf);
    else if (pt_in_rect(ev->mx, ev->my, bx + bw - 180, by + 6, 62, 32)) browser_go(bc, "https://example.com/");
}

static void browser_close(NovaWin *w) {
    BrowserCtx *bc = (BrowserCtx *)w->user_data;
    if (bc) { free(bc->text); free(bc); }
    w->user_data = NULL;
}

void app_open_browser(const char *start_url) {
    BrowserCtx *bc = calloc(1, sizeof(*bc));
    browser_go(bc, (start_url && *start_url) ? start_url : "https://example.com/");
    ui_create_window("chrome", "Nova Chrome", 780, 520, bc, browser_render, browser_event, browser_close);
}

/* ============================================================================
 * 3. EXE TO NOSP (Download Real .EXE -> PE32/PE32+ Inspector + Subset Runner)
 * ============================================================================ */
typedef struct {
    UiInput path_or_url;
    char    status[220];
    char    details[1024];
} ExeCtx;

static void exe_process_buffer(ExeCtx *ec, const char *name, const uint8_t *buf, size_t len) {
    PeInspectInfo info;
    pe_inspect_buffer(buf, len, &info);
    if (!info.valid_pe) {
        snprintf(ec->status, sizeof(ec->status), "Invalid PE executable: %s", info.summary);
        snprintf(ec->details, sizeof(ec->details), "%s", info.summary);
        return;
    }

    /* Save wrapped .NOSP metadata container onto FAT32 C:\Packages */
    vfs_mkdir_p("C:\\Packages");
    char nosp_p[128]; snprintf(nosp_p, sizeof(nosp_p), "C:\\Packages\\%s.NOSP", name);
    char wrap[512];
    int wl = snprintf(wrap, sizeof(wrap), "format=NOSP-PE\nname=%s\nentry=0x%x\nsummary=%s\n",
                      name, info.entry_rva, info.summary);
    vfs_write_file(nosp_p, wrap, (size_t)wl);

    if (info.can_run_native_win32 && info.is_64bit) {
        char con[512] = {0}, mbt[64] = {0}, mbb[192] = {0};
        if (pe_execute_subset(buf, len, con, sizeof(con), mbt, mbb)) {
            snprintf(ec->status, sizeof(ec->status), "Wrapped %s.NOSP & executed PE32+ on bare metal!", name);
            snprintf(ec->details, sizeof(ec->details), "%s\nOutput:\n%s\nMessageBox [%s]: %s",
                     info.summary, con[0] ? con : "(no stdout)", mbt, mbb);
            return;
        }
    }

    snprintf(ec->status, sizeof(ec->status), "Downloaded & wrapped %s.NOSP (%u B) — cannot execute on bare metal:", name, (unsigned)len);
    int pos = snprintf(ec->details, sizeof(ec->details), "%s\nImported DLLs (%d): ", info.summary, info.dll_count);
    for (int i = 0; i < info.dll_count && pos < 700; i++) {
        pos += snprintf(ec->details + pos, (size_t)(1024 - pos), "%s%s", i ? ", " : "", info.dlls[i]);
    }
    pos += snprintf(ec->details + pos, (size_t)(1024 - pos), "\nUnsupported Win32 / Anti-Cheat APIs (%d):\n", info.unsupported_count);
    for (int i = 0; i < info.unsupported_count && pos < 950; i++) {
        pos += snprintf(ec->details + pos, (size_t)(1024 - pos), "  - %s\n", info.unsupported_apis[i]);
    }
    snprintf(ec->details + pos, (size_t)(1024 - pos),
             "(Full Windows NT/D3D11 + Roblox Hyperion anti-cheat cannot run without Windows.)");
}

static void exe_run_input(ExeCtx *ec) {
    const char *in = ec->path_or_url.buf;
    if (!in || !*in) return;
    if (strncmp(in, "http://", 7) == 0 || strncmp(in, "https://", 8) == 0) {
        snprintf(ec->status, sizeof(ec->status), "Downloading %s...", in);
        uint8_t *dat = NULL; size_t len = 0; int st = 0; char err[128] = {0};
        if (!net_http_get(in, &dat, &len, &st, NULL, NULL, err, sizeof(err))) {
            snprintf(ec->status, sizeof(ec->status), "Download failed: %s", err);
            return;
        }
        const char *bn = strrchr(in, '/');
        bn = (bn && bn[1]) ? bn + 1 : "app.exe";
        vfs_mkdir_p("C:\\Downloads");
        char dpath[160]; snprintf(dpath, sizeof(dpath), "C:\\Downloads\\%s", bn);
        vfs_write_file(dpath, dat, len);
        exe_process_buffer(ec, bn, dat, len);
        free(dat);
    } else {
        uint8_t *dat = NULL; size_t len = 0;
        if (!vfs_read_file(in, &dat, &len)) {
            snprintf(ec->status, sizeof(ec->status), "File not found on FAT32: %s", in);
            return;
        }
        const char *bn = strrchr(in, '\\');
        bn = (bn && bn[1]) ? bn + 1 : in;
        exe_process_buffer(ec, bn, dat, len);
        free(dat);
    }
}

static void exe_render(NovaWin *w, int bx, int by, int bw, int bh) {
    (void)bh;
    ExeCtx *ec = (ExeCtx *)w->user_data;
    bool dark = (strcmp(g_state.theme, "dark") == 0);
    uint32_t fg = dark ? 0xFFF1F5F9U : 0xFF0F172AU;
    int mx = 0, my = 0, mb = 0; input_get_mouse(&mx, &my, &mb);

    gfx_draw_text(FONT_22_BLD, bx + 18, by + 12, fg, "EXE to NOSP (PE32/PE32+ Loader)");
    gfx_draw_text(FONT_12_REG, bx + 18, by + 44, 0xFF64748BU, "Enter C:\\Downloads\\app.exe or HTTP/HTTPS .exe URL (e.g. Roblox / Win32 test):");
    ui_draw_input(&ec->path_or_url, bx + 18, by + 66, bw - 190, 34, dark);
    ui_draw_button(bx + bw - 162, by + 66, 144, 34, "Fetch & Run EXE", true, dark, mx, my);

    ui_draw_button(bx + 18, by + 110, 210, 30, "Test Official Roblox URL", false, dark, mx, my);
    ui_draw_button(bx + 238, by + 110, 210, 30, "Test Win32 Subset EXE", false, dark, mx, my);

    gfx_draw_text(FONT_14_BLD, bx + 18, by + 154, 0xFF0078D4U, ec->status);
    gfx_fill_round_rect(bx + 18, by + 182, bw - 36, bh - 200, 10, dark ? 0xFF1E293BU : 0xFFF1F5F9U);
    int y = by + 194;
    const char *p = ec->details;
    while (*p && y < by + bh - 28) {
        char line[128]; int k = 0;
        while (*p && *p != '\n' && k < 86) line[k++] = *p++;
        line[k] = '\0';
        if (*p == '\n') p++;
        gfx_draw_text(FONT_12_REG, bx + 30, y, fg, line);
        y += 20;
    }
}

static void exe_event(NovaWin *w, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)bh;
    ExeCtx *ec = (ExeCtx *)w->user_data;
    if (ev->type == EV_KEY_DOWN) {
        if (ev->ch == '\n' && ec->path_or_url.focused) exe_run_input(ec);
        else ui_input_handle_key(&ec->path_or_url, ev);
        return;
    }
    if (ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;
    ec->path_or_url.focused = pt_in_rect(ev->mx, ev->my, bx + 18, by + 66, bw - 190, 34);
    if (pt_in_rect(ev->mx, ev->my, bx + bw - 162, by + 66, 144, 34)) {
        exe_run_input(ec);
    } else if (pt_in_rect(ev->mx, ev->my, bx + 18, by + 110, 210, 30)) {
        ui_input_set(&ec->path_or_url, "https://setup.rbxcdn.com/RobloxPlayerLauncher.exe");
        exe_run_input(ec);
    } else if (pt_in_rect(ev->mx, ev->my, bx + 238, by + 110, 210, 30)) {
        ui_input_set(&ec->path_or_url, "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo-27500/win32_hello.exe");
        exe_run_input(ec);
    }
}

static void free_exe_ud(NovaWin *w) { free(w->user_data); w->user_data = NULL; }

static void exe_on_drop(NovaWin *w, const NovaDragFile *df, int mx, int my) {
    (void)mx; (void)my;
    if (!df || !w || !w->user_data) return;
    ExeCtx *ec = (ExeCtx *)w->user_data;
    if (df->source_kind == 0) {
        ui_input_set(&ec->path_or_url, df->full_path);
        exe_run_input(ec);
    }
}

void app_open_exetonosp(const char *arg_path) {
    ExeCtx *ec = calloc(1, sizeof(*ec));
    if (arg_path && *arg_path) ui_input_set(&ec->path_or_url, arg_path);
    else ui_input_set(&ec->path_or_url, "https://setup.rbxcdn.com/RobloxPlayerLauncher.exe");
    snprintf(ec->status, sizeof(ec->status), "Ready (drop any .EXE here or test Roblox / Win32)");
    NovaWin *w = ui_create_window("exetonosp", "EXE to NOSP", 740, 480, ec, exe_render, exe_event, free_exe_ud);
    ui_register_win_drop(w, exe_on_drop);
}
