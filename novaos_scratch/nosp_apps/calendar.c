#include "nosp_sdk.h"

typedef struct {
    int year;
    int month;
    int sel_day;
    int today_y, today_m, today_d;
    char note[96];
    char status[64];
} CalApp;

static CalApp *g_cal = NULL;
static const char *MONS[12] = {"January","February","March","April","May","June","July","August","September","October","November","December"};
static const int MDAYS[12] = {31,28,31,30,31,30,31,31,30,31,30,31};

static int days_in_mo(int y, int m) {
    int d = MDAYS[(m - 1) % 12];
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) d = 29;
    return d;
}

static int weekday_of(int y, int m, int d) {
    static const int t[12] = {0,3,2,5,0,3,5,1,4,6,2,4};
    if (m < 3) y--;
    return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
}

static void cal_load_note(CalApp *c) {
    c->note[0] = '\0';
    uint8_t *dat = NULL; size_t sz = 0;
    if (!g_api->vfs_read_fn("C:\\Documents\\Calendar.txt", &dat, &sz) || !dat) return;
    char key[24], b[12];
    i_toa(c->year, b, sizeof(b)); s_copy(key, b, sizeof(key)); s_cat(key, "-", sizeof(key));
    i_toa(c->month, b, sizeof(b)); s_cat(key, b, sizeof(key)); s_cat(key, "-", sizeof(key));
    i_toa(c->sel_day, b, sizeof(b)); s_cat(key, b, sizeof(key)); s_cat(key, "=", sizeof(key));
    size_t kl = s_len(key), p = 0;
    while (p < sz) {
        size_t ls = p;
        while (p < sz && dat[p] != '\n') p++;
        if (p - ls > kl && memcmp(dat + ls, key, kl) == 0) {
            size_t take = p - ls - kl;
            if (take >= sizeof(c->note)) take = sizeof(c->note) - 1;
            m_cpy(c->note, dat + ls + kl, take);
            c->note[take] = '\0';
            break;
        }
        if (p < sz) p++;
    }
    g_api->free_fn(dat);
}

static void cal_save_note(CalApp *c) {
    g_api->vfs_mkdir_fn("C:\\Documents");
    char key[24], b[12];
    i_toa(c->year, b, sizeof(b)); s_copy(key, b, sizeof(key)); s_cat(key, "-", sizeof(key));
    i_toa(c->month, b, sizeof(b)); s_cat(key, b, sizeof(key)); s_cat(key, "-", sizeof(key));
    i_toa(c->sel_day, b, sizeof(b)); s_cat(key, b, sizeof(key)); s_cat(key, "=", sizeof(key));
    char *out = (char *)g_api->malloc_fn(4096);
    if (!out) return;
    out[0] = '\0';
    uint8_t *dat = NULL; size_t sz = 0;
    if (g_api->vfs_read_fn("C:\\Documents\\Calendar.txt", &dat, &sz) && dat) {
        size_t p = 0, kl = s_len(key);
        while (p < sz) {
            size_t ls = p;
            while (p < sz && dat[p] != '\n') p++;
            if (!(p - ls >= kl && memcmp(dat + ls, key, kl) == 0)) {
                size_t cur = s_len(out), ln = p - ls;
                if (cur + ln + 2 < 3900) { m_cpy(out + cur, dat + ls, ln); out[cur + ln] = '\n'; out[cur + ln + 1] = '\0'; }
            }
            if (p < sz) p++;
        }
        g_api->free_fn(dat);
    }
    if (c->note[0]) { s_cat(out, key, 4090); s_cat(out, c->note, 4090); s_cat(out, "\n", 4090); }
    g_api->vfs_write_fn("C:\\Documents\\Calendar.txt", out, s_len(out));
    g_api->free_fn(out);
    s_copy(c->status, "Reminder saved to C:\\Documents\\Calendar.txt", sizeof(c->status));
}

