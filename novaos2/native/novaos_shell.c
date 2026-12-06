#define _GNU_SOURCE
#include "novaos_core.h"

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <gdk/gdkx.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

typedef struct {
    char id[32];
    char label[48];
    GdkPixbuf *icon;
    int x, y, w, h;
} DeskIconItem;

typedef struct {
    Window xid;
    char title[128];
    bool active;
} WinTaskItem;

typedef struct {
    NovaState st;
    time_t last_state_mtime;
    int sw, sh;

    GtkWidget *desk_win;
    GtkWidget *desk_da;
    GdkPixbuf *wp_pix;
    DeskIconItem desk_icons[48];
    int desk_icon_cnt;
    int hover_idx;

    GtkWidget *bar_win;
    GtkWidget *start_img;
    GtkWidget *task_box;
    GtkWidget *net_btn;
    GtkWidget *clock_lbl;

    GtkWidget *start_win;
    GtkWidget *start_search;
    GtkWidget *start_grid;
    GtkWidget *start_user_lbl;

    GtkWidget *toast_win;
    GtkWidget *net_win;

    WinTaskItem prev_tasks[32];
    int prev_task_cnt;
    Window prev_active;
} ShellCtx;

static ShellCtx g_sh;
static volatile sig_atomic_t g_reload_req = 0;

static void on_sigusr1(int sig) {
    (void)sig;
    g_reload_req = 1;
}

static void apply_shell_css(ShellCtx *s) {
    static GtkCssProvider *cp = NULL;
    bool dark = strcmp(s->st.theme, "dark") == 0;
    const char *bar_bg = dark ? "#16447D" : "#5CB3FF";
    const char *bar_fg = dark ? "#FFFFFF" : "#000000";
    const char *task_bg = dark ? "rgba(255,255,255,0.16)" : "rgba(255,255,255,0.42)";
    const char *task_act = dark ? "rgba(255,255,255,0.34)" : "rgba(255,255,255,0.85)";
    const char *card_bg = dark ? "#0B1220" : "#FFFFFF";
    const char *card_fg = dark ? "#F1F5F9" : "#0F172A";

    char css[2048];
    snprintf(css, sizeof(css),
        ".nova-taskbar { background: %s; color: %s; }\n"
        ".nova-start-btn { background: transparent; border: none; padding: 0 8px; box-shadow: none; }\n"
        ".nova-task-btn { background: %s; color: %s; border: none; border-radius: 8px; padding: 6px 14px; font-weight: bold; font-size: 14px; }\n"
        ".nova-task-btn.active { background: %s; }\n"
        ".nova-tray-btn { background: transparent; color: %s; border: none; font-size: 14px; font-weight: bold; padding: 4px 10px; box-shadow: none; }\n"
        ".nova-clock-lbl { color: %s; font-size: 15px; font-weight: bold; }\n"
        ".nova-start-search { border-radius: 18px; padding: 6px 14px; background: rgba(255,255,255,0.9); color: #0F172A; font-size: 14px; }\n"
        ".nova-start-tile { background: rgba(255,255,255,0.22); color: %s; border-radius: 12px; border: none; padding: 6px; }\n"
        ".nova-start-tile:hover { background: rgba(255,255,255,0.38); }\n"
        ".nova-start-title { color: %s; font-size: 28px; }\n"
        ".nova-start-sub { color: %s; font-size: 20px; }\n"
        ".nova-start-badge { background: rgba(255,255,255,0.24); color: %s; border-radius: 99px; padding: 3px 12px; font-weight: bold; font-size: 13px; }\n"
        ".nova-pwr-btn { background: transparent; color: %s; border: none; border-radius: 24px; font-size: 22px; min-width: 48px; min-height: 48px; }\n"
        ".nova-pwr-btn:hover { background: rgba(255,255,255,0.25); }\n"
        ".nova-toast-box { background: %s; color: %s; border: 2px solid #2563EB; border-radius: 14px; padding: 12px 14px; }\n",
        bar_bg, bar_fg, task_bg, bar_fg, task_act, bar_fg, bar_fg,
        bar_fg, bar_fg, bar_fg, bar_fg, bar_fg, card_bg, card_fg
    );
    if (!cp) {
        cp = gtk_css_provider_new();
        gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),
            GTK_STYLE_PROVIDER(cp), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    }
    gtk_css_provider_load_from_data(cp, css, -1, NULL);
}

static void reload_wallpaper(ShellCtx *s) {
    if (s->wp_pix) { g_object_unref(s->wp_pix); s->wp_pix = NULL; }
    char path[768] = {0};
    if (s->st.wallpaper[0]) {
        if (s->st.wallpaper[0] == '/') snprintf(path, sizeof(path), "%s", s->st.wallpaper);
        else snprintf(path, sizeof(path), "%s/%s", novaos_storage_dir(), s->st.wallpaper);
        if (!g_file_test(path, G_FILE_TEST_EXISTS)) path[0] = '\0';
    }
    if (!path[0]) {
        bool dark = strcmp(s->st.theme, "dark") == 0;
        novaos_asset_path(path, sizeof(path), dark ? "wp_dark.jpg" : "wp_light.jpg");
    }
    GdkPixbuf *raw = gdk_pixbuf_new_from_file(path, NULL);
    if (raw) {
        s->wp_pix = gdk_pixbuf_scale_simple(raw, s->sw, s->sh, GDK_INTERP_BILINEAR);
        g_object_unref(raw);
    }
}

