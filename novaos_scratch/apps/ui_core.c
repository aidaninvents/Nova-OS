#include "nova_ui.h"
#include "nova_nosp.h"
#include "nova_fat32.h"
#include "nova_net.h"
#include "nova_media.h"
#include "nova_vbox.h"
#include "nova_wifi.h"

static NovaBootInfo *g_ui_bi = NULL;
static NovaWin g_wins[UI_MAX_WINS];
static int g_z_order[UI_MAX_WINS];
static int g_z_cnt = 0;

static bool g_start_open = false;
static bool g_notif_open = false;
static bool g_ctx_open = false;
static bool g_cal_open = false;
static bool g_locked = false;
static UiInput g_lock_pin_in = {0};
static char g_lock_err[64] = {0};
static int  g_snap_preview = 0; /* 0=none, 1=left, 2=right, 3=max */
static bool g_switcher_open = false;
static int  g_switcher_idx = 0;
static uint64_t g_switcher_until = 0;
static int  g_ctx_x = 0, g_ctx_y = 0;
static bool g_act_banner = true;
static uint64_t g_last_input_ms = 0;

void ui_lock_screen(void) {
    g_locked = true;
    g_start_open = false;
    g_notif_open = false;
    g_ctx_open = false;
    g_cal_open = false;
    g_lock_err[0] = '\0';
    memset(&g_lock_pin_in, 0, sizeof(g_lock_pin_in));
    g_lock_pin_in.password = true;
    g_lock_pin_in.focused = true;
    snprintf(g_lock_pin_in.placeholder, sizeof(g_lock_pin_in.placeholder), "Enter Passcode / PIN...");
}

static uint32_t active_accent(void) {
    if (g_state.accent_color) return g_state.accent_color;
    return state_preset_accent(g_state.theme_preset);
}

static void tray_layout(int sw, char *tstr, size_t tsz, const char **nstr_out,
                        int *ck_x, int *ck_w, int *net_x, int *kbl_x, int *bell_x) {
    NovaRtcTime rtc; state_local_time(&g_state, &rtc);
    state_format_time(&g_state, &rtc, true, tstr, tsz);
    int cw = gfx_measure_text(FONT_14_REG, tstr);
    if (cw < 48) cw = 48;
    const NovaNetState *ns = net_state();
    const char *nstr = ns->dhcp_ok ? (g_state.wifi_connected ? "WiFi OK" : "LAN OK") : (ns->nic_found ? "No IP" : "Offline");
    int nw = gfx_measure_text(FONT_12_REG, nstr);
    if (nstr_out) *nstr_out = nstr;
    *ck_w = cw + 12;
    *ck_x = sw - 10 - *ck_w;
    *net_x = *ck_x - 10 - nw;
    *kbl_x = *net_x - 50;
    *bell_x = *kbl_x - 42;
}

static UiInput g_start_search = {0};
static char     g_start_sel_id[32] = {0};
static char     g_start_sel_lbl[48] = {0};
static uint64_t g_start_last_click_ms = 0;
static char     g_start_last_id[32] = {0};
static bool     g_start_admin_menu = false;

static int      g_desk_sel = -1;
static int      g_desk_last_idx = -1;
static uint64_t g_desk_last_ms = 0;

/* Clipboard & UAC Elevation (2.00.2) */
static char     g_clip_text[512] = {0};
static struct {
    bool     active;
    char     name[96];
    char     path[320];
    int      mode;
    uint32_t sf_root;
    bool     is_dir;
} g_clip_file = {0};

static bool     g_uac_open = false;
static char     g_uac_app[64] = {0};
static char     g_uac_detail[192] = {0};
static UiUacFn  g_uac_cb = NULL;
static void    *g_uac_ud = NULL;

void ui_clipboard_set_text(const char *txt) {
    if (!txt) { g_clip_text[0] = '\0'; return; }
    snprintf(g_clip_text, sizeof(g_clip_text), "%s", txt);
    vfs_mkdir_p("C:\\SYSTEM");
    vfs_write_file("C:\\SYSTEM\\CLIPBOARD.TXT", g_clip_text, strlen(g_clip_text));
}
const char *ui_clipboard_get_text(void) { return g_clip_text; }

void ui_clipboard_set_file(const char *name, const char *full_path, int src_mode, uint32_t sf_root, bool is_dir) {
    g_clip_file.active = (name && name[0] && full_path && full_path[0]);
    if (!g_clip_file.active) return;
    snprintf(g_clip_file.name, sizeof(g_clip_file.name), "%s", name);
    snprintf(g_clip_file.path, sizeof(g_clip_file.path), "%s", full_path);
    g_clip_file.mode = src_mode;
    g_clip_file.sf_root = sf_root;
    g_clip_file.is_dir = is_dir;
    ui_clipboard_set_text(full_path);
}
bool ui_clipboard_has_file(void) { return g_clip_file.active; }
bool ui_clipboard_get_file(char *name_out, size_t nsz, char *path_out, size_t psz, int *mode_out, uint32_t *sf_out, bool *dir_out) {
    if (!g_clip_file.active) return false;
    if (name_out && nsz) snprintf(name_out, nsz, "%s", g_clip_file.name);
    if (path_out && psz) snprintf(path_out, psz, "%s", g_clip_file.path);
    if (mode_out) *mode_out = g_clip_file.mode;
    if (sf_out) *sf_out = g_clip_file.sf_root;
    if (dir_out) *dir_out = g_clip_file.is_dir;
    return true;
}
bool ui_is_system_path(const char *path) {
    if (!path || !path[0]) return false;
    static const char * const SYS_DIRS[5] = {
        "C:\\BOOT", "C:\\SYSTEM", "C:\\Drivers", "C:\\Apps", "C:\\Packages"
    };
    for (int i = 0; i < 5; i++) {
        size_t l = strlen(SYS_DIRS[i]);
        if (strncasecmp(path, SYS_DIRS[i], l) == 0 && (path[l] == '\0' || path[l] == '\\')) return true;
    }
    return false;
}
void ui_request_uac(const char *app_name, const char *detail, UiUacFn cb, void *ud) {
    g_uac_open = true;
    snprintf(g_uac_app, sizeof(g_uac_app), "%s", (app_name && app_name[0]) ? app_name : "Nova OS App");
    snprintf(g_uac_detail, sizeof(g_uac_detail), "%s", (detail && detail[0]) ? detail : "System folder modification");
    g_uac_cb = cb;
    g_uac_ud = ud;
}
static void uac_launch_admin_cb(bool allowed, void *ud) {
    const char *app_id = (const char *)ud;
    if (allowed && app_id && app_id[0]) ui_launch_app(app_id, "admin");
}

static char g_toast_title[64] = {0};
static char g_toast_msg[220] = {0};
static char g_toast_action[24] = {0};
static char g_toast_act_lbl[32] = {0};
static uint64_t g_toast_until = 0;

static NovaNotif g_notifs[UI_MAX_NOTIFS];
static int       g_notif_cnt = 0;

static bool g_net_refresh_tick = false;
static uint64_t g_last_notif_poll = 0;
static NovaDragFile g_drag_file = {0};

void ui_begin_file_drag(const char *name, const char *full_path, int source_kind, uint32_t sf_root, int mx, int my) {
    memset(&g_drag_file, 0, sizeof(g_drag_file));
    g_drag_file.active = true;
    snprintf(g_drag_file.name, sizeof(g_drag_file.name), "%s", name ? name : "file");
    snprintf(g_drag_file.full_path, sizeof(g_drag_file.full_path), "%s", full_path ? full_path : "");
    g_drag_file.source_kind = source_kind;
    g_drag_file.sf_root = sf_root;
    g_drag_file.sx = mx; g_drag_file.sy = my;
}

const NovaDragFile *ui_get_drag_file(void) { return g_drag_file.active ? &g_drag_file : NULL; }

void ui_register_win_drop(NovaWin *w, WinDropFn drop_fn) {
    if (w) w->on_drop = (void *)drop_fn;
}

static void jstr_extract(const char *obj, const char *end, const char *key, char *out, size_t osz) {
    out[0] = '\0';
    char pat[48]; snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(obj, pat);
    if (!p || p >= end) return;
    p = strchr(p + strlen(pat), ':');
    if (!p || p >= end) return;
    p = strchr(p, '"');
    if (!p || p >= end) return;
    p++;
    const char *q = strchr(p, '"');
    if (!q || q > end) return;
    size_t l = (size_t)(q - p);
    if (l >= osz) l = osz - 1;
    memcpy(out, p, l); out[l] = '\0';
}

static void draw_wrapped_text(NovaFontId fid, int x, int y, int max_w, int line_h, int max_lines, uint32_t col, const char *txt) {
    if (!txt || !*txt) return;
    const char *p = txt;
    for (int ln = 0; ln < max_lines && *p; ln++) {
        char line[160]; int k = 0; int last_sp = -1;
        while (p[k] && p[k] != '\n' && k < 150) {
            line[k] = p[k];
            line[k + 1] = '\0';
            if (p[k] == ' ') last_sp = k;
            if (gfx_measure_text(fid, line) > max_w && k > 4) {
                if (last_sp > 2) { k = last_sp; line[k] = '\0'; }
                break;
            }
            k++;
        }
        line[k] = '\0';
        gfx_draw_text(fid, x, y + ln * line_h, col, line);
        p += k;
        while (*p == ' ' || *p == '\n') p++;
    }
}

void ui_input_set(UiInput *in, const char *txt) {
    if (!in) return;
    snprintf(in->buf, sizeof(in->buf), "%s", txt ? txt : "");
    in->len = (int)strlen(in->buf);
}

void ui_input_handle_key(UiInput *in, const NovaEvent *ev) {
    if (!in || !in->focused || ev->type != EV_KEY_DOWN) return;
    if (ev->ch == '\b') {
        if (in->len > 0) in->buf[--in->len] = '\0';
        return;
    }
    if (ev->ctrl && (ev->ch == 'c' || ev->ch == 'C' || ev->scancode == 0x2E)) {
        ui_clipboard_set_text(in->buf);
        return;
    }
    if (ev->ctrl && (ev->ch == 'v' || ev->ch == 'V' || ev->scancode == 0x2F)) {
        const char *ct = ui_clipboard_get_text();
        for (int i = 0; ct && ct[i] && in->len < (int)sizeof(in->buf) - 2; i++) {
            if (ct[i] >= 0x20 && ct[i] < 0x7F) in->buf[in->len++] = ct[i];
        }
        in->buf[in->len] = '\0';
        return;
    }
    if (ev->ctrl && (ev->ch == 'a' || ev->ch == 'A' || ev->scancode == 0x1E)) {
        /* Select/clear shortcut for clean typing */
        in->len = 0; in->buf[0] = '\0';
        return;
    }
    if (ev->ch >= 0x20 && ev->ch < 0x7F && in->len < (int)sizeof(in->buf) - 2) {
        in->buf[in->len++] = ev->ch;
        in->buf[in->len] = '\0';
    }
}

static void draw_aero_gloss(int x, int y, int w, int h, int r_top) {
    if (!g_state.aero || w < 8 || h < 8) return;
    int rt = (r_top > 1) ? (r_top - 1) : 0;
    int half = h / 2;
    if (half > 2) gfx_fill_round_rect_ex(x + 1, y + 1, w - 2, half, rt, 0, 0x46FFFFFFU);
    if (w > 2 * r_top + 4) gfx_fill_rect_alpha(x + r_top + 1, y + 1, w - 2 * r_top - 2, 1, 0x96FFFFFFU);
    if (h > 10 && w > 8) gfx_fill_rect_alpha(x + 3, y + h - 2, w - 6, 1, 0x2EFFFFFFU);
}

static bool draw_custom_badge(const char *id, int x, int y, int sz) {
    struct BadgeDef { const char *id; uint32_t bg; const char *glyph; };
    static const struct BadgeDef defs[] = {
        {"musicplayer", 0xFFDB2777U, "M"},
        {"sudoku",      0xFF2563EBU, "9"},
        {"memory",      0xFF8B5CF6U, "MM"},
        {"pomodoro",    0xFFEA580CU, "25"},
        {"sysbench",    0xFF059669U, "NB"},
        {"piano",       0xFF0F172AU, "P"},
        {"mail",        0xFF0284C7U, "@"},
        {"youtubetv",   0xFFDC2626U, "TV"},
        {"weather",     0xFF0EA5E9U, "W"},
        {"news",        0xFF2563EBU, "N"},
        {"blocks",      0xFF7C3AEDU, "B"},
        {"pong",        0xFF16A34AU, "PG"},
        {"radio",       0xFF9333EAU, "FM"},
        {"unitsplus",   0xFF0891B2U, "U+"},
        {"stopwatch",   0xFFEA580CU, "SW"},
        {"docviewer",   0xFF475569U, "MD"},
        {"reversi",     0xFF15803DU, "RV"},
        {"calendar",    0xFF0284C7U, "31"},
        {"colorstudio", 0xFFEC4899U, "CS"},
        {"snake",       0xFF16A34AU, "S"},
        {"game2048",    0xFFD97706U, "2K"},
        {"tictactoe",   0xFF4F46E5U, "#"},
        {"converter",   0xFF0891B2U, "="},
        {"mines",       0xFF475569U, "*"},
    };
    for (int i = 0; i < (int)(sizeof(defs) / sizeof(defs[0])); i++) {
        if (strcmp(id, defs[i].id) == 0) {
            int rad = (sz >= 40) ? 14 : 7;
            gfx_fill_round_rect(x, y, sz, sz, rad, defs[i].bg);
            gfx_fill_round_rect_ex(x + 2, y + 2, sz - 4, sz / 2 - 2, rad - 2, 0, 0x38FFFFFFU);
            gfx_stroke_round_rect(x, y, sz, sz, rad, 0x80FFFFFFU);
            int fid = (sz >= 40) ? FONT_22_BLD : FONT_14_BLD;
            int gw = gfx_measure_text(fid, defs[i].glyph);
            int gy = y + (sz - ((sz >= 40) ? 22 : 14)) / 2;
            gfx_draw_text(fid, x + (sz - gw) / 2, gy, 0xFFFFFFFFU, defs[i].glyph);
            return true;
        }
    }
    return false;
}