static void cal_render(void *win, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    CalApp *c = g_cal; if (!c) return;
    bool dk = g_api->is_dark_fn();
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);

    char hdr[48], yb[12];
    s_copy(hdr, MONS[(c->month - 1) % 12], sizeof(hdr));
    s_cat(hdr, " ", sizeof(hdr));
    i_toa(c->year, yb, sizeof(yb)); s_cat(hdr, yb, sizeof(hdr));
    g_api->draw_text_fn(F22_BLD, bx + 20, by + 16, dk ? C_TXT_DK : C_TXT_LT, hdr);
    g_api->draw_button_fn(bx + bw - 144, by + 14, 58, 30, "< Prev", false, mx, my);
    g_api->draw_button_fn(bx + bw - 78, by + 14, 58, 30, "Next >", false, mx, my);

    static const char *WD[7] = {"Su","Mo","Tu","We","Th","Fr","Sa"};
    for (int d = 0; d < 7; d++) g_api->draw_text_fn(F12_REG, bx + 32 + d * 56, by + 62, dk ? 0xFF94A3B8U : 0xFF64748BU, WD[d]);

    int first = weekday_of(c->year, c->month, 1);
    int dim = days_in_mo(c->year, c->month);
    for (int day = 1; day <= dim; day++) {
        int col = (day - 1 + first) % 7, row = (day - 1 + first) / 7;
        int x = bx + 20 + col * 56, y = by + 84 + row * 38;
        bool is_sel = (day == c->sel_day);
        bool is_tod = (day == c->today_d && c->month == c->today_m && c->year == c->today_y);
        uint32_t bg = is_sel ? 0xFF0078D4U : (is_tod ? 0xFF16A34AU : (dk ? 0xFF1E293BU : 0xFFF1F5F9U));
        g_api->fill_rrect_fn(x, y, 48, 32, 7, bg);
        char ds[8]; i_toa(day, ds, sizeof(ds));
        g_api->draw_text_fn(F14_REG, x + 14, y + 7, (is_sel || is_tod) ? 0xFFFFFFFFU : (dk ? C_TXT_DK : C_TXT_LT), ds);
    }

    int ny = by + 324;
    g_api->fill_rrect_fn(bx + 18, ny, bw - 118, 34, 6, dk ? 0xFF1E293BU : 0xFFFFFFFFU);
    g_api->draw_text_fn(F14_REG, bx + 26, ny + 8, c->note[0] ? (dk ? C_TXT_DK : C_TXT_LT) : 0xFF94A3B8U,
                        c->note[0] ? c->note : "Type reminder note for selected date...");
    g_api->draw_button_fn(bx + bw - 92, ny, 74, 34, "Save", true, mx, my);
    if (c->status[0]) g_api->draw_text_fn(F12_REG, bx + 20, ny + 42, 0xFF16A34AU, c->status);
}

static void cal_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    CalApp *c = g_cal; if (!c) return;
    if (ev->type == EV_KEY_DOWN) {
        size_t l = s_len(c->note);
        if (ev->ch == '\n') cal_save_note(c);
        else if (ev->ch == '\b') { if (l > 0) c->note[l - 1] = '\0'; }
        else if (ev->ch >= 32 && ev->ch < 127 && l + 1 < sizeof(c->note)) { c->note[l] = ev->ch; c->note[l + 1] = '\0'; }
        return;
    }
    if (ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;
    if (pt_in(ev->mx, ev->my, bx + bw - 144, by + 14, 58, 30)) {
        if (--c->month < 1) { c->month = 12; c->year--; }
        cal_load_note(c);
    } else if (pt_in(ev->mx, ev->my, bx + bw - 78, by + 14, 58, 30)) {
        if (++c->month > 12) { c->month = 1; c->year++; }
        cal_load_note(c);
    } else if (pt_in(ev->mx, ev->my, bx + bw - 92, by + 324, 74, 34)) {
        cal_save_note(c);
    } else {
        int first = weekday_of(c->year, c->month, 1);
        int dim = days_in_mo(c->year, c->month);
        for (int day = 1; day <= dim; day++) {
            int col = (day - 1 + first) % 7, row = (day - 1 + first) / 7;
            if (pt_in(ev->mx, ev->my, bx + 20 + col * 56, by + 84 + row * 38, 48, 32)) {
                c->sel_day = day; cal_load_note(c); c->status[0] = '\0'; return;
            }
        }
    }
}

static void cal_close(void *win) { (void)win; if (g_cal) { g_api->free_fn(g_cal); g_cal = NULL; } }

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_cal = (CalApp *)api->malloc_fn(sizeof(CalApp));
    m_set(g_cal, 0, sizeof(CalApp));
    int y = 2026, mo = 12, d = 9, h = 0, mi = 0, s = 0;
    if (api->rtc_fn) api->rtc_fn(&y, &mo, &d, &h, &mi, &s);
    g_cal->year = g_cal->today_y = (y >= 2020) ? y : 2026;
    g_cal->month = g_cal->today_m = (mo >= 1 && mo <= 12) ? mo : 12;
    g_cal->sel_day = g_cal->today_d = (d >= 1 && d <= 31) ? d : 9;
    cal_load_note(g_cal);
    api->win_create_fn("calendar", "Calendar (.NOSP)", 430, 400, g_cal, cal_render, cal_ev, cal_close);
}