static void rebuild_desktop_icons(ShellCtx *s) {
    for (int i = 0; i < s->desk_icon_cnt; i++) {
        if (s->desk_icons[i].icon) g_object_unref(s->desk_icons[i].icon);
    }
    s->desk_icon_cnt = 0;
    int all_n = 0;
    const NovaAppDef *all = novaos_all_apps(&all_n);
    int col = 0, row = 0;
    int max_rows = (s->sh - 130) / 136;
    if (max_rows < 3) max_rows = 3;
    if (max_rows > 5) max_rows = 5;

    for (int i = 0; i < all_n && s->desk_icon_cnt < 48; i++) {
        if (!novaos_state_has_app(&s->st, all[i].id)) continue;
        DeskIconItem *it = &s->desk_icons[s->desk_icon_cnt];
        snprintf(it->id, sizeof(it->id), "%s", all[i].id);
        snprintf(it->label, sizeof(it->label), "%s", novaos_app_name(&s->st, all[i].id, all[i].label));
        it->icon = novaos_load_app_icon(all[i].id, 72);
        it->x = 18 + col * 168;
        it->y = 34 + row * 136;
        it->w = 148;
        it->h = 118;
        s->desk_icon_cnt++;
        row++;
        if (row >= max_rows) { row = 0; col++; }
    }
}

static void on_tile_click(GtkButton *b, gpointer data) {
    (void)b;
    const char *id = (const char *)data;
    gtk_widget_hide(g_sh.start_win);
    novaos_launch_app(id, NULL);
}

static void rebuild_start_tiles(ShellCtx *s, const char *filter) {
    GList *ch = gtk_container_get_children(GTK_CONTAINER(s->start_grid));
    for (GList *it = ch; it; it = it->next) gtk_widget_destroy(GTK_WIDGET(it->data));
    g_list_free(ch);

    int all_n = 0;
    const NovaAppDef *all = novaos_all_apps(&all_n);
    char q[128] = {0};
    if (filter) { snprintf(q, sizeof(q), "%s", filter); g_strstrip(q); }

    int grid_idx = 0;
    for (int i = 0; i < all_n; i++) {
        if (!novaos_state_has_app(&s->st, all[i].id)) continue;
        const char *albl = novaos_app_name(&s->st, all[i].id, all[i].label);
        if (q[0] && !strcasestr(albl, q) && !strcasestr(all[i].label, q) && !strcasestr(all[i].id, q)) continue;

        GtkWidget *btn = gtk_button_new();
        gtk_widget_set_size_request(btn, 146, 126);
        gtk_style_context_add_class(gtk_widget_get_style_context(btn), "nova-start-tile");
        GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
        gtk_widget_set_valign(box, GTK_ALIGN_CENTER);
        GdkPixbuf *pb = novaos_load_app_icon(all[i].id, 62);
        if (pb) { gtk_box_pack_start(GTK_BOX(box), gtk_image_new_from_pixbuf(pb), FALSE, FALSE, 0); g_object_unref(pb); }
        GtkWidget *lbl = gtk_label_new(albl);
        gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
        gtk_label_set_justify(GTK_LABEL(lbl), GTK_JUSTIFY_CENTER);
        gtk_box_pack_start(GTK_BOX(box), lbl, FALSE, FALSE, 0);
        gtk_container_add(GTK_CONTAINER(btn), box);
        g_signal_connect(btn, "clicked", G_CALLBACK(on_tile_click), (gpointer)all[i].id);

        gtk_grid_attach(GTK_GRID(s->start_grid), btn, grid_idx % 2, grid_idx / 2, 1, 1);
        grid_idx++;
    }
    gtk_widget_show_all(s->start_grid);
}

static void reload_all_state(ShellCtx *s) {
    novaos_state_load(&s->st);
    novaos_ui_init_theme(&s->st);
    apply_shell_css(s);
    reload_wallpaper(s);
    rebuild_desktop_icons(s);
    char sb[512];
    bool dark = strcmp(s->st.theme, "dark") == 0;
    novaos_asset_path(sb, sizeof(sb), dark ? "start_btn_dark.png" : "start_btn_light.png");
    GdkPixbuf *spb = gdk_pixbuf_new_from_file_at_size(sb, 54, 54, NULL);
    if (spb && s->start_img) { gtk_image_set_from_pixbuf(GTK_IMAGE(s->start_img), spb); g_object_unref(spb); }

    char ubadge[96];
    snprintf(ubadge, sizeof(ubadge), "%s: %s", novaos_tr(&s->st, "user_prefix"), s->st.username);
    novaos_apply_keyboard(s->st.keyboard_layout, s->st.keyboard_layout_2);
    if (s->start_user_lbl) gtk_label_set_text(GTK_LABEL(s->start_user_lbl), ubadge);
    if (s->start_search) rebuild_start_tiles(s, gtk_entry_get_text(GTK_ENTRY(s->start_search)));
    if (s->desk_da) gtk_widget_queue_draw(s->desk_da);
    if (s->start_win) gtk_widget_queue_draw(s->start_win);
    if (s->toast_win) {
        if (s->st.activated) gtk_widget_hide(s->toast_win);
    }
}