static void ui_draw_app_icon(const char *app_id, int x, int y, int sz) {
    if (app_id && draw_custom_badge(app_id, x, y, sz)) return;
    const NovaImg *ic = (sz >= 40) ? gfx_icon_56(app_id) : gfx_icon_28(app_id);
    if (ic) gfx_draw_img(ic, x, y);
}

void ui_draw_input(const UiInput *in, int x, int y, int w, int h, bool dark) {
    uint32_t bg = g_state.aero ? (dark ? 0xC21E293BU : 0xD8FFFFFFU) : (dark ? 0xFF1E293BU : 0xFFFFFFFFU);
    int imx = 0, imy = 0, imb = 0; input_get_mouse(&imx, &imy, &imb);
    if (pt_in_rect(imx, imy, x, y, w, h)) gfx_set_cursor(CURSOR_IBEAM);
    uint32_t brd = in->focused ? 0xFF0078D4U : (g_state.aero ? 0x8CFFFFFFU : (dark ? 0xFF475569U : 0xFFCBD5E1U));
    gfx_fill_round_rect(x, y, w, h, 7, bg);
    if (g_state.aero) gfx_fill_rect_alpha(x + 6, y + 1, w - 12, 1, 0x60FFFFFFU);
    gfx_stroke_round_rect(x, y, w, h, 7, brd);

    gfx_clip_push(x + 8, y + 2, w - 16, h - 4);
    if (in->len == 0 && in->placeholder[0]) {
        gfx_draw_text(FONT_14_REG, x + 8, y + (h - 18) / 2, 0xFF94A3B8U, in->placeholder);
    } else {
        char disp[512];
        if (in->password) {
            int n = MIN(in->len, 64);
            for (int i = 0; i < n; i++) disp[i] = '*';
            disp[n] = '\0';
        } else {
            snprintf(disp, sizeof(disp), "%s", in->buf);
        }
        int tw = gfx_measure_text(FONT_14_REG, disp);
        int ox = x + 8;
        if (tw > w - 20) ox = x + 8 - (tw - (w - 20));
        gfx_draw_text(FONT_14_REG, ox, y + (h - 18) / 2, dark ? 0xFFF1F5F9U : 0xFF0F172AU, disp);
        if (in->focused && ((timer_ms() / 500) & 1) == 0) {
            gfx_fill_rect(ox + tw + 1, y + 6, 2, h - 12, 0xFF0078D4U);
        }
    }
    gfx_clip_pop();
}

bool ui_draw_button(int x, int y, int w, int h, const char *label, bool primary, bool dark, int mx, int my) {
    bool hov = pt_in_rect(mx, my, x, y, w, h);
    if (hov) gfx_set_cursor(CURSOR_HAND);
    uint32_t acc = active_accent();
    uint32_t bg, fg, brd;
    if (primary) {
        uint32_t a_lo = (acc & 0x00FFFFFFU) | (g_state.aero ? 0xD2000000U : 0xFF000000U);
        uint32_t r = MIN(255U, ((acc >> 16) & 0xFFU) + 28U);
        uint32_t g = MIN(255U, ((acc >> 8) & 0xFFU) + 28U);
        uint32_t b = MIN(255U, (acc & 0xFFU) + 28U);
        uint32_t a_hi = (g_state.aero ? 0xE6000000U : 0xFF000000U) | (r << 16) | (g << 8) | b;
        bg = hov ? a_hi : a_lo;
        fg = 0xFFFFFFFFU;
        brd = g_state.aero ? 0x9CE0F2FEU : acc;
    } else {
        bg = g_state.aero
            ? (hov ? (dark ? 0xCE3B4D6BU : 0xDCFFFFFFU) : (dark ? 0xB81E293BU : 0xBAF1F5F9U))
            : (hov ? (dark ? 0xFF334155U : 0xFFE2E8F0U) : (dark ? 0xFF1E293BU : 0xFFF1F5F9U));
        fg = dark ? 0xFFF1F5F9U : 0xFF0F172AU;
        brd = g_state.aero ? (dark ? 0x78CBD5E1U : 0xAAFFFFFFU) : (dark ? 0xFF475569U : 0xFFCBD5E1U);
    }
    gfx_fill_round_rect(x, y, w, h, 7, bg);
    draw_aero_gloss(x, y, w, h, 7);
    gfx_stroke_round_rect(x, y, w, h, 7, brd);
    if (label && *label) {
        int tw = gfx_measure_text(FONT_14_REG, label);
        gfx_clip_push(x + 4, y + 2, w - 8, h - 4);
        gfx_draw_text(FONT_14_REG, x + (w - tw) / 2, y + (h - 18) / 2, fg, label);
        gfx_clip_pop();
    }
    return hov;
}

void ui_show_toast(const char *title, const char *msg, uint32_t duration_ms) {
    snprintf(g_toast_title, sizeof(g_toast_title), "%s", title ? title : "Nova OS");
    snprintf(g_toast_msg, sizeof(g_toast_msg), "%s", msg ? msg : "");
    g_toast_action[0] = '\0';
    g_toast_act_lbl[0] = '\0';
    g_toast_until = timer_ms() + (duration_ms ? duration_ms : 4500);
}

static bool notif_is_seen(const char *id) {
    if (!id || !*id) return false;
    return strstr(g_state.seen_notifs, id) != NULL;
}

static void notif_mark_seen(const char *id) {
    if (!id || !*id || notif_is_seen(id)) return;
    size_t cl = strlen(g_state.seen_notifs);
    if (cl + strlen(id) + 2 < sizeof(g_state.seen_notifs)) {
        snprintf(g_state.seen_notifs + cl, sizeof(g_state.seen_notifs) - cl,
                 "%s%s", cl > 0 ? "," : "", id);
        state_save(&g_state);
    }
}

void ui_push_notification(const char *id, const char *title, const char *msg,
                          const char *action, const char *action_label, bool is_eol, bool popup_toast) {
    for (int i = 0; i < g_notif_cnt; i++) {
        if (id && *id && strcmp(g_notifs[i].id, id) == 0) return;
    }
    if (g_notif_cnt >= UI_MAX_NOTIFS) {
        memmove(&g_notifs[0], &g_notifs[1], sizeof(NovaNotif) * (UI_MAX_NOTIFS - 1));
        g_notif_cnt = UI_MAX_NOTIFS - 1;
    }
    NovaNotif *n = &g_notifs[g_notif_cnt++];
    memset(n, 0, sizeof(*n));
    snprintf(n->id, sizeof(n->id), "%s", id ? id : "local");
    snprintf(n->title, sizeof(n->title), "%s", title ? title : "Nova OS Notice");
    snprintf(n->msg, sizeof(n->msg), "%s", msg ? msg : "");
    snprintf(n->action, sizeof(n->action), "%s", action ? action : "");
    snprintf(n->action_label, sizeof(n->action_label), "%s", action_label ? action_label : "");
    n->is_eol = is_eol;
    n->read = false;
    n->ts_ms = timer_ms();

    if (popup_toast) {
        snprintf(g_toast_title, sizeof(g_toast_title), "%s", n->title);
        snprintf(g_toast_msg, sizeof(g_toast_msg), "%s", n->msg);
        snprintf(g_toast_action, sizeof(g_toast_action), "%s", n->action);
        snprintf(g_toast_act_lbl, sizeof(g_toast_act_lbl), "%s", n->action_label);
        g_toast_until = timer_ms() + (n->action_label[0] ? 12000 : 7500);
    }
}

int ui_unread_notif_count(void) {
    int c = 0;
    for (int i = 0; i < g_notif_cnt; i++) if (!g_notifs[i].read) c++;
    return c;
}

static void exec_notif_action(const char *action) {
    if (!action || !*action) return;
    if (strcmp(action, "update") == 0) ui_launch_app("settings", "update");
    else if (strcmp(action, "wifi") == 0) ui_launch_app("wifi", NULL);
    else if (strcmp(action, "appstore") == 0) ui_launch_app("appstore", NULL);
    else if (strcmp(action, "chrome") == 0) ui_launch_app("chrome", NULL);
}

static int push_eol_status_notif(bool show_toasts) {
    char eol_dt[16] = {0};
    int dleft = state_days_to_eol(g_state.build, NULL, eol_dt, sizeof(eol_dt));
    if (dleft <= 0) {
        ui_push_notification("eol-final-upd", "End of Support Reached",
            "Support ended for this build. Final security update has released and App Shop is closed (Terminal: open \"appshop.nosp\" - revive).",
            "update", "Update Now?", true, show_toasts);
        return 1;
    }
    if (dleft <= 7) {
        ui_push_notification("eol-local-check", "Nova OS Support Notice",
            "Your version of Nova OS is about to go out of support (<= 7 days left), which means u wont receive security updates.",
            "update", "Update Now?", true, show_toasts);
        return 1;
    }
    return 0;
}

static bool target_has_tok(const char *list, const char *tok) {
    if (!list || !*list || !tok || !*tok) return false;
    size_t tl = strlen(tok);
    const char *p = list;
    while (*p) {
        while (*p == ',' || *p == ' ') p++;
        if (!*p) break;
        const char *q = p;
        while (*q && *q != ',' && *q != ' ') q++;
        if ((size_t)(q - p) == tl && strncmp(p, tok, tl) == 0) return true;
        p = q;
    }
    return false;
}

void ui_poll_server_notifications(bool show_toasts) {
    g_last_notif_poll = timer_ms();
    const char *urls[2] = {
        "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo-27500/notifications.json",
        "http://10.0.2.2:8095/notifications.json"
    };
    uint8_t *dat = NULL; size_t len = 0; int st = 0; char err[96] = {0};
    for (int u = 0; u < 2; u++) {
        if (net_http_get(urls[u], &dat, &len, &st, NULL, NULL, err, sizeof(err)) && dat) break;
        free(dat); dat = NULL;
    }
    if (!dat) {
        push_eol_status_notif(show_toasts);
        return;
    }
    const char *cur = (const char *)dat;
    const char *arr = strstr(cur, "\"notifications\"");
    if (arr) cur = arr;
    int added = 0;
    bool eol_pushed = false;
    while (cur && *cur) {
        const char *ob = strchr(cur, '{');
        if (!ob) break;
        const char *cb = strchr(ob, '}');
        if (!cb) break;
        char id[48], target[64], type[24], title[64], msg[220], act[24], act_lbl[32], eol_dt[24];
        jstr_extract(ob, cb, "id", id, sizeof(id));
        jstr_extract(ob, cb, "target", target, sizeof(target));
        jstr_extract(ob, cb, "type", type, sizeof(type));
        jstr_extract(ob, cb, "title", title, sizeof(title));
        jstr_extract(ob, cb, "message", msg, sizeof(msg));
        jstr_extract(ob, cb, "action", act, sizeof(act));
        jstr_extract(ob, cb, "action_label", act_lbl, sizeof(act_lbl));
        jstr_extract(ob, cb, "eol_date", eol_dt, sizeof(eol_dt));
        if (id[0] && msg[0]) {
            bool is_eol = (strcmp(type, "eol_warning") == 0);
            bool match = (!target[0] || strcmp(target, "all") == 0 ||
                          target_has_tok(target, g_state.build) ||
                          (is_103_ui() && (target_has_tok(target, "1.03") || target_has_tok(target, "1.03x"))) ||
                          (!is_103_ui() && target_has_tok(target, "2.00")) ||
                          (g_state.beta_enrolled && target_has_tok(target, "beta")));
            if (is_eol) {
                int dleft = state_days_to_eol(g_state.build, eol_dt[0] ? eol_dt : NULL, NULL, 0);
                if (dleft > 7) match = false;
            }
            if (match) {
                bool unseen = is_eol || !notif_is_seen(id);
                ui_push_notification(id, title[0] ? title : "Nova OS Broadcast", msg, act, act_lbl, is_eol,
                                     show_toasts && unseen);
                if (is_eol) eol_pushed = true;
                if (!is_eol && unseen) notif_mark_seen(id);
                added++;
            }
        }
        cur = cb + 1;
    }
    if (!eol_pushed) added += push_eol_status_notif(show_toasts);
    free(dat);
    serial_printf("[NOTIF] Polled server feed (%d active notices)\n", added);
}

void ui_trigger_prtsc(void) {
    char saved[160] = {0};
    if (gfx_save_screenshot_bmp(saved, sizeof(saved))) {
        serial_printf("[PRTSC] Saved %s (Bare-Metal FAT32)\n", saved);
        ui_show_toast("Nova OS Print Screen (Bare-Metal)", saved, 4500);
    } else {
        serial_printf("[PRTSC] Framebuffer captured (no mounted FAT32)\n");
        ui_show_toast("Nova OS Print Screen", "Bare-metal framebuffer ready (mount FAT32 to save)", 3500);
    }
}

void ui_handle_global_event(const NovaEvent *ev) {
    if (ev->type == EV_PRTSC) {
        ui_trigger_prtsc();
    }
}

void ui_init(NovaBootInfo *bi) {
    g_ui_bi = bi;
    memset(g_wins, 0, sizeof(g_wins));
    g_z_cnt = 0;
    g_start_open = false;
    g_notif_open = false;
    g_ctx_open = false;
    g_cal_open = false;
    g_snap_preview = 0;
    g_switcher_open = false;
    g_act_banner = !g_state.activated;
    if (g_state.lock_on_boot && !is_minimal_dot1()) ui_lock_screen();
    snprintf(g_start_search.placeholder, sizeof(g_start_search.placeholder), "Search installed apps...");
}

void ui_focus_window(NovaWin *w) {
    if (!w || !w->open) return;
    w->minimized = false;
    int pos = -1;
    for (int i = 0; i < g_z_cnt; i++) if (g_z_order[i] == w->id) { pos = i; break; }
    if (pos >= 0) {
        for (int i = pos; i < g_z_cnt - 1; i++) g_z_order[i] = g_z_order[i + 1];
        g_z_order[g_z_cnt - 1] = w->id;
    }
}