/* Desktop Drawing & Interaction */
static gboolean on_desk_draw(GtkWidget *w, cairo_t *cr, gpointer data) {
    (void)w;
    ShellCtx *s = (ShellCtx *)data;
    if (s->wp_pix) {
        gdk_cairo_set_source_pixbuf(cr, s->wp_pix, 0, 0);
        cairo_paint(cr);
    } else {
        cairo_set_source_rgb(cr, 0.12, 0.45, 0.78);
        cairo_paint(cr);
    }

    bool dark = strcmp(s->st.theme, "dark") == 0;
    PangoLayout *lay = pango_cairo_create_layout(cr);
    PangoFontDescription *fd = pango_font_description_from_string("Segoe UI 13");
    pango_layout_set_font_description(lay, fd);
    pango_layout_set_alignment(lay, PANGO_ALIGN_CENTER);
    pango_layout_set_width(lay, 140 * PANGO_SCALE);

    for (int i = 0; i < s->desk_icon_cnt; i++) {
        DeskIconItem *it = &s->desk_icons[i];
        if (i == s->hover_idx) {
            cairo_set_source_rgba(cr, 1, 1, 1, 0.24);
            cairo_new_sub_path(cr);
            double r = 12, x = it->x, y = it->y, bw = it->w, bh = it->h;
            cairo_arc(cr, x + bw - r, y + r, r, -G_PI / 2, 0);
            cairo_arc(cr, x + bw - r, y + bh - r, r, 0, G_PI / 2);
            cairo_arc(cr, x + r, y + bh - r, r, G_PI / 2, G_PI);
            cairo_arc(cr, x + r, y + r, r, G_PI, 3 * G_PI / 2);
            cairo_close_path(cr);
            cairo_fill(cr);
        }
        if (it->icon) {
            gdk_cairo_set_source_pixbuf(cr, it->icon, it->x + (it->w - 72) / 2.0, it->y + 8);
            cairo_paint(cr);
        }
        pango_layout_set_text(lay, it->label, -1);
        /* Text shadow */
        cairo_set_source_rgba(cr, dark ? 0 : 1, dark ? 0 : 1, dark ? 0 : 1, dark ? 0.85 : 0.75);
        cairo_move_to(cr, it->x + 5, it->y + 88);
        pango_cairo_show_layout(cr, lay);

        cairo_set_source_rgb(cr, dark ? 1.0 : 0.0, dark ? 1.0 : 0.0, dark ? 1.0 : 0.0);
        cairo_move_to(cr, it->x + 4, it->y + 87);
        pango_cairo_show_layout(cr, lay);
    }
    pango_font_description_free(fd);
    g_object_unref(lay);
    return FALSE;
}

static int hit_desk_icon(ShellCtx *s, double x, double y) {
    for (int i = 0; i < s->desk_icon_cnt; i++) {
        DeskIconItem *it = &s->desk_icons[i];
        if (x >= it->x && x <= it->x + it->w && y >= it->y && y <= it->y + it->h) return i;
    }
    return -1;
}

static gboolean on_desk_motion(GtkWidget *w, GdkEventMotion *ev, gpointer data) {
    (void)w;
    ShellCtx *s = (ShellCtx *)data;
    int hi = hit_desk_icon(s, ev->x, ev->y);
    if (hi != s->hover_idx) {
        s->hover_idx = hi;
        gtk_widget_queue_draw(s->desk_da);
    }
    return FALSE;
}

static void on_ctx_theme(GtkMenuItem *mi, gpointer data) {
    (void)mi; ShellCtx *s = (ShellCtx *)data;
    snprintf(s->st.theme, sizeof(s->st.theme), "%s", strcmp(s->st.theme, "dark") == 0 ? "light" : "dark");
    novaos_state_save(&s->st);
    reload_all_state(s);
}
static void on_ctx_newfile(GtkMenuItem *mi, gpointer data) {
    (void)mi; (void)data;
    char p[600];
    snprintf(p, sizeof(p), "%s/Desktop/New_Document_%ld.txt", novaos_storage_dir(), (long)time(NULL));
    g_file_set_contents(p, "Created on Nova OS 2.00 Beta 5 Desktop.\n", -1, NULL);
    novaos_launch_app("notepad", p);
}
static void on_ctx_open(GtkMenuItem *mi, gpointer data) {
    (void)mi;
    const char *spec = (const char *)data;
    if (strcmp(spec, "settings:personalization") == 0) novaos_launch_app("settings", "personalization");
    else if (strcmp(spec, "settings:screen") == 0) novaos_launch_app("settings", "screen");
    else if (strcmp(spec, "terminal") == 0) novaos_launch_app("terminal", NULL);
}

static gboolean on_desk_press(GtkWidget *w, GdkEventButton *ev, gpointer data) {
    (void)w;
    ShellCtx *s = (ShellCtx *)data;
    if (gtk_widget_get_visible(s->start_win)) gtk_widget_hide(s->start_win);
    if (gtk_widget_get_visible(s->net_win)) gtk_widget_hide(s->net_win);

    if (ev->button == 1) {
        int hi = hit_desk_icon(s, ev->x, ev->y);
        if (hi >= 0) novaos_launch_app(s->desk_icons[hi].id, NULL);
        return TRUE;
    }
    if (ev->button == 3) {
        GtkWidget *menu = gtk_menu_new();
        GtkWidget *m1 = gtk_menu_item_new_with_label(novaos_tr(&s->st, "ctx_files"));
        GtkWidget *m2 = gtk_menu_item_new_with_label(novaos_tr(&s->st, "ctx_term"));
        GtkWidget *m3 = gtk_menu_item_new_with_label(novaos_tr(&s->st, "ctx_disp"));
        GtkWidget *m4 = gtk_menu_item_new_with_label(novaos_tr(&s->st, "ctx_bg"));
        GtkWidget *m5 = gtk_menu_item_new_with_label(novaos_tr(&s->st, "theme_dark"));
        g_signal_connect(m1, "activate", G_CALLBACK(on_ctx_open), "files");
        g_signal_connect(m2, "activate", G_CALLBACK(on_ctx_open), "terminal");
        g_signal_connect(m3, "activate", G_CALLBACK(on_ctx_open), "settings:screen");
        g_signal_connect(m4, "activate", G_CALLBACK(on_ctx_open), "settings:personalization");
        g_signal_connect(m5, "activate", G_CALLBACK(on_ctx_theme), s);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), m1);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), m2);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), m3);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), m4);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), m5);
        gtk_widget_show_all(menu);
        gtk_menu_popup_at_pointer(GTK_MENU(menu), (GdkEvent *)ev);
        return TRUE;
    }
    return FALSE;
}

/* Taskbar X11 EWMH Struts + Window List */
static void set_dock_strut(GtkWidget *win, int sw, int sh, int bar_h) {
    GdkWindow *gw = gtk_widget_get_window(win);
    if (!gw) return;
    Display *dpy = GDK_WINDOW_XDISPLAY(gw);
    Window xid = GDK_WINDOW_XID(gw);
    Atom strut_p = XInternAtom(dpy, "_NET_WM_STRUT_PARTIAL", False);
    Atom strut = XInternAtom(dpy, "_NET_WM_STRUT", False);
    long vals[12] = {0};
    vals[3] = bar_h;       /* bottom */
    vals[10] = 0;          /* bottom_start_x */
    vals[11] = sw - 1;     /* bottom_end_x */
    XChangeProperty(dpy, xid, strut_p, XA_CARDINAL, 32, PropModeReplace, (unsigned char *)vals, 12);
    XChangeProperty(dpy, xid, strut, XA_CARDINAL, 32, PropModeReplace, (unsigned char *)vals, 4);
    (void)sh;
}

static void on_task_win_click(GtkButton *b, gpointer data) {
    (void)b;
    Window xid = (Window)(uintptr_t)data;
    GdkDisplay *gdpy = gdk_display_get_default();
    if (!gdpy) return;
    Display *dpy = GDK_DISPLAY_XDISPLAY(gdpy);
    gdk_x11_display_error_trap_push(gdpy);
    Atom net_act = XInternAtom(dpy, "_NET_ACTIVE_WINDOW", False);
    XEvent ev = {0};
    ev.type = ClientMessage;
    ev.xclient.window = xid;
    ev.xclient.message_type = net_act;
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = 1;
    ev.xclient.data.l[1] = CurrentTime;
    XSendEvent(dpy, DefaultRootWindow(dpy), False, SubstructureRedirectMask | SubstructureNotifyMask, &ev);
    XMapRaised(dpy, xid);
    XFlush(dpy);
    gdk_x11_display_error_trap_pop_ignored(gdpy);
}

static bool get_win_title(Display *dpy, Window w, char *out, size_t sz) {
    Atom net_name = XInternAtom(dpy, "_NET_WM_NAME", False);
    Atom utf8 = XInternAtom(dpy, "UTF8_STRING", False);
    Atom actual = None;
    int fmt = 0;
    unsigned long n = 0, rem = 0;
    unsigned char *prop = NULL;
    if (XGetWindowProperty(dpy, w, net_name, 0, 64, False, utf8, &actual, &fmt, &n, &rem, &prop) == Success && prop) {
        snprintf(out, sz, "%s", (char *)prop);
        XFree(prop);
        return out[0] != '\0';
    }
    char *wm = NULL;
    if (XFetchName(dpy, w, &wm) && wm) {
        snprintf(out, sz, "%s", wm);
        XFree(wm);
        return out[0] != '\0';
    }
    return false;
}

static bool is_normal_window(Display *dpy, Window w) {
    Atom wtype = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE", False);
    Atom tdock = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_DOCK", False);
    Atom tdesk = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_DESKTOP", False);
    Atom tsplash = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_SPLASH", False);
    Atom actual = None; int fmt = 0; unsigned long n = 0, rem = 0; unsigned char *prop = NULL;
    if (XGetWindowProperty(dpy, w, wtype, 0, 8, False, XA_ATOM, &actual, &fmt, &n, &rem, &prop) == Success && prop) {
        Atom *atoms = (Atom *)prop;
        for (unsigned long i = 0; i < n; i++) {
            if (atoms[i] == tdock || atoms[i] == tdesk || atoms[i] == tsplash) {
                XFree(prop);
                return false;
            }
        }
        XFree(prop);
    }
    return true;
}

static void refresh_taskbar_windows(ShellCtx *s) {
    GdkDisplay *gdpy = gdk_display_get_default();
    if (!gdpy) return;
    Display *dpy = GDK_DISPLAY_XDISPLAY(gdpy);
    Window root = DefaultRootWindow(dpy);

    Atom act_atom = XInternAtom(dpy, "_NET_ACTIVE_WINDOW", False);
    Atom list_atom = XInternAtom(dpy, "_NET_CLIENT_LIST", False);
    Atom actual = None; int fmt = 0; unsigned long n = 0, rem = 0; unsigned char *prop = NULL;
    Window active_win = None;
    WinTaskItem items[32];
    int cnt = 0;
    prop = NULL;
    gdk_x11_display_error_trap_push(gdpy);
    if (XGetWindowProperty(dpy, root, act_atom, 0, 1, False, XA_WINDOW, &actual, &fmt, &n, &rem, &prop) == Success && prop) {
        if (n >= 1) active_win = ((Window *)prop)[0];
        XFree(prop);
        prop = NULL;
    }
    if (XGetWindowProperty(dpy, root, list_atom, 0, 64, False, XA_WINDOW, &actual, &fmt, &n, &rem, &prop) == Success && prop) {
        Window *wins = (Window *)prop;
        for (unsigned long i = 0; i < n && cnt < 32; i++) {
            if (!is_normal_window(dpy, wins[i])) continue;
            char title[128] = {0};
            if (!get_win_title(dpy, wins[i], title, sizeof(title))) continue;
            if (strstr(title, "Nova OS Start Menu") || strstr(title, "novaos-shell")) continue;
            items[cnt].xid = wins[i];
            snprintf(items[cnt].title, sizeof(items[cnt].title), "%s", title);
            items[cnt].active = (wins[i] == active_win);
            cnt++;
        }
        XFree(prop);
    }
    gdk_x11_display_error_trap_pop_ignored(gdpy);

    bool same = (cnt == s->prev_task_cnt && active_win == s->prev_active);
    for (int i = 0; same && i < cnt; i++) {
        if (items[i].xid != s->prev_tasks[i].xid || strcmp(items[i].title, s->prev_tasks[i].title) != 0)
            same = false;
    }
    if (same) return;

    s->prev_task_cnt = cnt;
    s->prev_active = active_win;
    memcpy(s->prev_tasks, items, sizeof(WinTaskItem) * (size_t)cnt);

    GList *ch = gtk_container_get_children(GTK_CONTAINER(s->task_box));
    for (GList *it = ch; it; it = it->next) gtk_widget_destroy(GTK_WIDGET(it->data));
    g_list_free(ch);

    for (int i = 0; i < cnt; i++) {
        GtkWidget *b = gtk_button_new_with_label(items[i].title);
        gtk_style_context_add_class(gtk_widget_get_style_context(b), "nova-task-btn");
        if (items[i].active) gtk_style_context_add_class(gtk_widget_get_style_context(b), "active");
        g_signal_connect(b, "clicked", G_CALLBACK(on_task_win_click), (gpointer)(uintptr_t)items[i].xid);
        gtk_box_pack_start(GTK_BOX(s->task_box), b, FALSE, FALSE, 0);
    }
    gtk_widget_show_all(s->task_box);
}