NovaWin *ui_find_window(const char *app_id) {
    for (int i = 0; i < UI_MAX_WINS; i++) {
        if (g_wins[i].open && strcmp(g_wins[i].app_id, app_id) == 0) return &g_wins[i];
    }
    return NULL;
}

NovaWin *ui_create_window(const char *app_id, const char *title, int w, int h,
                          void *user_data, WinRenderFn render_fn, WinEventFn ev_fn, WinCloseFn close_fn) {
    int slot = -1;
    for (int i = 0; i < UI_MAX_WINS; i++) if (!g_wins[i].open) { slot = i; break; }
    if (slot < 0) return NULL;
    int sw = gfx_w(), sh = gfx_h();
    if (w > sw - 20) w = sw - 20;
    if (h > sh - 60) h = sh - 60;

    NovaWin *nw = &g_wins[slot];
    memset(nw, 0, sizeof(*nw));
    nw->id = slot;
    nw->open = true;
    snprintf(nw->app_id, sizeof(nw->app_id), "%s", app_id ? app_id : "app");
    snprintf(nw->title, sizeof(nw->title), "%s", title ? title : "Nova OS");
    nw->w = w; nw->h = h;
    nw->x = (sw - w) / 2 + (slot % 4) * 14 - 14;
    nw->y = (sh - 48 - h) / 2 + (slot % 4) * 14 - 14;
    if (nw->x < 8) nw->x = 8;
    if (nw->y < 8) nw->y = 8;
    nw->user_data = user_data;
    nw->on_render = render_fn;
    nw->on_event = ev_fn;
    nw->on_close = close_fn;

    g_z_order[g_z_cnt++] = slot;
    return nw;
}

void ui_close_window(NovaWin *w) {
    if (!w || !w->open) return;
    if (w->on_close) w->on_close(w);
    w->open = false;
    int pos = -1;
    for (int i = 0; i < g_z_cnt; i++) if (g_z_order[i] == w->id) { pos = i; break; }
    if (pos >= 0) {
        for (int i = pos; i < g_z_cnt - 1; i++) g_z_order[i] = g_z_order[i + 1];
        g_z_cnt--;
    }
}

void ui_launch_app(const char *app_id, const char *arg) {
    if (!app_id) return;
    if (strcmp(app_id, "files") == 0) app_open_files(arg);
    else if (strcmp(app_id, "wifi") == 0) app_open_wifi();
    else if (strcmp(app_id, "settings") == 0) app_open_settings(arg);
    else if (strcmp(app_id, "appstore") == 0) app_open_appstore();
    else {
        gfx_set_cursor(CURSOR_WAIT);
        ui_show_toast("Opening App...", app_id, 1500);
        gfx_present();
        /* Try downloaded or DVD/USB ELF binary */
        bool ok = nosp_launch_elf(app_id, arg);
        gfx_set_cursor(CURSOR_ARROW);
        if (ok) return;
        /* Fallback for Chrome / EXEtoNOSP / ImageViewer / Notepad if not yet downloaded?
         * Only launch if installed in state or explicitly invoked via file explorer! */
        if (arg && *arg) {
            if (strcmp(app_id, "imageviewer") == 0) { app_open_imageviewer(arg); return; }
            if (strcmp(app_id, "notepad") == 0) { app_open_notepad(arg); return; }
            if (strcmp(app_id, "exetonosp") == 0) { app_open_exetonosp(arg); return; }
        }
        if (state_has_app(&g_state, app_id)) {
            if (strcmp(app_id, "chrome") == 0) app_open_browser(arg);
            else if (strcmp(app_id, "exetonosp") == 0) app_open_exetonosp(arg);
            else app_open_appstore();
        } else {
            app_open_appstore();
        }
    }
}

/* ---------------- Desktop Icons & Shell ---------------- */
typedef struct {
    char id[32];
    char label[48];
    int x, y, w, h;
} DeskIcon;

static DeskIcon g_dicons[48];
static int g_dicon_cnt = 0;

static void build_desktop_icons(void) {
    g_dicon_cnt = 0;
    int sh = gfx_h();
    int max_rows = (sh - 130) / 136;
    if (max_rows < 3) max_rows = 3;
    if (max_rows > 5) max_rows = 5;

    int all_n = 0;
    const NovaAppDef *all = state_all_apps(&all_n);
    int col = 0, row = 0;
    for (int i = 0; i < all_n && g_dicon_cnt < 48; i++) {
        if (!state_has_app(&g_state, all[i].id)) continue;
        DeskIcon *di = &g_dicons[g_dicon_cnt++];
        snprintf(di->id, sizeof(di->id), "%s", all[i].id);
        snprintf(di->label, sizeof(di->label), "%s", state_app_name(&g_state, all[i].id, all[i].label));
        di->x = 18 + col * 168;
        di->y = 34 + row * 136;
        di->w = 148;
        di->h = 118;
        row++;
        if (row >= max_rows) { row = 0; col++; }
    }
}

static void render_window(NovaWin *w, bool dark, int mx, int my, bool active) {
    if (!w->open || w->minimized) return;
    bool v103 = is_103_ui();
    int amode = g_state.aero_mode;
    if (g_state.aero && amode == 0) amode = 1;
    bool aero = (amode > 0);
    uint32_t acc = active_accent();
    int r_top = w->maximized ? 0 : (v103 ? 10 : 14);
    int r_bot = w->maximized ? 0 : (v103 ? 4 : 12);
    uint32_t win_bg = (amode == 2)
        ? (dark ? 0xB80B1220U : 0xC6FFFFFFU)
        : (aero ? (dark ? 0xCE0B1220U : 0xD6FFFFFFU) : (dark ? 0xFF0B1220U : 0xFFFFFFFFU));
    uint32_t tb_bg;
    if (v103) {
        tb_bg = aero ? (dark ? (active ? 0xB8184A8CU : 0x9A123060U) : (active ? 0xAA6AC2FCU : 0x9092CEFAU))
                     : (dark ? 0xFF16447DU : 0xFF5BB2F9U);
    } else if (g_state.theme_preset > 0) {
        uint32_t a_rgb = acc & 0x00FFFFFFU;
        tb_bg = aero ? (active ? ((dark ? 0xA8000000U : 0x96000000U) | a_rgb) : (dark ? 0x8C132238U : 0x8CD6E8F8U))
                     : (dark ? 0xFF1A2942U : 0xFFE8F1FCU);
    } else {
        tb_bg = aero
            ? (dark ? (active ? 0xAA1A3558U : 0x8E132238U) : (active ? 0xA08FD0FAU : 0x8AD6E8F8U))
            : (dark ? (active ? 0xFF1A2942U : 0xFF131D30U) : (active ? 0xFFE8F1FCU : 0xFFF3F6FAU));
    }
    uint32_t tb_fg  = (v103 && dark) || (g_state.theme_preset > 0 && active && aero) ? 0xFFFFFFFFU : (dark ? 0xFFF1F5F9U : 0xFF0F172AU);
    uint32_t brd    = aero
        ? (active ? ((0xC8000000U) | (acc & 0x00FFFFFFU)) : 0x80CBD5E1U)
        : (active ? acc : (dark ? 0xFF334155U : 0xFFCBD5E1U));

    if (!w->maximized) gfx_draw_shadow(w->x, w->y, w->w, w->h, r_top);
    gfx_fill_aero_panel(w->x, w->y, w->w, w->h, r_top, r_bot, win_bg, amode);
    /* Title bar (height 38) with Aero Classic / Aero Blur glass shine */
    gfx_fill_round_rect_ex(w->x, w->y, w->w, 38, r_top, 0, tb_bg);
    if (aero) {
        draw_aero_gloss(w->x, w->y, w->w, 38, r_top);
        if (w->w > 240) {
            gfx_fill_rect_alpha(w->x + 56, w->y + 4, 28, 30, 0x1EFFFFFFU);
            gfx_fill_rect_alpha(w->x + 92, w->y + 4, 14, 30, 0x14FFFFFFU);
        }
    }
    gfx_fill_rect_alpha(w->x, w->y + 37, w->w, 1, aero ? 0x60FFFFFFU : (dark ? 0xFF2A456EU : (v103 ? 0xFF2D93ECU : 0xFFD6E0ECU)));

    if (!v103) ui_draw_app_icon(w->app_id, w->x + 12, w->y + 5, 28);

    int tw = gfx_measure_text(FONT_14_BLD, w->title);
    int title_x = v103 ? (w->x + (w->w - tw) / 2) : (w->x + 48);
    gfx_draw_text(FONT_14_BLD, title_x, w->y + 10, tb_fg, w->title);

    /* Crisp vector Min / Max / Close caption controls */
    int bx_cls = w->x + w->w - 38;
    int bx_max = w->x + w->w - 76;
    int bx_min = w->x + w->w - 114;
    bool h_cls = pt_in_rect(mx, my, bx_cls, w->y + 2, 34, 34);
    if (h_cls || aero) {
        gfx_fill_round_rect(bx_cls, w->y + 3, 34, 32, 6, h_cls ? 0xEDE11D48U : 0x98E11D48U);
        if (aero) draw_aero_gloss(bx_cls, w->y + 3, 34, 32, 6);
    }
    if (pt_in_rect(mx, my, bx_max, w->y + 2, 34, 34) || aero) {
        uint32_t cb = pt_in_rect(mx, my, bx_max, w->y + 2, 34, 34) ? 0x48FFFFFFU : 0x24FFFFFFU;
        gfx_fill_round_rect(bx_max, w->y + 3, 34, 32, 6, cb);
        if (aero) draw_aero_gloss(bx_max, w->y + 3, 34, 32, 6);
    }
    if (pt_in_rect(mx, my, bx_min, w->y + 2, 34, 34) || aero) {
        uint32_t cb = pt_in_rect(mx, my, bx_min, w->y + 2, 34, 34) ? 0x48FFFFFFU : 0x24FFFFFFU;
        gfx_fill_round_rect(bx_min, w->y + 3, 34, 32, 6, cb);
        if (aero) draw_aero_gloss(bx_min, w->y + 3, 34, 32, 6);
    }

    gfx_fill_rect(bx_min + 12, w->y + 19, 10, 2, tb_fg);
    gfx_stroke_rect(bx_max + 12, w->y + 14, 10, 10, tb_fg);
    uint32_t xcol = (h_cls || aero) ? 0xFFFFFFFFU : tb_fg;
    for (int d = 0; d < 10; d++) {
        gfx_blend_pixel(bx_cls + 12 + d, w->y + 14 + d, xcol);
        gfx_blend_pixel(bx_cls + 13 + d, w->y + 14 + d, xcol);
        gfx_blend_pixel(bx_cls + 21 - d, w->y + 14 + d, xcol);
        gfx_blend_pixel(bx_cls + 22 - d, w->y + 14 + d, xcol);
    }

    gfx_stroke_round_rect(w->x, w->y, w->w, w->h, r_bot, brd);
    if (aero && !w->maximized && w->w > 20 && w->h > 20) {
        gfx_stroke_round_rect(w->x + 1, w->y + 1, w->w - 2, w->h - 2, r_bot > 1 ? r_bot - 1 : 0, 0x58FFFFFFU);
    }

    /* Client body */
    int body_x = w->x, body_y = w->y + 38, body_w = w->w, body_h = w->h - 38;
    if (w->on_render) {
        gfx_clip_push(body_x, body_y, body_w, body_h);
        w->on_render(w, body_x, body_y, body_w, body_h);
        gfx_clip_pop();
    }
}