/* Concentric Start Menu Cairo background */
static gboolean on_start_draw(GtkWidget *w, cairo_t *cr, gpointer data) {
    ShellCtx *s = (ShellCtx *)data;
    GtkAllocation a;
    gtk_widget_get_allocation(w, &a);
    bool dark = strcmp(s->st.theme, "dark") == 0;

    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_rgba(cr, 0, 0, 0, 0);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

    /* Outer border curve radius 90 */
    double r = 90.0;
    cairo_new_sub_path(cr);
    cairo_arc(cr, a.width - r, r, r, -G_PI / 2, 0);
    cairo_line_to(cr, a.width, a.height);
    cairo_line_to(cr, 0, a.height);
    cairo_arc(cr, r, r, r, G_PI, 3 * G_PI / 2);
    cairo_close_path(cr);
    if (dark) cairo_set_source_rgb(cr, 0.086, 0.267, 0.490);
    else      cairo_set_source_rgb(cr, 0.361, 0.702, 1.000);
    cairo_fill(cr);

    /* Inner concentric curve padding 22 -> radius 68 */
    double pad = 22.0, ri = 68.0;
    cairo_new_sub_path(cr);
    cairo_arc(cr, a.width - pad - ri, pad + ri, ri, -G_PI / 2, 0);
    cairo_line_to(cr, a.width - pad, a.height);
    cairo_line_to(cr, pad, a.height);
    cairo_arc(cr, pad + ri, pad + ri, ri, G_PI, 3 * G_PI / 2);
    cairo_close_path(cr);
    if (dark) cairo_set_source_rgb(cr, 0.075, 0.204, 0.376);
    else      cairo_set_source_rgb(cr, 0.200, 0.549, 0.875);
    cairo_fill(cr);
    return FALSE;
}

static void on_start_size(GtkWidget *w, GdkRectangle *alloc, gpointer data) {
    (void)alloc; (void)data;
    novaos_apply_rounded_shape(w, 90, 0);
}

static void on_start_toggle(GtkButton *b, gpointer data) {
    (void)b;
    ShellCtx *s = (ShellCtx *)data;
    if (gtk_widget_get_visible(s->start_win)) {
        gtk_widget_hide(s->start_win);
    } else {
        gtk_widget_hide(s->net_win);
        gtk_widget_show_all(s->start_win);
        gtk_window_present(GTK_WINDOW(s->start_win));
        gtk_widget_grab_focus(s->start_search);
    }
}

static void on_start_search_changed(GtkEditable *ed, gpointer data) {
    ShellCtx *s = (ShellCtx *)data;
    rebuild_start_tiles(s, gtk_entry_get_text(GTK_ENTRY(ed)));
}

static void on_pwr_shutdown(GtkButton *b, gpointer d) { (void)b; (void)d; system("poweroff -f || halt -p"); }
static void on_pwr_reboot(GtkButton *b, gpointer d) { (void)b; (void)d; system("reboot -f"); }
static void on_toast_click(GtkButton *b, gpointer d) { (void)b; (void)d; novaos_launch_app("settings", "activation"); }
static void on_toast_close(GtkButton *b, gpointer d) { (void)b; gtk_widget_hide(GTK_WIDGET(d)); }
static void on_clock_click(GtkButton *b, gpointer d) { (void)b; (void)d; novaos_launch_app("settings", "datetime"); }

static void on_net_toggle(GtkButton *b, gpointer data) {
    (void)b;
    ShellCtx *s = (ShellCtx *)data;
    if (gtk_widget_get_visible(s->net_win)) gtk_widget_hide(s->net_win);
    else {
        gtk_widget_hide(s->start_win);
        gtk_widget_show_all(s->net_win);
        gtk_window_present(GTK_WINDOW(s->net_win));
    }
}

static GdkFilterReturn on_x11_root_event(GdkXEvent *gxev, GdkEvent *ev, gpointer data) {
    (void)ev;
    ShellCtx *s = (ShellCtx *)data;
    XEvent *xev = (XEvent *)gxev;
    if (xev->type == KeyPress) {
        KeySym ks = XLookupKeysym(&xev->xkey, 0);
        if (ks == XK_F1 || ks == XK_Super_L) on_start_toggle(NULL, s);
        else if (ks == XK_F2) novaos_launch_app("settings", "about");
        else if (ks == XK_F3) novaos_launch_app("settings", "screen");
        else if (ks == XK_F4) novaos_launch_app("settings", "update");
        else if (ks == XK_F5) novaos_launch_app("files", NULL);
        else if (ks == XK_F6) novaos_launch_app("terminal", NULL);
        else if (ks == XK_F7) novaos_launch_app("chrome", NULL);
        else if (ks == XK_F8) novaos_launch_app("youtube", NULL);
    }
    return GDK_FILTER_CONTINUE;
}