static void draw_start_menu(bool dark, int mx, int my) {
    if (!g_start_open) return;
    int sh = gfx_h();
    if (is_103_ui()) {
        /* Authentic NovaOS 1.03.5000 Left-Anchored Sky-Blue Start Menu */
        int mw = 300, mh = MIN(440, sh - 60);
        int mx0 = 8, my0 = sh - 52 - mh;
        uint32_t bg = g_state.aero ? (dark ? 0xBC0E2D5AU : 0xB864B6FAU) : (dark ? 0xFF0E2D5AU : 0xFF4DA6F5U);
        uint32_t fg = dark ? 0xFFFFFFFFU : 0xFF0F172AU;
        gfx_draw_shadow(mx0, my0, mw, mh, 6);
        gfx_fill_round_rect(mx0, my0, mw, mh, 6, bg);
        if (g_state.aero) draw_aero_gloss(mx0, my0, mw, 52, 6);
        gfx_stroke_round_rect(mx0, my0, mw, mh, 6, g_state.aero ? 0x99FFFFFFU : 0xFF1D4ED8U);
        gfx_draw_text(FONT_14_BLD, mx0 + 16, my0 + 12, fg,
                      is_minimal_dot1() ? "Nova OS EOL Security Start" : "Nova OS 1.03 Start Menu");
        char sub[64];
        snprintf(sub, sizeof(sub), "%s • %s", g_state.username, g_state.build);
        gfx_draw_text(FONT_12_REG, mx0 + 16, my0 + 32, dark ? 0xFF93C5FDU : 0xFF082F49U, sub);

        int ty = my0 + 58, col = 0, row = 0, all_n = 0;
        const NovaAppDef *all = state_all_apps(&all_n);
        gfx_clip_push(mx0 + 10, ty, mw - 20, mh - 114);
        for (int i = 0; i < all_n; i++) {
            if (!state_has_app(&g_state, all[i].id)) continue;
            const char *lbl = state_app_name(&g_state, all[i].id, all[i].label);
            int bx = mx0 + 16 + col * 136, by = ty + row * 68;
            bool hov = pt_in_rect(mx, my, bx, by, 128, 60);
            if (hov) gfx_fill_round_rect(bx, by, 128, 60, 6, 0x33FFFFFFU);
            ui_draw_app_icon(all[i].id, bx + 50, by + 6, 28);
            int tw = gfx_measure_text(FONT_12_REG, lbl);
            gfx_draw_text(FONT_12_REG, bx + (128 - MIN(120, tw)) / 2, by + 39, fg, lbl);
            col++; if (col >= 2) { col = 0; row++; }
        }
        gfx_clip_pop();

        int py = my0 + mh - 46;
        ui_draw_button(mx0 + 16, py, 86, 32, "Settings", false, dark, mx, my);
        ui_draw_button(mx0 + 112, py, 80, 32, "RST", false, dark, mx, my);
        ui_draw_button(mx0 + 202, py, 80, 32, "PWR", true, dark, mx, my);
        return;
    }

    int mw = 500, mh = MIN(520, sh - 68);
    int mx0 = 12, my0 = sh - 52 - mh;
    int amode = (g_state.aero && g_state.aero_mode == 0) ? 1 : g_state.aero_mode;
    uint32_t bg = (amode == 2) ? (dark ? 0xA8121C2EU : 0xB4FFFFFFU)
                : (amode == 1 ? (dark ? 0xBC121C2EU : 0xC6FFFFFFU) : (dark ? 0xF4121C2EU : 0xF5FFFFFFU));
    uint32_t fg = dark ? 0xFFF1F5F9U : 0xFF0F172AU;
    uint32_t sub = 0xFF64748BU;

    gfx_draw_shadow(mx0, my0, mw, mh, 16);
    gfx_fill_aero_panel(mx0, my0, mw, mh, 16, 16, bg, amode);
    if (g_state.aero) draw_aero_gloss(mx0, my0, mw, 54, 16);
    gfx_stroke_round_rect(mx0, my0, mw, mh, 16, g_state.aero ? 0x99FFFFFFU : (dark ? 0xFF334155U : 0xFFCBD5E1U));

    gfx_draw_text(FONT_14_BLD, mx0 + 18, my0 + 14, fg, state_tr(&g_state, "start_hdr"));
    char uline[80];
    snprintf(uline, sizeof(uline), "%s • %s (%s • Sec %s)", g_state.username, g_state.edition,
             g_state.build, g_state.security_patch[0] ? g_state.security_patch : "2026-12-P3");
    gfx_draw_text(FONT_12_REG, mx0 + 18, my0 + 34, sub, uline);

    ui_draw_input(&g_start_search, mx0 + 16, my0 + 56, mw - 32, 32, dark);

    /* Installed app tiles (3 columns) */
    int ty = my0 + 98;
    int col = 0, row = 0;
    int all_n = 0;
    const NovaAppDef *all = state_all_apps(&all_n);
    gfx_clip_push(mx0 + 10, ty, mw - 20, mh - 156);
    for (int i = 0; i < all_n; i++) {
        if (!state_has_app(&g_state, all[i].id)) continue;
        const char *lbl = state_app_name(&g_state, all[i].id, all[i].label);
        if (g_start_search.len > 0) {
            bool m = false;
            for (int k = 0; lbl[k]; k++) {
                if (strncasecmp(lbl + k, g_start_search.buf, (size_t)g_start_search.len) == 0) { m = true; break; }
            }
            if (!m) continue;
        }
        int bx = mx0 + 16 + col * 156;
        int by = ty + row * 48;
        bool sel = (g_start_admin_menu && strcmp(g_start_sel_id, all[i].id) == 0);
        bool hov = pt_in_rect(mx, my, bx, by, 148, 42);
        uint32_t cbg = sel ? 0x440078D4U : (hov ? (dark ? 0xFF283A56U : 0xFFE0EEFFU) : (dark ? 0xFF1C273AU : 0xFFF1F5F9U));
        gfx_fill_round_rect(bx, by, 148, 42, 8, cbg);
        if (sel) gfx_stroke_round_rect(bx, by, 148, 42, 8, active_accent());
        ui_draw_app_icon(all[i].id, bx + 8, by + 7, 28);
        gfx_clip_push(bx + 42, by + 4, 100, 34);
        gfx_draw_text(FONT_14_REG, bx + 42, by + 12, fg, lbl);
        gfx_clip_pop();
        col++;
        if (col >= 3) { col = 0; row++; }
    }
    gfx_clip_pop();

    if (g_start_admin_menu && g_start_sel_id[0]) {
        int ay = my0 + mh - 92;
        gfx_fill_round_rect(mx0 + 14, ay, mw - 28, 36, 8, dark ? 0xFF1E293BU : 0xFFE2E8F0U);
        gfx_stroke_round_rect(mx0 + 14, ay, mw - 28, 36, 8, active_accent());
        gfx_clip_push(mx0 + 22, ay + 6, 174, 24);
        gfx_draw_text(FONT_12_REG, mx0 + 22, ay + 10, fg, g_start_sel_lbl);
        gfx_clip_pop();
        ui_draw_button(mx0 + 202, ay + 4, 118, 28, "Run Regular", false, dark, mx, my);
        ui_draw_button(mx0 + 326, ay + 4, 146, 28, "Run as Administrator", true, dark, mx, my);
    }

    /* Bottom bar: Settings / Lock / Restart / Shut Down */
    int py = my0 + mh - 48;
    gfx_fill_rect(mx0 + 12, py - 6, mw - 24, 1, dark ? 0xFF334155U : 0xFFE2E8F0U);
    ui_draw_button(mx0 + 16, py, 94, 34, state_tr(&g_state, "tab_about"), false, dark, mx, my);
    ui_draw_button(mx0 + 118, py, 94, 34, "Lock", false, dark, mx, my);
    ui_draw_button(mx0 + mw - 236, py, 104, 34, state_tr(&g_state, "restart"), false, dark, mx, my);
    ui_draw_button(mx0 + mw - 122, py, 106, 34, "Shut Down", true, dark, mx, my);
}

static void draw_notif_center(bool dark, int mx, int my) {
    if (!g_notif_open) return;
    int sw = gfx_w(), sh = gfx_h();
    int nw = 390, nh = MIN(480, sh - 70);
    int nx = sw - nw - 12, ny = sh - 54 - nh;
    int amode = (g_state.aero && g_state.aero_mode == 0) ? 1 : g_state.aero_mode;
    uint32_t bg = (amode == 2) ? (dark ? 0xAE111A2CU : 0xB8FFFFFFU)
                : (amode == 1 ? (dark ? 0xC2111A2CU : 0xCCFFFFFFU) : (dark ? 0xF5111A2CU : 0xF8FFFFFFU));
    uint32_t fg = dark ? 0xFFF1F5F9U : 0xFF0F172AU;

    gfx_draw_shadow(nx, ny, nw, nh, 14);
    gfx_fill_aero_panel(nx, ny, nw, nh, 14, 14, bg, amode);
    if (g_state.aero) draw_aero_gloss(nx, ny, nw, 46, 14);
    gfx_stroke_round_rect(nx, ny, nw, nh, 14, g_state.aero ? 0x99FFFFFFU : (dark ? 0xFF334155U : 0xFFCBD5E1U));

    gfx_draw_text(FONT_14_BLD, nx + 16, ny + 14, fg, "Notifications");
    ui_draw_button(nx + nw - 196, ny + 10, 96, 26, "Check Server", false, dark, mx, my);
    ui_draw_button(nx + nw - 92,  ny + 10, 76, 26, "Mark Read", false, dark, mx, my);
    gfx_fill_rect(nx + 12, ny + 44, nw - 24, 1, dark ? 0xFF334155U : 0xFFE2E8F0U);

    if (g_notif_cnt == 0) {
        gfx_draw_text(FONT_14_REG, nx + 24, ny + 76, 0xFF64748BU, "No active notifications.");
        return;
    }

    int cy = ny + 54;
    gfx_clip_push(nx + 8, cy, nw - 16, nh - 62);
    for (int i = g_notif_cnt - 1; i >= 0 && cy < ny + nh - 20; i--) {
        NovaNotif *n = &g_notifs[i];
        int ch = n->action_label[0] ? 108 : 78;
        uint32_t cbg = n->is_eol ? (dark ? 0xFF2D1B22U : 0xFFFEF2F2U) : (dark ? 0xFF1E293BU : 0xFFF8FAFCU);
        uint32_t cbr = n->is_eol ? 0xFFEF4444U : (dark ? 0xFF334155U : 0xFFE2E8F0U);
        gfx_fill_round_rect(nx + 12, cy, nw - 26, ch, 10, cbg);
        gfx_stroke_round_rect(nx + 12, cy, nw - 26, ch, 10, cbr);
        gfx_draw_text(FONT_14_BLD, nx + 22, cy + 8, n->is_eol ? 0xFFDC2626U : 0xFF0078D4U, n->title);
        draw_wrapped_text(FONT_12_REG, nx + 22, cy + 30, nw - 44, 16, 2, fg, n->msg);
        if (n->action_label[0]) {
            ui_draw_button(nx + 22, cy + 68, 128, 28, n->action_label, true, dark, mx, my);
        }
        cy += ch + 8;
    }
    gfx_clip_pop();
}