static void setup_global_hotkeys(ShellCtx *s) {
    Display *dpy = GDK_DISPLAY_XDISPLAY(gdk_display_get_default());
    if (!dpy) return;
    Window root = DefaultRootWindow(dpy);
    KeySym keys[] = {XK_F1, XK_F2, XK_F3, XK_F4, XK_F5, XK_F6, XK_F7, XK_F8, XK_Super_L};
    unsigned int masks[] = {0, LockMask, Mod2Mask, LockMask | Mod2Mask};
    gdk_x11_display_error_trap_push(gdk_display_get_default());
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        KeyCode kc = XKeysymToKeycode(dpy, keys[i]);
        if (!kc) continue;
        for (size_t m = 0; m < sizeof(masks) / sizeof(masks[0]); m++) {
            XGrabKey(dpy, kc, masks[m], root, True, GrabModeAsync, GrabModeAsync);
        }
    }
    gdk_x11_display_error_trap_pop_ignored(gdk_display_get_default());
    gdk_window_add_filter(gdk_get_default_root_window(), on_x11_root_event, s);
}

static gboolean on_shell_tick(gpointer data) {
    ShellCtx *s = (ShellCtx *)data;
    if (g_reload_req) {
        g_reload_req = 0;
        reload_all_state(s);
    } else {
        char stp[512];
        snprintf(stp, sizeof(stp), "%s/system_state.json", novaos_root_dir());
        struct stat stbuf;
        if (stat(stp, &stbuf) == 0 && stbuf.st_mtime != s->last_state_mtime) {
            s->last_state_mtime = stbuf.st_mtime;
            reload_all_state(s);
        }
    }

    refresh_taskbar_windows(s);

    /* Update live clock */
    if (s->st.timezone[0]) setenv("TZ", s->st.timezone, 1);
    tzset();
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    char clk[64] = {0};
    if (tm) {
        const char *tf = s->st.use_24h
            ? (s->st.show_seconds ? "%a %b %d  %H:%M:%S" : "%a %b %d  %H:%M")
            : (s->st.show_seconds ? "%a %b %d  %I:%M:%S %p" : "%a %b %d  %I:%M %p");
        strftime(clk, sizeof(clk), tf, tm);
        gtk_label_set_text(GTK_LABEL(s->clock_lbl), clk);
    }

    /* Quick carrier poll for Tray Network label */
    bool eth_up = g_file_test("/sys/class/net/enp0s3/carrier", G_FILE_TEST_EXISTS) ||
                  g_file_test("/sys/class/net/eth0/carrier", G_FILE_TEST_EXISTS);
    char ssid[64] = {0};
    FILE *wp = popen("iwgetid -r 2>/dev/null", "r");
    if (wp) { if (fgets(ssid, sizeof(ssid), wp)) g_strstrip(ssid); pclose(wp); }
    char nlbl[96];
    if (ssid[0]) snprintf(nlbl, sizeof(nlbl), "Wi-Fi: %s", ssid);
    else if (eth_up) snprintf(nlbl, sizeof(nlbl), "%s", novaos_tr(&s->st, "ethernet"));
    else snprintf(nlbl, sizeof(nlbl), "%s", novaos_tr(&s->st, "network"));
    gtk_button_set_label(GTK_BUTTON(s->net_btn), nlbl);

    return TRUE;
}