void ui_run_desktop(NovaBootInfo *bi) {
    ui_init(bi);
    build_desktop_icons();
    if (!g_net_refresh_tick && net_state()->nic_found && !net_state()->dhcp_ok) {
        g_net_refresh_tick = true;
        net_dhcp_renew();
    }

    uint64_t boot_t = timer_ms();
    g_last_input_ms = boot_t;
    uint64_t last_frame = boot_t;
    uint64_t last_media_poll = 0;
    int last_app_cnt = g_state.installed_count;
    bool running = true;
    bool init_notif_done = false;

    while (running) {
        if (g_state.installed_count != last_app_cnt) {
            last_app_cnt = g_state.installed_count;
            build_desktop_icons();
        }
        net_poll();
        uint64_t poll_now = timer_ms();
        if (!init_notif_done && poll_now - boot_t >= 2000) {
            init_notif_done = true;
            ui_poll_server_notifications(true);
            if (g_state.auto_check_updates && net_state()->dhcp_ok) {
                NovaRtcTime rt;
                state_local_time(&g_state, &rt);
                snprintf(g_state.last_upd_check, sizeof(g_state.last_upd_check),
                         "%04d-%02d-%02d %02d:%02d", rt.year, rt.month, rt.day, rt.hour, rt.minute);
                uint8_t *ud = NULL; size_t ulen = 0; int ust = 0; char uerr[64] = {0};
                if (net_http_get("https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo-27500/updates.json",
                                 &ud, &ulen, &ust, NULL, NULL, uerr, sizeof(uerr)) && ud) {
                    const char *arr = strstr((const char *)ud, "\"updates\"");
                    char max_b[24] = {0};
                    jstr_extract((const char *)ud, arr ? arr : ((const char *)ud + ulen), "max_installable_build", max_b, sizeof(max_b));
                    int cur_num = atoi(g_state.build);
                    int max_num = atoi(max_b);
                    bool found_upd = false;
                    const char *cur = arr ? arr : (const char *)ud;
                    const char *arr_end = arr ? strchr(arr, ']') : NULL;
                    while (cur && *cur && (!arr_end || cur < arr_end)) {
                        const char *ob = strchr(cur, '{');
                        if (!ob || (arr_end && ob >= arr_end)) break;
                        const char *cb = strchr(ob, '}');
                        if (!cb || (arr_end && cb >= arr_end)) break;
                        char tgt[32], pkg[64], sm[24], bt[24];
                        jstr_extract(ob, cb, "target_build", tgt, sizeof(tgt));
                        jstr_extract(ob, cb, "package_id", pkg, sizeof(pkg));
                        jstr_extract(ob, cb, "security_month", sm, sizeof(sm));
                        jstr_extract(ob, cb, "beta_target", bt, sizeof(bt));
                        int bt_num = atoi(bt);
                        bool match_patch = (!bt[0] && strcmp(tgt, g_state.build) == 0 && pkg[0] &&
                            (strcmp(g_state.last_update_pkg, pkg) != 0 || strcmp(g_state.security_patch, sm) != 0));
                        bool match_newer = (!g_state.stay_current_os && !g_state.beta_opt_out && !is_103_ui() &&
                            cur_num >= 27000 && bt_num > cur_num && pkg[0]);
                        if (match_patch || match_newer) {
                            char nmsg[160];
                            if (match_newer) {
                                snprintf(nmsg, sizeof(nmsg), "Nova OS Build %s is available (%s). Open Settings -> Update to upgrade.", bt, pkg);
                            } else {
                                snprintf(nmsg, sizeof(nmsg), "A new update (%s) is available for %s. Open Settings -> Update to install.", pkg, g_state.build);
                            }
                            ui_push_notification("auto-upd-ready", "Nova OS Update Ready",
                                                 nmsg, "update", "Update Now?", false, true);
                            found_upd = true;
                            break;
                        }
                        cur = cb + 1;
                    }
                    if (!found_upd && !is_103_ui() && cur_num >= 27000 && max_num > cur_num) {
                        char nmsg[160];
                        snprintf(nmsg, sizeof(nmsg), "Nova OS Build %d is out! Disable 'Keep Same OS' or open Settings -> Update.", max_num);
                        ui_push_notification("auto-upd-ready", "New Nova OS Version Available",
                                             nmsg, "update", "Open Update", false, true);
                    }
                    free(ud);
                }
                state_save(&g_state);
            }
        } else if (init_notif_done && poll_now - g_last_notif_poll >= 180000 && net_state()->dhcp_ok) {
            ui_poll_server_notifications(true);
        }
        if (!g_locked && (last_media_poll == 0 || poll_now - last_media_poll >= 3000)) {
            last_media_poll = poll_now;
            char mmsg[160];
            if (media_poll_changes(mmsg, sizeof(mmsg))) {
                ui_push_notification("media-detect", "Removable Media Detected",
                                     mmsg, "files", "Open Files", false, true);
            }
        }

        if (!g_locked && g_state.auto_lock_min > 0 &&
            (poll_now - g_last_input_ms >= (uint64_t)g_state.auto_lock_min * 60000ULL)) {
            ui_lock_screen();
        }
        NovaEvent ev;
        while (input_poll(&ev)) {
            g_last_input_ms = timer_ms();
            ui_handle_global_event(&ev);
            if (g_locked) {
                int sw = gfx_w(), sh = gfx_h();
                if (g_uac_open) {
                int usw = gfx_w(), ush = gfx_h();
                int uw = 440, uh = 210, ux = (usw - uw) / 2, uy = (ush - uh) / 2;
                if (ev.type == EV_KEY_DOWN) {
                    if (ev.ch == '\n' || ev.ch == 'y' || ev.ch == 'Y') {
                        UiUacFn cb = g_uac_cb; void *ud = g_uac_ud; g_uac_open = false;
                        if (cb) cb(true, ud);
                    } else if (ev.ch == 27 || ev.ch == 'n' || ev.ch == 'N') {
                        UiUacFn cb = g_uac_cb; void *ud = g_uac_ud; g_uac_open = false;
                        if (cb) cb(false, ud);
                    }
                } else if (ev.type == EV_MOUSE_DOWN && ev.btn == 1) {
                    if (pt_in_rect(ev.mx, ev.my, ux + uw - 236, uy + uh - 52, 106, 36)) {
                        UiUacFn cb = g_uac_cb; void *ud = g_uac_ud; g_uac_open = false;
                        if (cb) cb(true, ud);
                    } else if (pt_in_rect(ev.mx, ev.my, ux + uw - 122, uy + uh - 52, 104, 36)) {
                        UiUacFn cb = g_uac_cb; void *ud = g_uac_ud; g_uac_open = false;
                        if (cb) cb(false, ud);
                    }
                }
                continue;
            }
            if (ev.type == EV_KEY_DOWN) {
                    if (ev.ch == '\n' || (!g_state.has_pin && ev.ch == ' ')) {
                        if (!g_state.has_pin || strcmp(g_lock_pin_in.buf, g_state.pin) == 0) {
                            g_locked = false;
                            g_lock_err[0] = '\0';
                        } else {
                            snprintf(g_lock_err, sizeof(g_lock_err), "Incorrect PIN. Try again.");
                            ui_input_set(&g_lock_pin_in, "");
                        }
                    } else if (g_state.has_pin) {
                        ui_input_handle_key(&g_lock_pin_in, &ev);
                    }
                } else if (ev.type == EV_MOUSE_DOWN && ev.btn == 1) {
                    if (pt_in_rect(ev.mx, ev.my, sw - 230, sh - 58, 100, 34)) machine_reboot();
                    else if (pt_in_rect(ev.mx, ev.my, sw - 120, sh - 58, 100, 34)) machine_poweroff();
                    else if (g_state.has_pin) {
                        g_lock_pin_in.focused = pt_in_rect(ev.mx, ev.my, sw / 2 - 140, sh / 2 + 54, 214, 38);
                        if (pt_in_rect(ev.mx, ev.my, sw / 2 + 82, sh / 2 + 54, 58, 38)) {
                            g_lock_pin_in.password = !g_lock_pin_in.password;
                        }
                        if (pt_in_rect(ev.mx, ev.my, sw / 2 - 75, sh / 2 + 108, 150, 38)) {
                            if (strcmp(g_lock_pin_in.buf, g_state.pin) == 0) {
                                g_locked = false;
                                g_lock_err[0] = '\0';
                            } else {
                                snprintf(g_lock_err, sizeof(g_lock_err), "Incorrect Passcode. Try again.");
                                ui_input_set(&g_lock_pin_in, "");
                            }
                        }
                    } else {
                        g_locked = false;
                    }
                }
                continue;
            }
            if (g_uac_open) {
                int usw = gfx_w(), ush = gfx_h();
                int uw = 440, uh = 210, ux = (usw - uw) / 2, uy = (ush - uh) / 2;
                if (ev.type == EV_KEY_DOWN) {
                    if (ev.ch == '\n' || ev.ch == 'y' || ev.ch == 'Y') {
                        UiUacFn cb = g_uac_cb; void *ud = g_uac_ud; g_uac_open = false;
                        if (cb) cb(true, ud);
                    } else if (ev.ch == 27 || ev.ch == 'n' || ev.ch == 'N') {
                        UiUacFn cb = g_uac_cb; void *ud = g_uac_ud; g_uac_open = false;
                        if (cb) cb(false, ud);
                    }
                } else if (ev.type == EV_MOUSE_DOWN && ev.btn == 1) {
                    if (pt_in_rect(ev.mx, ev.my, ux + uw - 236, uy + uh - 52, 106, 36)) {
                        UiUacFn cb = g_uac_cb; void *ud = g_uac_ud; g_uac_open = false;
                        if (cb) cb(true, ud);
                    } else if (pt_in_rect(ev.mx, ev.my, ux + uw - 122, uy + uh - 52, 104, 36)) {
                        UiUacFn cb = g_uac_cb; void *ud = g_uac_ud; g_uac_open = false;
                        if (cb) cb(false, ud);
                    }
                }
                continue;
            }
            if (ev.type == EV_KEY_DOWN) {
                /* Global Desktop Shortcuts */
                if ((ev.ctrl || ev.alt) && (ev.ch == 'l' || ev.ch == 'L')) {
                    ui_lock_screen();
                    continue;
                }
                if ((ev.ctrl || ev.alt) && ev.ch == '\t' && g_z_cnt > 1) {
                    if (!g_switcher_open) g_switcher_idx = g_z_cnt - 2;
                    else g_switcher_idx = (g_switcher_idx > 0) ? (g_switcher_idx - 1) : (g_z_cnt - 1);
                    g_switcher_open = true;
                    g_switcher_until = timer_ms() + 1800;
                    ui_focus_window(&g_wins[g_z_order[g_switcher_idx]]);
                    continue;
                }
                if (ev.scancode == 0x3B) { /* F1: Start menu */
                    g_start_open = !g_start_open;
                    g_start_search.focused = g_start_open;
                    continue;
                }
                if (ev.scancode == 0x3E && !ev.alt) { /* F4: Settings */
                    ui_launch_app("settings", NULL); continue;
                }
                if (ev.scancode == 0x3E && ev.alt && g_z_cnt > 0) { /* Alt+F4: Close top window */
                    ui_close_window(&g_wins[g_z_order[g_z_cnt - 1]]);
                    continue;
                }
                if (ev.scancode == 0x3F) { /* F5: Files */
                    ui_launch_app("files", NULL); continue;
                }
                if (ev.scancode == 0x42) { /* F8: Browser */
                    ui_launch_app("chrome", NULL); continue;
                }
                if (ev.ctrl && (ev.ch == 'd' || ev.ch == 'D')) { /* Ctrl+D: Show/Restore Desktop */
                    bool any_vis = false;
                    for (int wi = 0; wi < UI_MAX_WINS; wi++) {
                        if (g_wins[wi].open && !g_wins[wi].minimized) { any_vis = true; break; }
                    }
                    for (int wi = 0; wi < UI_MAX_WINS; wi++) {
                        if (g_wins[wi].open) g_wins[wi].minimized = any_vis;
                    }
                    ui_show_toast("Desktop", any_vis ? "Minimized all windows (Ctrl+D)" : "Restored windows (Ctrl+D)", 2200);
                    continue;
                }
                if (ev.ctrl && (ev.ch == 't' || ev.ch == 'T')) { /* Ctrl+T: Terminal */
                    ui_launch_app("terminal", NULL); continue;
                }
                if (ev.scancode == 0x43) { /* F9: Toggle Dark/Light Theme */
                    snprintf(g_state.theme, 16, "%s", strcmp(g_state.theme, "dark") == 0 ? "light" : "dark");
                    state_save(&g_state);
                    ui_show_toast("Theme Updated", strcmp(g_state.theme, "dark") == 0 ? "Switched to Dark Mode (F9)" : "Switched to Light Mode (F9)", 2200);
                    continue;
                }
                if (g_start_open && g_start_search.focused) {
                    ui_input_handle_key(&g_start_search, &ev);
                    continue;
                }
                if (g_z_cnt > 0) {
                    NovaWin *top = &g_wins[g_z_order[g_z_cnt - 1]];
                    if (top->open && !top->minimized && top->on_event) {
                        top->on_event(top, &ev, top->x, top->y + 38, top->w, top->h - 38);
                    }
                }
            } else if (ev.type == EV_MOUSE_MOVE) {
                g_snap_preview = 0;
                if (g_z_cnt > 0) {
                    NovaWin *top = &g_wins[g_z_order[g_z_cnt - 1]];
                    if (top->dragging) {
                        top->x = ev.mx - top->drag_ox;
                        top->y = ev.my - top->drag_oy;
                        if (top->y < 0) top->y = 0;
                        if (top->y > gfx_h() - 80) top->y = gfx_h() - 80;
                        if (ev.mx <= 12) g_snap_preview = 1;
                        else if (ev.mx >= gfx_w() - 13) g_snap_preview = 2;
                        else if (ev.my <= 5) g_snap_preview = 3;
                    } else if (top->open && !top->minimized && top->on_event) {
                        top->on_event(top, &ev, top->x, top->y + 38, top->w, top->h - 38);
                    }
                }
            } else if (ev.type == EV_MOUSE_UP) {
                if (g_snap_preview && g_z_cnt > 0) {
                    NovaWin *top = &g_wins[g_z_order[g_z_cnt - 1]];
                    if (top->dragging) {
                        int sw = gfx_w(), sh = gfx_h();
                        top->save_x = top->x; top->save_y = top->y; top->save_w = top->w; top->save_h = top->h;
                        if (g_snap_preview == 1) {
                            top->maximized = false; top->x = 0; top->y = 0; top->w = sw / 2; top->h = sh - 48;
                        } else if (g_snap_preview == 2) {
                            top->maximized = false; top->x = sw / 2; top->y = 0; top->w = sw - sw / 2; top->h = sh - 48;
                        } else if (g_snap_preview == 3) {
                            top->maximized = true; top->x = 0; top->y = 0; top->w = sw; top->h = sh - 48;
                        }
                    }
                }
                g_snap_preview = 0;
                for (int i = 0; i < UI_MAX_WINS; i++) g_wins[i].dragging = false;
                if (g_drag_file.active) {
                    bool delivered = false;
                    for (int zi = g_z_cnt - 1; zi >= 0; zi--) {
                        NovaWin *w = &g_wins[g_z_order[zi]];
                        if (!w->open || w->minimized) continue;
                        if (pt_in_rect(ev.mx, ev.my, w->x, w->y, w->w, w->h)) {
                            if (w->on_drop) {
                                ((WinDropFn)w->on_drop)(w, &g_drag_file, ev.mx, ev.my);
                                delivered = true;
                            }
                            break;
                        }
                    }
                    if (!delivered) {
                        /* Dropped on Desktop -> copy to C:\Desktop\<name> */
                        uint8_t *dat = NULL; size_t sz = 0; bool ok = false;
                        if (g_drag_file.source_kind == 0) ok = vfs_read_file(g_drag_file.full_path, &dat, &sz);
                        else if (g_drag_file.source_kind == 1) ok = vbox_sf_read_file(g_drag_file.sf_root, g_drag_file.full_path, &dat, &sz);
                        else if (g_drag_file.source_kind == 2) ok = media_read_file(MEDIA_DVD, g_drag_file.full_path, &dat, &sz);
                        else if (g_drag_file.source_kind == 3) ok = media_read_file(MEDIA_USB, g_drag_file.full_path, &dat, &sz);
                        else if (g_drag_file.source_kind == 4) ok = media_read_file(MEDIA_FLOPPY, g_drag_file.full_path, &dat, &sz);
                        if (ok && dat) {
                            vfs_mkdir_p("C:\\Desktop");
                            char dst[160]; snprintf(dst, sizeof(dst), "C:\\Desktop\\%s", g_drag_file.name);
                            vfs_write_file(dst, dat, sz);
                            size_t dn = strlen(g_drag_file.name);
                            if (dn > 5 && strcasecmp(g_drag_file.name + dn - 5, ".NOSP") == 0 && sz >= sizeof(Nosp275Hdr)) {
                                const Nosp275Hdr *nh = (const Nosp275Hdr *)dat;
                                char ppath[160], aid[48] = {0}, err[96] = {0};
                                vfs_mkdir_p("C:\\Packages");
                                snprintf(ppath, sizeof(ppath), "C:\\Packages\\%s", g_drag_file.name);
                                vfs_write_file(ppath, dat, sz);
                                if (nh->flags == 2 && wifi_install_driver_nosp(dat, sz, g_drag_file.name, aid, sizeof(aid), err, sizeof(err))) {
                                    char msg[160]; snprintf(msg, sizeof(msg), "Installed driver -> C:\\Drivers\\%s.elf", aid);
                                    ui_show_toast("Wi-Fi .NOSP Driver Installed", msg, 4500);
                                } else if (nosp_unpack_to_apps(dat, sz, aid, sizeof(aid), err, sizeof(err))) {
                                    state_add_app(&g_state, aid);
                                    state_save(&g_state);
                                    char msg[160]; snprintf(msg, sizeof(msg), "Installed %s natively to Desktop!", g_drag_file.name);
                                    ui_show_toast("Native .NOSP Installed", msg, 4500);
                                    ui_launch_app(aid, NULL);
                                }
                            } else {
                                char msg[160]; snprintf(msg, sizeof(msg), "Dropped %s -> C:\\Desktop", g_drag_file.name);
                                ui_show_toast("Drag & Drop Complete", msg, 3500);
                            }
                            free(dat);
                        }
                    }
                    g_drag_file.active = false;
                }
                if (g_z_cnt > 0) {
                    NovaWin *top = &g_wins[g_z_order[g_z_cnt - 1]];
                    if (top->open && !top->minimized && top->on_event) {
                        top->on_event(top, &ev, top->x, top->y + 38, top->w, top->h - 38);
                    }
                }
            } else if (ev.type == EV_MOUSE_DOWN) {
                int sw = gfx_w(), sh = gfx_h();
                bool handled = false;

                /* 1. Taskbar clicks (y >= sh - 48) */
                if (ev.my >= sh - 48 && ev.btn == 1) {
                    g_ctx_open = false;
                    if (pt_in_rect(ev.mx, ev.my, 8, sh - 44, 42, 40)) {
                        g_start_open = !g_start_open;
                        g_notif_open = false;
                        g_start_search.focused = g_start_open;
                        handled = true;
                    }
                    /* Tray hit testing using shared layout */
                    char _tbuf[40]; int ck_x, ck_w, net_x, kbl_x, bell_x;
                    tray_layout(sw, _tbuf, sizeof(_tbuf), NULL, &ck_x, &ck_w, &net_x, &kbl_x, &bell_x);
                    if (!handled && pt_in_rect(ev.mx, ev.my, bell_x, sh - 40, 34, 32)) {
                        g_notif_open = !g_notif_open;
                        g_start_open = false;
                        handled = true;
                    }
                    /* Keyboard layout pill toggle */
                    if (!handled && pt_in_rect(ev.mx, ev.my, kbl_x, sh - 38, 42, 28) && g_state.keyboard_layout_2[0]) {
                        char t[16]; snprintf(t, sizeof(t), "%s", g_state.keyboard_layout);
                        snprintf(g_state.keyboard_layout, 16, "%s", g_state.keyboard_layout_2);
                        snprintf(g_state.keyboard_layout_2, 16, "%s", t);
                        input_set_layouts(g_state.keyboard_layout, g_state.keyboard_layout_2);
                        handled = true;
                    }
                    /* Network status shortcut */
                    if (!handled && pt_in_rect(ev.mx, ev.my, net_x - 4, sh - 38, ck_x - net_x, 28)) {
                        ui_launch_app("wifi", NULL);
                        handled = true;
                    }
                    /* Clock pill -> Quick Calendar & Status Flyout */
                    if (!handled && pt_in_rect(ev.mx, ev.my, ck_x, sh - 40, ck_w, 32)) {
                        g_start_open = false; g_notif_open = false;
                        g_cal_open = !g_cal_open;
                        handled = true;
                    }
                    /* Running window taskbar pills */
                    if (!handled) {
                        int tx = 58;
                        for (int i = 0; i < UI_MAX_WINS; i++) {
                            if (!g_wins[i].open) continue;
                            if (pt_in_rect(ev.mx, ev.my, tx, sh - 42, 146, 36)) {
                                if (g_z_cnt > 0 && g_z_order[g_z_cnt - 1] == i && !g_wins[i].minimized) {
                                    g_wins[i].minimized = true;
                                } else {
                                    ui_focus_window(&g_wins[i]);
                                }
                                g_start_open = false; g_notif_open = false;
                                handled = true;
                                break;
                            }
                            tx += 152;
                        }
                    }
                    if (handled) continue;
                }

                /* 1b. Interactive Toast click (e.g. "Update Now?") */
                if (g_toast_until > timer_ms() && g_toast_msg[0] && ev.btn == 1) {
                    int tw = 400, th = g_toast_act_lbl[0] ? 114 : 74;
                    int tx = sw - tw - 16, ty = 18;
                    if (pt_in_rect(ev.mx, ev.my, tx, ty, tw, th)) {
                        if (pt_in_rect(ev.mx, ev.my, tx + tw - 28, ty + 6, 22, 22)) {
                            g_toast_until = 0;
                        } else if (g_toast_act_lbl[0] && pt_in_rect(ev.mx, ev.my, tx + 14, ty + 76, 130, 28)) {
                            char act[24]; snprintf(act, sizeof(act), "%s", g_toast_action);
                            g_toast_until = 0;
                            exec_notif_action(act);
                        }
                        continue;
                    }
                }

                /* 1c. Notification Center clicks */
                if (g_notif_open && ev.btn == 1) {
                    int nw = 390, nh = MIN(480, sh - 70);
                    int nx = sw - nw - 12, ny = sh - 54 - nh;
                    if (pt_in_rect(ev.mx, ev.my, nx, ny, nw, nh)) {
                        if (pt_in_rect(ev.mx, ev.my, nx + nw - 196, ny + 10, 96, 26)) {
                            ui_poll_server_notifications(true);
                            continue;
                        }
                        if (pt_in_rect(ev.mx, ev.my, nx + nw - 92, ny + 10, 76, 26)) {
                            for (int i = 0; i < g_notif_cnt; i++) g_notifs[i].read = true;
                            continue;
                        }
                        int cy = ny + 54;
                        for (int i = g_notif_cnt - 1; i >= 0 && cy < ny + nh - 20; i--) {
                            NovaNotif *n = &g_notifs[i];
                            int ch = n->action_label[0] ? 108 : 78;
                            if (n->action_label[0] && pt_in_rect(ev.mx, ev.my, nx + 22, cy + 68, 128, 28)) {
                                char act[24]; snprintf(act, sizeof(act), "%s", n->action);
                                n->read = true;
                                g_notif_open = false;
                                exec_notif_action(act);
                                break;
                            }
                            cy += ch + 8;
                        }
                        continue;
                    }
                    g_notif_open = false;
                }

                /* 2. Start menu clicks */
                if (g_start_open && ev.btn == 1) {
                    if (is_103_ui()) {
                        int mw = 300, mh = MIN(440, sh - 60);
                        int mx0 = 8, my0 = sh - 52 - mh;
                        if (pt_in_rect(ev.mx, ev.my, mx0, my0, mw, mh)) {
                            int ty = my0 + 58, col = 0, row = 0, all_n = 0;
                            const NovaAppDef *all = state_all_apps(&all_n);
                            for (int i = 0; i < all_n; i++) {
                                if (!state_has_app(&g_state, all[i].id)) continue;
                                int bx = mx0 + 16 + col * 136, by = ty + row * 68;
                                if (pt_in_rect(ev.mx, ev.my, bx, by, 128, 60)) {
                                    g_start_open = false; ui_launch_app(all[i].id, NULL); handled = true; break;
                                }
                                col++; if (col >= 2) { col = 0; row++; }
                            }
                            int py = my0 + mh - 46;
                            if (!handled && pt_in_rect(ev.mx, ev.my, mx0 + 16, py, 86, 32)) {
                                g_start_open = false; ui_launch_app("settings", "about");
                            } else if (!handled && pt_in_rect(ev.mx, ev.my, mx0 + 112, py, 80, 32)) {
                                machine_reboot();
                            } else if (!handled && pt_in_rect(ev.mx, ev.my, mx0 + 202, py, 80, 32)) {
                                machine_poweroff();
                            }
                            continue;
                        }
                        g_start_open = false;
                    } else {
                        int mw = 500, mh = MIN(520, sh - 68);
                        int mx0 = 12, my0 = sh - 52 - mh;
                        if (pt_in_rect(ev.mx, ev.my, mx0, my0, mw, mh)) {
                            g_start_search.focused = pt_in_rect(ev.mx, ev.my, mx0 + 16, my0 + 56, mw - 32, 32);
                            if (g_start_admin_menu && g_start_sel_id[0]) {
                                int ay = my0 + mh - 92;
                                if (pt_in_rect(ev.mx, ev.my, mx0 + 202, ay + 4, 118, 28)) {
                                    g_start_open = false; g_start_admin_menu = false;
                                    ui_launch_app(g_start_sel_id, NULL);
                                    continue;
                                }
                                if (pt_in_rect(ev.mx, ev.my, mx0 + 326, ay + 4, 146, 28)) {
                                    static char admin_app_buf[32];
                                    snprintf(admin_app_buf, sizeof(admin_app_buf), "%s", g_start_sel_id);
                                    g_start_open = false; g_start_admin_menu = false;
                                    ui_request_uac(g_start_sel_lbl, "Run with Administrator privileges (system folder access)", uac_launch_admin_cb, admin_app_buf);
                                    continue;
                                }
                            }
                            int ty = my0 + 98, col = 0, row = 0, all_n = 0;
                            const NovaAppDef *all = state_all_apps(&all_n);
                            for (int i = 0; i < all_n; i++) {
                                if (!state_has_app(&g_state, all[i].id)) continue;
                                const char *lbl = state_app_name(&g_state, all[i].id, all[i].label);
                                if (g_start_search.len > 0) {
                                    bool m = false;
                                    for (int k = 0; lbl[k]; k++) {
                                        if (strncasecmp(lbl + k, g_start_search.buf, (size_t)g_start_search.len) == 0) { m = true; break; }
                                    }
                                    if (!m) continue;
                                }
                                int bx = mx0 + 16 + col * 156, by = ty + row * 48;
                                if (pt_in_rect(ev.mx, ev.my, bx, by, 148, 42)) {
                                    uint64_t now_c = timer_ms();
                                    if (strcmp(g_start_last_id, all[i].id) == 0 && (now_c - g_start_last_click_ms) <= 500ULL) {
                                        g_start_open = false; g_start_admin_menu = false;
                                        ui_launch_app(all[i].id, NULL);
                                    } else {
                                        snprintf(g_start_sel_id, sizeof(g_start_sel_id), "%s", all[i].id);
                                        snprintf(g_start_sel_lbl, sizeof(g_start_sel_lbl), "%s", lbl);
                                        snprintf(g_start_last_id, sizeof(g_start_last_id), "%s", all[i].id);
                                        g_start_last_click_ms = now_c;
                                        g_start_admin_menu = true;
                                    }
                                    handled = true; break;
                                }
                                col++; if (col >= 3) { col = 0; row++; }
                            }
                            int py = my0 + mh - 48;
                            if (!handled && pt_in_rect(ev.mx, ev.my, mx0 + 16, py, 94, 34)) {
                                g_start_open = false; ui_launch_app("settings", "about"); handled = true;
                            }
                            if (!handled && pt_in_rect(ev.mx, ev.my, mx0 + 118, py, 94, 34)) {
                                ui_lock_screen(); handled = true;
                            }
                            if (!handled && pt_in_rect(ev.mx, ev.my, mx0 + mw - 236, py, 104, 34)) {
                                machine_reboot();
                            }
                            if (!handled && pt_in_rect(ev.mx, ev.my, mx0 + mw - 122, py, 106, 34)) {
                                machine_poweroff();
                            }
                            continue;
                        }
                        g_start_open = false;
                    }
                }

                /* 2b. Calendar Flyout clicks */
                if (g_cal_open && ev.btn == 1) {
                    int cw = 300, ch = 310;
                    int cx = sw - cw - 12, cy = sh - 54 - ch;
                    if (pt_in_rect(ev.mx, ev.my, cx, cy, cw, ch)) {
                        if (pt_in_rect(ev.mx, ev.my, cx + 16, cy + ch - 46, 130, 32)) {
                            g_cal_open = false; ui_launch_app("settings", "time");
                        } else if (pt_in_rect(ev.mx, ev.my, cx + 154, cy + ch - 46, 130, 32)) {
                            ui_lock_screen();
                        }
                        continue;
                    }
                    g_cal_open = false;
                }

                /* 3. Desktop context menu clicks */
                if (g_ctx_open && ev.btn == 1) {
                    if (pt_in_rect(ev.mx, ev.my, g_ctx_x, g_ctx_y, 236, 318)) {
                        int idx = (ev.my - g_ctx_y - 6) / 34;
                        g_ctx_open = false;
                        if (idx == 0) ui_launch_app("files", NULL);
                        else if (idx == 1) {
                            NovaRtcTime ct; state_local_time(&g_state, &ct);
                            char nf[96];
                            snprintf(nf, sizeof(nf), "C:\\Desktop\\NewFolder_%02d%02d%02d", ct.hour, ct.minute, ct.second);
                            vfs_mkdir_p(nf);
                            ui_show_toast("Folder Created", nf, 3200);
                        } else if (idx == 2) {
                            NovaRtcTime ct; state_local_time(&g_state, &ct);
                            char nf[96];
                            snprintf(nf, sizeof(nf), "C:\\Desktop\\Note_%02d%02d%02d.txt", ct.hour, ct.minute, ct.second);
                            const char *hello = "Nova OS Note\n";
                            vfs_write_file(nf, hello, strlen(hello));
                            ui_show_toast("Text File Created", nf, 3200);
                        } else if (idx == 3) ui_launch_app("settings", "pers");
                        else if (idx == 4) {
                            snprintf(g_state.theme, 16, "%s", strcmp(g_state.theme, "dark") == 0 ? "light" : "dark");
                            state_save(&g_state);
                        } else if (idx == 5) ui_launch_app("sysmonitor", NULL);
                        else if (idx == 6) ui_launch_app("terminal", NULL);
                        else if (idx == 7) ui_trigger_prtsc();
                        else if (idx == 8) ui_lock_screen();
                        continue;
                    }
                    g_ctx_open = false;
                }

                /* 4. Activation notification click */
                if (g_act_banner && ev.btn == 1 && pt_in_rect(ev.mx, ev.my, sw - 370, sh - 138, 350, 74)) {
                    if (pt_in_rect(ev.mx, ev.my, sw - 46, sh - 134, 22, 22)) g_act_banner = false;
                    else ui_launch_app("settings", "activation");
                    continue;
                }

                /* 5. Top-down Window Hit Test */
                for (int zi = g_z_cnt - 1; zi >= 0; zi--) {
                    NovaWin *w = &g_wins[g_z_order[zi]];
                    if (!w->open || w->minimized) continue;
                    if (pt_in_rect(ev.mx, ev.my, w->x, w->y, w->w, w->h)) {
                        ui_focus_window(w);
                        if (ev.my < w->y + 38 && ev.btn == 1) {
                            int bx_cls = w->x + w->w - 38;
                            int bx_max = w->x + w->w - 76;
                            int bx_min = w->x + w->w - 114;
                            if (pt_in_rect(ev.mx, ev.my, bx_cls, w->y + 2, 34, 34)) {
                                ui_close_window(w);
                            } else if (pt_in_rect(ev.mx, ev.my, bx_max, w->y + 2, 34, 34)) {
                                if (w->maximized) {
                                    w->maximized = false;
                                    w->x = w->save_x; w->y = w->save_y; w->w = w->save_w; w->h = w->save_h;
                                } else {
                                    w->save_x = w->x; w->save_y = w->y; w->save_w = w->w; w->save_h = w->h;
                                    w->maximized = true; w->x = 0; w->y = 0; w->w = sw; w->h = sh - 48;
                                }
                            } else if (pt_in_rect(ev.mx, ev.my, bx_min, w->y + 2, 34, 34)) {
                                w->minimized = true;
                            } else if (!w->maximized) {
                                w->dragging = true;
                                w->drag_ox = ev.mx - w->x;
                                w->drag_oy = ev.my - w->y;
                            }
                        } else if (w->on_event) {
                            w->on_event(w, &ev, w->x, w->y + 38, w->w, w->h - 38);
                        }
                        handled = true;
                        break;
                    }
                }
                if (handled) continue;

                /* 6. Desktop Icons or Right-Click Context Menu (Double-Click to Open) */
                if (ev.btn == 1 && g_state.show_desktop_icons) {
                    int hit_di = -1;
                    for (int i = 0; i < g_dicon_cnt; i++) {
                        DeskIcon *di = &g_dicons[i];
                        if (pt_in_rect(ev.mx, ev.my, di->x, di->y, di->w, di->h)) {
                            hit_di = i; break;
                        }
                    }
                    if (hit_di >= 0) {
                        uint64_t now_d = timer_ms();
                        if (g_desk_last_idx == hit_di && (now_d - g_desk_last_ms) <= 500ULL) {
                            g_desk_sel = hit_di;
                            g_desk_last_idx = -1;
                            ui_launch_app(g_dicons[hit_di].id, NULL);
                        } else {
                            g_desk_sel = hit_di;
                            g_desk_last_idx = hit_di;
                            g_desk_last_ms = now_d;
                        }
                    } else {
                        g_desk_sel = -1;
                    }
                } else if (ev.btn == 2) {
                    g_ctx_open = true;
                    g_ctx_x = MIN(ev.mx, sw - 246);
                    g_ctx_y = MIN(ev.my, sh - 306);
                }
            }
        }

        /* Render frame at ~30-33 FPS (PIT ticks at 10ms) */
        uint64_t now = timer_ms();
        if (now - last_frame >= 30) {
            last_frame = now;
            int mx = 0, my = 0, mb = 0;
            input_get_mouse(&mx, &my, &mb);
            bool dark = (strcmp(g_state.theme, "dark") == 0);
            int sw = gfx_w(), sh = gfx_h();

            bool v103 = is_103_ui();

            /* 1. Wallpaper */
            if (v103) {
                gfx_draw_103_wallpaper(dark);
            } else {
                gfx_draw_wallpaper_preset(g_state.wallpaper_id, dark, active_accent());
            }

            if (g_locked) {
                /* -------- Nova OS 27600 Lock Screen -------- */
                int am = (g_state.aero_mode == 2 || !g_state.aero) ? 2 : 1;
                if (g_state.aero_mode == 2) gfx_blur_rect(0, 0, sw, sh, 0, 9);
                else if (g_state.aero_mode == 1) gfx_fill_rect_alpha(0, 0, sw, sh, 0x55000000U);
                (void)am;
                gfx_fill_rect_alpha(0, 0, sw, sh, dark ? 0x62060C1AU : 0x420B1730U);

                NovaRtcTime lrtc; state_local_time(&g_state, &lrtc);
                char big_t[16];
                snprintf(big_t, sizeof(big_t), "%02d:%02d", lrtc.hour, lrtc.minute);
                int btw = gfx_measure_text(FONT_22_BLD, big_t) * 2;
                gfx_draw_text_2x(FONT_22_BLD, (sw - btw) / 2, 74, 0xFFFFFFFFU, big_t);

                static const char *MONS[12] = {"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
                char dstr[64];
                const char *mn = (lrtc.month >= 1 && lrtc.month <= 12) ? MONS[lrtc.month - 1] : "Dec";
                snprintf(dstr, sizeof(dstr), "%s %02d, %04d  \xE2\x80\xA2  %s", mn, lrtc.day, lrtc.year, g_state.version_label);
                int dtw = gfx_measure_text(FONT_14_REG, dstr);
                gfx_draw_text(FONT_14_REG, (sw - dtw) / 2, 136, 0xFFE2E8F0U, dstr);

                /* Center Frosted Glass Sign-In Card */
                int cw = 360, ch = g_state.has_pin ? 248 : 196;
                int cx = (sw - cw) / 2, cy = sh / 2 - 48;
                gfx_draw_shadow(cx, cy, cw, ch, 18);
                gfx_fill_aero_panel(cx, cy, cw, ch, 18, 18, 0x9C0F172AU, g_state.aero_mode == 0 ? 1 : g_state.aero_mode);
                draw_aero_gloss(cx, cy, cw, 64, 18);
                gfx_stroke_round_rect(cx, cy, cw, ch, 18, 0x99FFFFFFU);

                /* User Avatar Badge + Username */
                gfx_fill_round_rect(sw / 2 - 30, cy + 20, 60, 60, 30, active_accent());
                char ini[4] = { g_state.username[0] ? g_state.username[0] : 'U', '\0', '\0', '\0' };
                if (ini[0] >= 'a' && ini[0] <= 'z') ini[0] -= 32;
                gfx_draw_text(FONT_22_BLD, sw / 2 - gfx_measure_text(FONT_22_BLD, ini) / 2, cy + 36, 0xFFFFFFFFU, ini);
                int utw = gfx_measure_text(FONT_14_BLD, g_state.username);
                gfx_draw_text(FONT_14_BLD, (sw - utw) / 2, cy + 88, 0xFFFFFFFFU, g_state.username);
                char pcl[64];
                snprintf(pcl, sizeof(pcl), "%s  \xE2\x80\xA2  %s",
                         g_state.pc_name[0] ? g_state.pc_name : "NOVA-PC",
                         g_state.has_pin ? "Passcode Protected" : "Quick Sign-In");
                int ptw = gfx_measure_text(FONT_12_REG, pcl);
                gfx_draw_text(FONT_12_REG, (sw - ptw) / 2, cy + 108, 0xFF94A3B8U, pcl);

                if (g_state.has_pin) {
                    ui_draw_input(&g_lock_pin_in, sw / 2 - 140, sh / 2 + 54, 214, 38, true);
                    ui_draw_button(sw / 2 + 82, sh / 2 + 54, 58, 38, g_lock_pin_in.password ? "Show" : "Hide", false, true, mx, my);
                    ui_draw_button(sw / 2 - 75, sh / 2 + 108, 150, 38, "Unlock", true, true, mx, my);
                    if (g_lock_err[0]) {
                        int ew = gfx_measure_text(FONT_12_REG, g_lock_err);
                        gfx_draw_text(FONT_12_REG, (sw - ew) / 2, sh / 2 + 154, 0xFFFCA5A5U, g_lock_err);
                    }
                } else {
                    ui_draw_button(sw / 2 - 95, cy + 132, 190, 40, "Click or Press Enter", true, true, mx, my);
                }

                /* Status & Power pills at bottom */
                char status_p[96];
                snprintf(status_p, sizeof(status_p), "%s  \xE2\x80\xA2  %d Notifications",
                         net_state()->dhcp_ok ? "Network Connected" : "Offline", ui_unread_notif_count());
                gfx_draw_text(FONT_12_REG, 22, sh - 42, 0xFFE2E8F0U, status_p);
                ui_draw_button(sw - 230, sh - 58, 100, 34, "Restart", false, true, mx, my);
                ui_draw_button(sw - 120, sh - 58, 100, 34, "Shut Down", true, true, mx, my);
                gfx_draw_cursor(mx, my);
                gfx_present();
                continue;
            }

            /* 2. Desktop icons */
            gfx_set_cursor(CURSOR_ARROW);
            if (g_state.show_desktop_icons) {
            for (int i = 0; i < g_dicon_cnt; i++) {
                DeskIcon *di = &g_dicons[i];
                if (i == g_desk_sel || pt_in_rect(mx, my, di->x, di->y, di->w, di->h)) {
                    gfx_fill_round_rect(di->x, di->y, di->w, di->h, 12, i == g_desk_sel ? 0x520078D4U : 0x38FFFFFFU);
                    gfx_stroke_round_rect(di->x, di->y, di->w, di->h, 12, i == g_desk_sel ? 0xCCFFFFFFU : 0x60FFFFFFU);
                }
                ui_draw_app_icon(di->id, di->x + (di->w - 56) / 2, di->y + 12, 56);
                int tw = gfx_measure_text(FONT_14_REG, di->label);
                int lx = di->x + (di->w - tw) / 2;
                if (lx < di->x + 4) lx = di->x + 4;
                gfx_clip_push(di->x + 2, di->y + 76, di->w - 4, 34);
                gfx_draw_text(FONT_14_REG, lx + 1, di->y + 82, dark ? 0xD8000000U : 0xC0FFFFFFU, di->label);
                gfx_draw_text(FONT_14_REG, lx, di->y + 81, dark ? 0xFFFFFFFFU : 0xFF000000U, di->label);
                gfx_clip_pop();
            }
            }

            /* 3. Windows bottom-to-top */
            for (int zi = 0; zi < g_z_cnt; zi++) {
                NovaWin *w = &g_wins[g_z_order[zi]];
                render_window(w, dark, mx, my, zi == g_z_cnt - 1);
            }

            /* 3b. Window Snap Overlay Preview */
            if (g_snap_preview > 0) {
                int sx = (g_snap_preview == 2) ? sw / 2 : 0;
                int sw_s = (g_snap_preview == 3) ? sw : (sw / 2);
                gfx_fill_round_rect(sx + 8, 8, sw_s - 16, sh - 64, 14, 0x38FFFFFFU);
                gfx_stroke_round_rect(sx + 8, 8, sw_s - 16, sh - 64, 14, active_accent());
            }

            /* 4. Activation watermark card */
            if (g_act_banner && !g_state.activated) {
                int ax = sw - 370, ay = sh - 138;
                int amode = (g_state.aero && g_state.aero_mode == 0) ? 1 : g_state.aero_mode;
                gfx_draw_shadow(ax, ay, 350, 74, 12);
                gfx_fill_aero_panel(ax, ay, 350, 74, 12, 12, g_state.aero ? (dark ? 0xBD141E30U : 0xC8FFFFFFU) : (dark ? 0xEE141E30U : 0xF5FFFFFFU), amode);
                if (g_state.aero) draw_aero_gloss(ax, ay, 350, 38, 12);
                gfx_stroke_round_rect(ax, ay, 350, 74, 12, g_state.aero ? 0xAAFFFFFFU : active_accent());
                gfx_draw_text(FONT_14_BLD, ax + 14, ay + 10, dark ? 0xFFF1F5F9U : 0xFF0F172AU,
                              v103 ? "Activate Nova OS 1.03" : "Activate Nova OS 2");
                char act_sub[96];
                snprintf(act_sub, sizeof(act_sub), "%s • Click here to activate in Settings.", g_state.build);
                gfx_draw_text(FONT_12_REG, ax + 14, ay + 34, 0xFF64748BU, act_sub);
                gfx_draw_text(FONT_14_BLD, ax + 328, ay + 8, 0xFF64748BU, "\xC3\x97");
            }

            /* 5. Interactive Toast Notification */
            if (g_toast_until > now && g_toast_msg[0]) {
                int tw = 400, th = g_toast_act_lbl[0] ? 114 : 74;
                int tx = sw - tw - 16, ty = 18;
                int amode = (g_state.aero && g_state.aero_mode == 0) ? 1 : g_state.aero_mode;
                gfx_draw_shadow(tx, ty, tw, th, 12);
                gfx_fill_aero_panel(tx, ty, tw, th, 12, 12, g_state.aero ? 0xCE0F172AU : 0xF50F172AU, amode);
                if (g_state.aero) draw_aero_gloss(tx, ty, tw, 40, 12);
                gfx_stroke_round_rect(tx, ty, tw, th, 12, g_toast_act_lbl[0] ? 0xFFF59E0BU : (g_state.aero ? 0x99FFFFFFU : 0xFF38BDF8U));
                gfx_draw_text(FONT_14_BLD, tx + 14, ty + 10, g_toast_act_lbl[0] ? 0xFFFBBF24U : 0xFF38BDF8U, g_toast_title);
                gfx_draw_text(FONT_14_BLD, tx + tw - 24, ty + 8, 0xFF94A3B8U, "\xC3\x97");
                draw_wrapped_text(FONT_12_REG, tx + 14, ty + 32, tw - 28, 17, 2, 0xFFF1F5F9U, g_toast_msg);
                if (g_toast_act_lbl[0]) {
                    ui_draw_button(tx + 14, ty + 76, 130, 28, g_toast_act_lbl, true, true, mx, my);
                }
            }

            /* 6. Taskbar (height 48): Solid, Aero Classic, or real Aero Blur */
            int amode_tb = (g_state.aero && g_state.aero_mode == 0) ? 1 : g_state.aero_mode;
            uint32_t tb_bg = g_state.aero
                ? (v103 ? (dark ? 0xAA0D2A58U : 0xA84EA8F8U) : (dark ? 0xA60B1324U : 0x9C9ED2FFU))
                : (v103 ? (dark ? 0xFF0D2A58U : 0xFF3B95ECU) : (dark ? 0xEA0B1324U : 0xE2F8FCFFU));
            gfx_fill_aero_panel(0, sh - 48, sw, 48, 0, 0, tb_bg, amode_tb);
            if (g_state.aero) {
                gfx_fill_rect_alpha(0, sh - 47, sw, 22, 0x38FFFFFFU);
                gfx_fill_rect_alpha(0, sh - 48, sw, 1, 0xA8FFFFFFU);
            } else {
                gfx_fill_rect(0, sh - 48, sw, 1, v103 ? 0xFF1D4ED8U : (dark ? 0xFF334155U : 0xFFCBD5E1U));
            }

            if (v103) {
                gfx_fill_round_rect(8, sh - 42, 36, 36, 6, g_state.aero ? 0xCC1D4ED8U : 0xFF1D4ED8U);
                if (g_state.aero) draw_aero_gloss(8, sh - 42, 36, 36, 6);
                gfx_draw_text(FONT_14_BLD, 20, sh - 34, 0xFF38BDF8U, "N");
            } else {
                const NovaImg *sb = gfx_start_btn(dark);
                if (pt_in_rect(mx, my, 8, sh - 44, 42, 40) || g_start_open)
                    gfx_fill_round_rect(8, sh - 44, 42, 40, 8, 0x380078D4U);
                if (sb) gfx_draw_img(sb, 11, sh - 42);
            }

            int tx = 58;
            for (int i = 0; i < UI_MAX_WINS; i++) {
                if (!g_wins[i].open) continue;
                bool is_top = (g_z_cnt > 0 && g_z_order[g_z_cnt - 1] == i && !g_wins[i].minimized);
                uint32_t pbg = g_state.aero
                    ? (is_top ? (dark ? 0xC4284878U : 0xC8FFFFFFU) : (dark ? 0x9C1A2538U : 0x98E2EEFCU))
                    : (v103
                        ? (is_top ? (dark ? 0xFF1E3A8AU : 0xFF93C5FDU) : (dark ? 0xFF132D5EU : 0xFF60A5FAU))
                        : (is_top ? (dark ? 0xFF283A56U : 0xFFFFFFFFU) : (dark ? 0xFF1A2538U : 0xFFE2EEFCU)));
                gfx_fill_round_rect(tx, sh - 42, 146, 36, 8, pbg);
                if (g_state.aero) {
                    draw_aero_gloss(tx, sh - 42, 146, 36, 8);
                    gfx_stroke_round_rect(tx, sh - 42, 146, 36, 8, 0x70FFFFFFU);
                }
                if (is_top) gfx_fill_rect(tx + 50, sh - 9, 46, 3, 0xFF0078D4U);
                ui_draw_app_icon(g_wins[i].app_id, tx + 6, sh - 38, 28);
                gfx_clip_push(tx + 38, sh - 40, 102, 32);
                gfx_draw_text(FONT_14_REG, tx + 38, sh - 32, (v103 && dark) ? 0xFFFFFFFFU : (dark ? 0xFFF1F5F9U : 0xFF0F172AU), g_wins[i].title);
                gfx_clip_pop();
                tx += 152;
            }

            /* Tray: Bell, Keyboard pill, Network status, Local Clock */
            char tstr[40]; const char *nstr = NULL;
            int ck_x, ck_w, net_x, kbl_x, bell_x;
            tray_layout(sw, tstr, sizeof(tstr), &nstr, &ck_x, &ck_w, &net_x, &kbl_x, &bell_x);

            int unread = ui_unread_notif_count();
            if (pt_in_rect(mx, my, bell_x, sh - 40, 34, 32) || g_notif_open)
                gfx_fill_round_rect(bell_x, sh - 40, 34, 32, 6, 0x330078D4U);
            gfx_draw_bell_icon(bell_x + 9, sh - 33, (v103 && !dark) ? 0xFF0F172AU : (dark ? 0xFFF1F5F9U : 0xFF1E293BU), unread);

            char kbl[8];
            snprintf(kbl, sizeof(kbl), "%s", input_active_layout());
            for (int k = 0; kbl[k]; k++) if (kbl[k] >= 'a' && kbl[k] <= 'z') kbl[k] -= 32;
            gfx_fill_round_rect(kbl_x, sh - 38, 42, 28, 6, v103 ? 0x44FFFFFFU : (dark ? 0xFF1E293BU : 0xFFE2E8F0U));
            gfx_draw_text(FONT_12_REG, kbl_x + 10, sh - 32, (v103 && dark) ? 0xFFFFFFFFU : (dark ? 0xFFF1F5F9U : 0xFF0F172AU), kbl);

            gfx_draw_text(FONT_12_REG, net_x, sh - 32, (v103 && dark) ? 0xFFFFFFFFU : (dark ? 0xFFCBD5E1U : 0xFF1E293BU), nstr);

            if (pt_in_rect(mx, my, ck_x, sh - 40, ck_w, 32))
                gfx_fill_round_rect(ck_x, sh - 40, ck_w, 32, 6, 0x330078D4U);
            gfx_draw_text(FONT_14_REG, ck_x + 6, sh - 33, (v103 && dark) ? 0xFFFFFFFFU : (dark ? 0xFFF1F5F9U : 0xFF0F172AU), tstr);

            /* 7. Start menu, Notification Center, Calendar Drawer, Context menu & Switcher */
            draw_start_menu(dark, mx, my);
            draw_notif_center(dark, mx, my);
            if (g_cal_open) {
                int cw = 300, ch = 310;
                int cx = sw - cw - 12, cy = sh - 54 - ch;
                uint32_t fg = dark ? 0xFFF1F5F9U : 0xFF0F172AU;
                int am = (g_state.aero && g_state.aero_mode == 0) ? 1 : g_state.aero_mode;
                gfx_draw_shadow(cx, cy, cw, ch, 14);
                gfx_fill_aero_panel(cx, cy, cw, ch, 14, 14, am ? (dark ? 0xB2111A2CU : 0xC4FFFFFFU) : (dark ? 0xF5111A2CU : 0xF8FFFFFFU), am);
                if (g_state.aero) draw_aero_gloss(cx, cy, cw, 44, 14);
                gfx_stroke_round_rect(cx, cy, cw, ch, 14, g_state.aero ? 0x99FFFFFFU : 0xFFCBD5E1U);
                NovaRtcTime ct; state_local_time(&g_state, &ct);
                char hdr[48]; snprintf(hdr, sizeof(hdr), "%04d-%02d-%02d  \xE2\x80\xA2  Quick Status", ct.year, ct.month, ct.day);
                gfx_draw_text(FONT_14_BLD, cx + 16, cy + 14, fg, hdr);
                /* Compact calendar grid with proper month-start weekday alignment */
                static const char *wd[7] = {"Su","Mo","Tu","We","Th","Fr","Sa"};
                static const int mdays[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
                int mo = (ct.month >= 1 && ct.month <= 12) ? ct.month : 12;
                int dim = mdays[mo - 1];
                if (mo == 2 && ((ct.year % 4 == 0 && ct.year % 100 != 0) || ct.year % 400 == 0)) dim = 29;
                int yy = (mo < 3) ? (ct.year - 1) : ct.year;
                static const int stbl[12] = {0,3,2,5,0,3,5,1,4,6,2,4};
                int first_wd = (yy + yy/4 - yy/100 + yy/400 + stbl[mo - 1] + 1) % 7;
                for (int d = 0; d < 7; d++) gfx_draw_text(FONT_12_REG, cx + 20 + d * 38, cy + 48, 0xFF64748BU, wd[d]);
                for (int day = 1; day <= dim; day++) {
                    int col = (day - 1 + first_wd) % 7, row = (day - 1 + first_wd) / 7;
                    int dx = cx + 18 + col * 38, dy = cy + 68 + row * 24;
                    if (day == ct.day) gfx_fill_round_rect(dx - 4, dy - 3, 28, 22, 6, active_accent());
                    char ds[4]; snprintf(ds, sizeof(ds), "%d", day);
                    gfx_draw_text(FONT_12_REG, dx, dy, day == ct.day ? 0xFFFFFFFFU : fg, ds);
                }
                char mem_s[64];
                snprintf(mem_s, sizeof(mem_s), "Heap Free: %llu MB | Aero: %s",
                         (unsigned long long)(heap_free_bytes() >> 20),
                         g_state.aero_mode == 2 ? "Blur" : (g_state.aero_mode == 1 ? "Classic" : "Off"));
                gfx_draw_text(FONT_12_REG, cx + 16, cy + ch - 70, 0xFF64748BU, mem_s);
                ui_draw_button(cx + 16, cy + ch - 46, 130, 32, "Time Settings", false, dark, mx, my);
                ui_draw_button(cx + 154, cy + ch - 46, 130, 32, "Lock Screen", true, dark, mx, my);
            }
            if (g_switcher_open && now > g_switcher_until) g_switcher_open = false;
            if (g_switcher_open && g_z_cnt > 0) {
                int sw_w = MIN(520, MAX(240, g_z_cnt * 130 + 28)), sw_h = 108;
                int sx = (sw - sw_w) / 2, sy = (sh - sw_h) / 2;
                gfx_draw_shadow(sx, sy, sw_w, sw_h, 14);
                gfx_fill_aero_panel(sx, sy, sw_w, sw_h, 14, 14, dark ? 0xC00F172AU : 0xD0FFFFFFU, g_state.aero_mode == 0 ? 1 : g_state.aero_mode);
                gfx_stroke_round_rect(sx, sy, sw_w, sw_h, 14, active_accent());
                gfx_draw_text(FONT_12_REG, sx + 14, sy + 10, 0xFF64748BU, "Window Switcher (Ctrl+Tab)");
                for (int i = 0; i < g_z_cnt && i < 4; i++) {
                    NovaWin *wn = &g_wins[g_z_order[i]];
                    int px = sx + 14 + i * 124;
                    bool sel = (i == g_switcher_idx);
                    gfx_fill_round_rect(px, sy + 34, 116, 60, 8, sel ? active_accent() : 0x3364748BU);
                    ui_draw_app_icon(wn->app_id, px + 44, sy + 40, 28);
                    gfx_clip_push(px + 4, sy + 72, 108, 18);
                    gfx_draw_text(FONT_12_REG, px + 6, sy + 72, sel ? 0xFFFFFFFFU : (dark ? 0xFFF1F5F9U : 0xFF0F172AU), wn->title);
                    gfx_clip_pop();
                }
            }
            if (g_ctx_open) {
                int am = (g_state.aero && g_state.aero_mode == 0) ? 1 : g_state.aero_mode;
                gfx_fill_aero_panel(g_ctx_x, g_ctx_y, 236, 318, 10, 10, dark ? 0xD81E293BU : 0xE2FFFFFFU, am);
                gfx_stroke_round_rect(g_ctx_x, g_ctx_y, 236, 318, 10, 0xFF94A3B8U);
                static const char *items[9] = {
                    "Open File Explorer", "New Folder on Desktop", "New Text File on Desktop",
                    "Personalize & Wallpapers", "Toggle Dark / Light (F9)", "Open Task Manager",
                    "Open Terminal (Ctrl+T)", "Take Screenshot (PrtSc)", "Lock Screen (Ctrl+L)"
                };
                for (int k = 0; k < 9; k++) {
                    int iy = g_ctx_y + 6 + k * 34;
                    if (pt_in_rect(mx, my, g_ctx_x + 4, iy, 228, 30))
                        gfx_fill_round_rect(g_ctx_x + 4, iy, 228, 30, 6, 0x330078D4U);
                    gfx_draw_text(FONT_14_REG, g_ctx_x + 14, iy + 6, dark ? 0xFFF1F5F9U : 0xFF0F172AU, items[k]);
                }
            }

            /* 7b. UAC Elevation Prompt Modal */
            if (g_uac_open) {
                gfx_fill_rect_alpha(0, 0, sw, sh, 0x7A000000U);
                int uw = 440, uh = 210, ux = (sw - uw) / 2, uy = (sh - uh) / 2;
                gfx_draw_shadow(ux, uy, uw, uh, 14);
                gfx_fill_round_rect(ux, uy, uw, uh, 12, dark ? 0xFF1E293BU : 0xFFFFFFFFU);
                gfx_fill_round_rect_ex(ux, uy, uw, 42, 12, 0, 0xFF0078D4U);
                gfx_stroke_round_rect(ux, uy, uw, uh, 12, 0xFF0078D4U);
                gfx_draw_text(FONT_14_BLD, ux + 16, uy + 13, 0xFFFFFFFFU, "User Account Control");
                uint32_t ufg = dark ? 0xFFF8FAFCU : 0xFF0F172AU;
                uint32_t usub = dark ? 0xFF94A3B8U : 0xFF475569U;
                gfx_draw_text(FONT_14_BLD, ux + 18, uy + 58, ufg, "Do you want to allow this app to make");
                gfx_draw_text(FONT_14_BLD, ux + 18, uy + 78, ufg, "changes to your device?");
                char uapp[96]; snprintf(uapp, sizeof(uapp), "App: %s", g_uac_app);
                gfx_draw_text(FONT_12_REG, ux + 18, uy + 108, 0xFF0284C7U, uapp);
                gfx_clip_push(ux + 18, uy + 126, uw - 36, 22);
                gfx_draw_text(FONT_12_REG, ux + 18, uy + 128, usub, g_uac_detail);
                gfx_clip_pop();
                ui_draw_button(ux + uw - 236, uy + uh - 52, 106, 36, "Yes (Allow)", true, dark, mx, my);
                ui_draw_button(ux + uw - 122, uy + uh - 52, 104, 36, "No (Cancel)", false, dark, mx, my);
            }

            /* 8. Floating Drag & Drop pill + Mouse cursor + flush */
            if (g_drag_file.active) {
                char dlbl[96]; snprintf(dlbl, sizeof(dlbl), "Drop: %s", g_drag_file.name);
                int dw = gfx_measure_text(FONT_12_REG, dlbl) + 20;
                gfx_fill_round_rect(mx + 14, my + 12, dw, 26, 8, 0xE60078D4U);
                gfx_stroke_round_rect(mx + 14, my + 12, dw, 26, 8, 0xFFFFFFFFU);
                gfx_draw_text(FONT_12_REG, mx + 24, my + 18, 0xFFFFFFFFU, dlbl);
            }
            gfx_draw_cursor(mx, my);
            gfx_present();
        } else {
            cpu_hlt();
        }
    }
}