int main(int argc, char *argv[]) {
    gtk_init(&argc, &argv);
    signal(SIGUSR1, on_sigusr1);
    memset(&g_sh, 0, sizeof(g_sh));
    g_sh.hover_idx = -1;

    GdkScreen *scr = gdk_screen_get_default();
    g_sh.sw = scr ? gdk_screen_get_width(scr) : 1920;
    g_sh.sh = scr ? gdk_screen_get_height(scr) : 1080;

    novaos_state_load(&g_sh.st);
    novaos_ui_init_theme(&g_sh.st);
    apply_shell_css(&g_sh);
    reload_wallpaper(&g_sh);
    rebuild_desktop_icons(&g_sh);

    /* 1. Desktop Wallpaper & Icons Window */
    g_sh.desk_win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(g_sh.desk_win), "novaos-shell-desktop");
    gtk_window_set_type_hint(GTK_WINDOW(g_sh.desk_win), GDK_WINDOW_TYPE_HINT_DESKTOP);
    gtk_window_set_decorated(GTK_WINDOW(g_sh.desk_win), FALSE);
    gtk_window_set_default_size(GTK_WINDOW(g_sh.desk_win), g_sh.sw, g_sh.sh);
    gtk_window_move(GTK_WINDOW(g_sh.desk_win), 0, 0);
    gtk_window_set_keep_below(GTK_WINDOW(g_sh.desk_win), TRUE);

    g_sh.desk_da = gtk_drawing_area_new();
    gtk_widget_add_events(g_sh.desk_da, GDK_POINTER_MOTION_MASK | GDK_BUTTON_PRESS_MASK);
    g_signal_connect(g_sh.desk_da, "draw", G_CALLBACK(on_desk_draw), &g_sh);
    g_signal_connect(g_sh.desk_da, "motion-notify-event", G_CALLBACK(on_desk_motion), &g_sh);
    g_signal_connect(g_sh.desk_da, "button-press-event", G_CALLBACK(on_desk_press), &g_sh);
    gtk_container_add(GTK_CONTAINER(g_sh.desk_win), g_sh.desk_da);
    gtk_widget_show_all(g_sh.desk_win);

    /* 2. Taskbar Dock */
    int bar_h = 76;
    g_sh.bar_win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(g_sh.bar_win), "novaos-shell-taskbar");
    gtk_window_set_type_hint(GTK_WINDOW(g_sh.bar_win), GDK_WINDOW_TYPE_HINT_DOCK);
    gtk_window_set_decorated(GTK_WINDOW(g_sh.bar_win), FALSE);
    gtk_window_set_default_size(GTK_WINDOW(g_sh.bar_win), g_sh.sw, bar_h);
    gtk_window_move(GTK_WINDOW(g_sh.bar_win), 0, g_sh.sh - bar_h);
    gtk_window_stick(GTK_WINDOW(g_sh.bar_win));
    gtk_style_context_add_class(gtk_widget_get_style_context(g_sh.bar_win), "nova-taskbar");

    GtkWidget *bar_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(bar_box), 6);
    gtk_container_add(GTK_CONTAINER(g_sh.bar_win), bar_box);

    GtkWidget *b_start = gtk_button_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(b_start), "nova-start-btn");
    char sb[512];
    bool dark = strcmp(g_sh.st.theme, "dark") == 0;
    novaos_asset_path(sb, sizeof(sb), dark ? "start_btn_dark.png" : "start_btn_light.png");
    GdkPixbuf *spb = gdk_pixbuf_new_from_file_at_size(sb, 54, 54, NULL);
    g_sh.start_img = spb ? gtk_image_new_from_pixbuf(spb) : gtk_image_new_from_icon_name("start-here", GTK_ICON_SIZE_DND);
    if (spb) g_object_unref(spb);
    gtk_container_add(GTK_CONTAINER(b_start), g_sh.start_img);
    g_signal_connect(b_start, "clicked", G_CALLBACK(on_start_toggle), &g_sh);
    gtk_box_pack_start(GTK_BOX(bar_box), b_start, FALSE, FALSE, 2);

    g_sh.task_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_pack_start(GTK_BOX(bar_box), g_sh.task_box, TRUE, TRUE, 4);

    g_sh.net_btn = gtk_button_new_with_label("Network");
    gtk_style_context_add_class(gtk_widget_get_style_context(g_sh.net_btn), "nova-tray-btn");
    g_signal_connect(g_sh.net_btn, "clicked", G_CALLBACK(on_net_toggle), &g_sh);
    gtk_box_pack_end(GTK_BOX(bar_box), gtk_label_new(""), FALSE, FALSE, 2);
    GtkWidget *clk_btn = gtk_button_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(clk_btn), "nova-tray-btn");
    g_sh.clock_lbl = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(g_sh.clock_lbl), "nova-clock-lbl");
    gtk_container_add(GTK_CONTAINER(clk_btn), g_sh.clock_lbl);
    g_signal_connect(clk_btn, "clicked", G_CALLBACK(on_clock_click), &g_sh);
    gtk_box_pack_end(GTK_BOX(bar_box), clk_btn, FALSE, FALSE, 6);
    gtk_box_pack_end(GTK_BOX(bar_box), g_sh.net_btn, FALSE, FALSE, 6);

    gtk_widget_show_all(g_sh.bar_win);
    set_dock_strut(g_sh.bar_win, g_sh.sw, g_sh.sh, bar_h);

    /* 3. Rounded Double-Pill Start Menu Window */
    int sm_h = (g_sh.sh - 86 < 860) ? (g_sh.sh - 86) : 860;
    if (sm_h < 480) sm_h = 480;
    g_sh.start_win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(g_sh.start_win), "Nova OS Start Menu");
    gtk_window_set_decorated(GTK_WINDOW(g_sh.start_win), FALSE);
    gtk_window_set_keep_above(GTK_WINDOW(g_sh.start_win), TRUE);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(g_sh.start_win), TRUE);
    gtk_window_set_default_size(GTK_WINDOW(g_sh.start_win), 560, sm_h);
    gtk_window_move(GTK_WINDOW(g_sh.start_win), 0, g_sh.sh - bar_h - sm_h);
    GdkVisual *vis = scr ? gdk_screen_get_rgba_visual(scr) : NULL;
    if (vis) gtk_widget_set_visual(g_sh.start_win, vis);
    gtk_widget_set_app_paintable(g_sh.start_win, TRUE);
    g_signal_connect(g_sh.start_win, "draw", G_CALLBACK(on_start_draw), &g_sh);
    g_signal_connect(g_sh.start_win, "size-allocate", G_CALLBACK(on_start_size), &g_sh);

    GtkWidget *sm_pad = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_top(sm_pad, 40);
    gtk_widget_set_margin_start(sm_pad, 52);
    gtk_widget_set_margin_end(sm_pad, 52);
    gtk_widget_set_margin_bottom(sm_pad, 14);
    gtk_container_add(GTK_CONTAINER(g_sh.start_win), sm_pad);

    GtkWidget *sm_hdr = gtk_label_new(novaos_tr(&g_sh.st, "start_title"));
    gtk_style_context_add_class(gtk_widget_get_style_context(sm_hdr), "nova-start-title");
    char ub[96]; snprintf(ub, sizeof(ub), "%s: %s", novaos_tr(&g_sh.st, "user_prefix"), g_sh.st.username);
    g_sh.start_user_lbl = gtk_label_new(ub);
    gtk_style_context_add_class(gtk_widget_get_style_context(g_sh.start_user_lbl), "nova-start-badge");
    gtk_widget_set_halign(g_sh.start_user_lbl, GTK_ALIGN_CENTER);
    GtkWidget *sm_sub = gtk_label_new(novaos_tr(&g_sh.st, "apps_hdr"));
    gtk_style_context_add_class(gtk_widget_get_style_context(sm_sub), "nova-start-sub");
    g_sh.start_search = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(g_sh.start_search), novaos_tr(&g_sh.st, "search_apps"));
    gtk_style_context_add_class(gtk_widget_get_style_context(g_sh.start_search), "nova-start-search");
    g_signal_connect(g_sh.start_search, "changed", G_CALLBACK(on_start_search_changed), &g_sh);

    GtkWidget *sm_scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sm_scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    g_sh.start_grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(g_sh.start_grid), 14);
    gtk_grid_set_column_spacing(GTK_GRID(g_sh.start_grid), 38);
    gtk_widget_set_halign(g_sh.start_grid, GTK_ALIGN_CENTER);
    gtk_container_add(GTK_CONTAINER(sm_scroll), g_sh.start_grid);
    rebuild_start_tiles(&g_sh, "");

    GtkWidget *sm_foot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 32);
    gtk_widget_set_halign(sm_foot, GTK_ALIGN_CENTER);
    GtkWidget *b_off = gtk_button_new_with_label("⏻");
    GtkWidget *b_rst = gtk_button_new_with_label("⟳");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_off), "nova-pwr-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_rst), "nova-pwr-btn");
    gtk_widget_set_tooltip_text(b_off, novaos_tr(&g_sh.st, "shut_down"));
    gtk_widget_set_tooltip_text(b_rst, novaos_tr(&g_sh.st, "restart"));
    g_signal_connect(b_off, "clicked", G_CALLBACK(on_pwr_shutdown), NULL);
    g_signal_connect(b_rst, "clicked", G_CALLBACK(on_pwr_reboot), NULL);
    gtk_box_pack_start(GTK_BOX(sm_foot), b_off, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(sm_foot), b_rst, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(sm_pad), sm_hdr, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(sm_pad), g_sh.start_user_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(sm_pad), sm_sub, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(sm_pad), g_sh.start_search, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(sm_pad), sm_scroll, TRUE, TRUE, 4);
    gtk_box_pack_start(GTK_BOX(sm_pad), sm_foot, FALSE, FALSE, 0);

    /* 4. Network Tray Flyout */
    g_sh.net_win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_decorated(GTK_WINDOW(g_sh.net_win), FALSE);
    gtk_window_set_keep_above(GTK_WINDOW(g_sh.net_win), TRUE);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(g_sh.net_win), TRUE);
    gtk_window_set_default_size(GTK_WINDOW(g_sh.net_win), 340, 170);
    gtk_window_move(GTK_WINDOW(g_sh.net_win), g_sh.sw - 360, g_sh.sh - bar_h - 184);
    GtkWidget *nb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_style_context_add_class(gtk_widget_get_style_context(nb), "nova-toast-box");
    gtk_box_pack_start(GTK_BOX(nb), gtk_label_new(novaos_tr(&g_sh.st, "net_conn")), FALSE, FALSE, 0);
    GtkWidget *b_nmgr = gtk_button_new_with_label(novaos_tr(&g_sh.st, "open_net"));
    gtk_style_context_add_class(gtk_widget_get_style_context(b_nmgr), "nova-btn-primary");
    g_signal_connect(b_nmgr, "clicked", G_CALLBACK(on_tile_click), "wifi");
    gtk_box_pack_end(GTK_BOX(nb), b_nmgr, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(g_sh.net_win), nb);
    novaos_apply_rounded_shape(g_sh.net_win, 14, 14);

    /* 5. Activation Notification Toast (when unactivated) */
    g_sh.toast_win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_decorated(GTK_WINDOW(g_sh.toast_win), FALSE);
    gtk_window_set_keep_above(GTK_WINDOW(g_sh.toast_win), TRUE);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(g_sh.toast_win), TRUE);
    gtk_window_set_default_size(GTK_WINDOW(g_sh.toast_win), 350, 96);
    gtk_window_move(GTK_WINDOW(g_sh.toast_win), g_sh.sw - 370, g_sh.sh - bar_h - 112);
    GtkWidget *tb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_style_context_add_class(gtk_widget_get_style_context(tb), "nova-toast-box");
    GtkWidget *th = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_box_pack_start(GTK_BOX(th), gtk_label_new(novaos_tr(&g_sh.st, "act_toast_title")), FALSE, FALSE, 0);
    GtkWidget *tc = gtk_button_new_with_label("✕");
    gtk_button_set_relief(GTK_BUTTON(tc), GTK_RELIEF_NONE);
    g_signal_connect(tc, "clicked", G_CALLBACK(on_toast_close), g_sh.toast_win);
    gtk_box_pack_end(GTK_BOX(th), tc, FALSE, FALSE, 0);
    GtkWidget *tbtn = gtk_button_new_with_label(novaos_tr(&g_sh.st, "act_toast_body"));
    gtk_button_set_relief(GTK_BUTTON(tbtn), GTK_RELIEF_NONE);
    g_signal_connect(tbtn, "clicked", G_CALLBACK(on_toast_click), NULL);
    gtk_box_pack_start(GTK_BOX(tb), th, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tb), tbtn, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(g_sh.toast_win), tb);
    novaos_apply_rounded_shape(g_sh.toast_win, 14, 14);
    if (!g_sh.st.activated) gtk_widget_show_all(g_sh.toast_win);

    novaos_apply_keyboard(g_sh.st.keyboard_layout, g_sh.st.keyboard_layout_2);
    on_shell_tick(&g_sh);
    g_timeout_add(450, on_shell_tick, &g_sh);
    setup_global_hotkeys(&g_sh);
    g_file_set_contents("/tmp/.novaos_ui_ready", "1", 1, NULL);

    gtk_main();
    return 0;
}
