/*
 * novaos-apps - Unified native GTK3/VTE/Cairo/libcurl application host for Nova OS 2.00 Beta 5.
 * Dispatches: novaos-apps --app <id> [--arg <file_or_arg>]
 */
#define _GNU_SOURCE
#include "novaos_apps_games.h"
#if !defined(NOVAOS_CORE_ONLY) && (!defined(NOVAOS_ONLY_APP) || defined(NOVAOS_BUILD_TERMINAL))
#include <vte/vte.h>
#endif
#include <dirent.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static char *na_capture_cmd(const char *cmd) {
    FILE *fp = popen(cmd, "r");
    if (!fp) return g_strdup("(command failed to execute)");
    GString *gs = g_string_new("");
    char buf[1024];
    while (fgets(buf, sizeof(buf), fp)) g_string_append(gs, buf);
    pclose(fp);
    if (gs->len == 0) g_string_append(gs, "(no output)");
    return g_string_free(gs, FALSE);
}

static void na_set_textview(GtkWidget *tv, const char *txt) {
    gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(tv)), txt ? txt : "", -1);
}

static char *na_get_textview(GtkWidget *tv) {
    GtkTextBuffer *buf = gtk_text_view_get_buffer(GTK_TEXT_VIEW(tv));
    GtkTextIter a, b; gtk_text_buffer_get_bounds(buf, &a, &b);
    return gtk_text_buffer_get_text(buf, &a, &b, FALSE);
}

static void na_spawn_detached(const char *cmd) {
    if (fork() == 0) {
        setsid();
        execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
        _exit(127);
    }
}

/* ==================== 1. TERMINAL (Real VTE PTY + novaos-spin CLI) ==================== */
#if !defined(NOVAOS_CORE_ONLY) && (!defined(NOVAOS_ONLY_APP) || defined(NOVAOS_BUILD_TERMINAL))
static void on_term_spin_old(GtkButton *b, VteTerminal *vte) {
    (void)b;
    const char *c = "novaos-spin oldbootspin.fnt\n";
    vte_terminal_feed_child(vte, c, -1);
}
static void on_term_spin_new(GtkButton *b, VteTerminal *vte) {
    (void)b;
    const char *c = "novaos-spin newbootspin.fnt\n";
    vte_terminal_feed_child(vte, c, -1);
}
static void on_term_sys(GtkButton *b, VteTerminal *vte) {
    (void)b;
    const char *c = "uname -a && free -h && lsblk -o NAME,SIZE,TYPE,MOUNTPOINT\n";
    vte_terminal_feed_child(vte, c, -1);
}
static void on_term_child_exit(VteTerminal *vte, gint status, GtkWidget *win) {
    (void)vte; (void)status;
    if (GTK_IS_WIDGET(win)) gtk_widget_destroy(win);
}
static void build_app_terminal(GtkWidget *win, GtkWidget *body, const NovaState *st) {
    GtkWidget *tb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_margin_start(tb, 8); gtk_widget_set_margin_end(tb, 8); gtk_widget_set_margin_top(tb, 6);
    VteTerminal *vte = VTE_TERMINAL(vte_terminal_new());
    vte_terminal_set_scrollback_lines(vte, 4000);
    PangoFontDescription *fd = pango_font_description_from_string("Monospace 11");
    vte_terminal_set_font(vte, fd);
    pango_font_description_free(fd);

    GdkRGBA fg = {0.92, 0.96, 1.0, 1.0}, bg = {0.05, 0.08, 0.13, 1.0};
    vte_terminal_set_colors(vte, &fg, &bg, NULL, 0);

    GtkWidget *b_sys = gtk_button_new_with_label("SysInfo");
    GtkWidget *b_old = gtk_button_new_with_label("Spinner: Old");
    GtkWidget *b_new = gtk_button_new_with_label("Spinner: New");
    g_signal_connect(b_sys, "clicked", G_CALLBACK(on_term_sys), vte);
    g_signal_connect(b_old, "clicked", G_CALLBACK(on_term_spin_old), vte);
    g_signal_connect(b_new, "clicked", G_CALLBACK(on_term_spin_new), vte);
    gtk_box_pack_start(GTK_BOX(tb), gtk_label_new("NovaBash:"), FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(tb), b_sys, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tb), b_old, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tb), b_new, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(body), tb, FALSE, FALSE, 4);

    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_widget_set_margin_start(sc, 8);
    gtk_widget_set_margin_end(sc, 8);
    gtk_widget_set_margin_bottom(sc, 10);
    gtk_container_add(GTK_CONTAINER(sc), GTK_WIDGET(vte));
    gtk_box_pack_start(GTK_BOX(body), sc, TRUE, TRUE, 0);

    char *argv_sh[] = {"/bin/bash", NULL};
    char *envv[] = {"TERM=xterm-256color", "HOME=/root", "PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin", NULL};
    vte_terminal_spawn_async(vte, VTE_PTY_DEFAULT, novaos_storage_dir(), argv_sh, envv,
                             G_SPAWN_DEFAULT, NULL, NULL, NULL, -1, NULL, NULL, NULL);
    g_signal_connect(vte, "child-exited", G_CALLBACK(on_term_child_exit), win);

    if (strcmp(st->edition, "Pro") != 0) {
        /* Still works when launched explicitly */
    }
}
#endif

/* ==================== 2. WIFI / ETHERNET (Real Linux iw/wpa_cli/ip) ==================== */
typedef struct { GtkWidget *tv, *ssid_ent, *psk_ent, *iface_ent, *status; } WifiCtx;
static void wifi_refresh(WifiCtx *w) {
    char *out = na_capture_cmd("ip -brief link show && echo '--- IPv4 ---' && ip -brief -4 addr show && echo '--- WiFi Scan ---' && IF=$(iw dev 2>/dev/null | awk '/Interface/{print $2;exit}'); if [ -n \"$IF\" ]; then iw dev \"$IF\" link; iw dev \"$IF\" scan 2>/dev/null | grep -E 'SSID:|signal:' | head -30; else echo '(no wireless interface detected; Ethernet active if carrier UP)'; fi");
    na_set_textview(w->tv, out);
    g_free(out);
}
static void on_wifi_scan(GtkButton *b, WifiCtx *w) { (void)b; gtk_label_set_text(GTK_LABEL(w->status), "Refreshing interfaces..."); wifi_refresh(w); gtk_label_set_text(GTK_LABEL(w->status), "Ready"); }
static void on_wifi_conn(GtkButton *b, WifiCtx *w) {
    (void)b;
    const char *ssid = gtk_entry_get_text(GTK_ENTRY(w->ssid_ent));
    const char *psk = gtk_entry_get_text(GTK_ENTRY(w->psk_ent));
    const char *iface = gtk_entry_get_text(GTK_ENTRY(w->iface_ent));
    if (!ssid || !*ssid) { gtk_label_set_text(GTK_LABEL(w->status), "Enter an SSID first"); return; }
    char cmd[1024];
    snprintf(cmd, sizeof(cmd),
        "IF='%s'; [ -z \"$IF\" ] && IF=$(iw dev 2>/dev/null | awk '/Interface/{print $2;exit}'); "
        "if [ -z \"$IF\" ]; then echo 'No WiFi interface found'; exit 1; fi; "
        "wpa_passphrase '%s' '%s' > /tmp/nova_wpa.conf 2>/dev/null || printf 'network={\\n ssid=\"%s\"\\n key_mgmt=NONE\\n}\\n' > /tmp/nova_wpa.conf; "
        "pkill wpa_supplicant 2>/dev/null || true; wpa_supplicant -B -i \"$IF\" -c /tmp/nova_wpa.conf && dhcpcd \"$IF\" 2>&1 || udhcpc -i \"$IF\" -n 2>&1",
        iface ? iface : "", ssid, psk ? psk : "", ssid);
    char *res = na_capture_cmd(cmd);
    gtk_label_set_text(GTK_LABEL(w->status), "Connection attempted");
    na_set_textview(w->tv, res); g_free(res);
}
static void on_eth_dhcp(GtkButton *b, WifiCtx *w) {
    (void)b;
    char *res = na_capture_cmd("for d in /sys/class/net/eth* /sys/class/net/en*; do [ -e \"$d\" ] && IF=$(basename \"$d\") && ip link set \"$IF\" up && (dhcpcd -n \"$IF\" 2>&1 || udhcpc -i \"$IF\" -n 2>&1); done");
    na_set_textview(w->tv, res); g_free(res);
}
static void build_app_wifi(GtkWidget *body, const NovaState *st) {
    WifiCtx *w = g_new0(WifiCtx, 1);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_start(box, 16); gtk_widget_set_margin_end(box, 16); gtk_widget_set_margin_top(box, 12); gtk_widget_set_margin_bottom(box, 14);
    gtk_box_pack_start(GTK_BOX(box), na_make_title_row(novaos_app_name(st, "wifi", "WiFi & Ethernet"), "ip, iw, wpa_supplicant"), FALSE, FALSE, 0);

    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    w->iface_ent = gtk_entry_new(); gtk_entry_set_placeholder_text(GTK_ENTRY(w->iface_ent), "iface (auto)");
    w->ssid_ent = gtk_entry_new(); gtk_entry_set_placeholder_text(GTK_ENTRY(w->ssid_ent), "WiFi SSID");
    w->psk_ent = gtk_entry_new(); gtk_entry_set_placeholder_text(GTK_ENTRY(w->psk_ent), "Password");
    gtk_entry_set_visibility(GTK_ENTRY(w->psk_ent), FALSE);
    GtkWidget *b_conn = gtk_button_new_with_label("Connect WiFi");
    GtkWidget *b_eth = gtk_button_new_with_label("Renew Ethernet");
    GtkWidget *b_sc = gtk_button_new_with_label("Refresh");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_conn), "primary");
    g_signal_connect(b_conn, "clicked", G_CALLBACK(on_wifi_conn), w);
    g_signal_connect(b_eth, "clicked", G_CALLBACK(on_eth_dhcp), w);
    g_signal_connect(b_sc, "clicked", G_CALLBACK(on_wifi_scan), w);
    gtk_box_pack_start(GTK_BOX(row), w->iface_ent, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), w->ssid_ent, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(row), w->psk_ent, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(row), b_conn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), b_eth, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), b_sc, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), row, FALSE, FALSE, 0);

    w->status = gtk_label_new("Ready"); gtk_widget_set_halign(w->status, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(box), w->status, FALSE, FALSE, 0);
    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    w->tv = gtk_text_view_new(); gtk_text_view_set_editable(GTK_TEXT_VIEW(w->tv), FALSE);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(w->tv), TRUE);
    gtk_container_add(GTK_CONTAINER(sc), w->tv);
    gtk_box_pack_start(GTK_BOX(box), sc, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(body), box, TRUE, TRUE, 0);
    wifi_refresh(w);
}

/* ==================== 3. APP STORE (Live .NOSP Server Repository & Installer) ==================== */
#define STORE_GITHUB_BASE "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo"

typedef struct {
    char id[32];
    char name[64];
    char filename[64];
    char category[48];
    char version[32];
    char size_str[32];
    char description[256];
    char download_url[512];
} StorePkg;

typedef struct {
    GtkWidget *root_box;
    GtkWidget *list;
    GtkWidget *status;
    GtkWidget *search_ent;
    GtkWidget *prog;
    GtkWidget *refresh_btn;
    NovaState st;
    StorePkg pkgs[128];
    int pkg_count;
    bool busy;
    bool server_online;
    bool alive;
    char server_label[128];
} StoreCtx;

typedef struct {
    StoreCtx *sc;
    bool ok;
    StorePkg pkgs[128];
    int count;
    char status_msg[256];
    char server_label[128];
} StoreFetchResult;

typedef struct {
    StoreCtx *sc;
    StorePkg pkg;
    bool ok;
    char status_msg[256];
} StoreInstallTask;

typedef struct {
    StoreCtx *sc;
    double dlnow;
    double dltotal;
    char name[64];
} StoreProgTick;

static void store_populate(StoreCtx *sc);

static gboolean on_store_prog_idle(gpointer ud) {
    StoreProgTick *t = (StoreProgTick *)ud;
    if (t->sc && t->sc->alive && GTK_IS_WIDGET(t->sc->prog)) {
        gtk_widget_show(t->sc->prog);
        if (t->dltotal > 0.0) {
            double frac = t->dlnow / t->dltotal;
            if (frac < 0.0) frac = 0.0;
            if (frac > 1.0) frac = 1.0;
            gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(t->sc->prog), frac);
            char txt[128];
            snprintf(txt, sizeof(txt), "Downloading %s... %.0f KB / %.0f KB",
                     t->name, t->dlnow / 1024.0, t->dltotal / 1024.0);
            gtk_progress_bar_set_text(GTK_PROGRESS_BAR(t->sc->prog), txt);
        } else {
            gtk_progress_bar_pulse(GTK_PROGRESS_BAR(t->sc->prog));
        }
    }
    g_free(t);
    return FALSE;
}

static void store_dl_prog_cb(double dlnow, double dltotal, void *ud) {
    StoreInstallTask *task = (StoreInstallTask *)ud;
    if (!task || !task->sc || !task->sc->alive) return;
    StoreProgTick *t = g_new0(StoreProgTick, 1);
    t->sc = task->sc;
    t->dlnow = dlnow;
    t->dltotal = dltotal;
    snprintf(t->name, sizeof(t->name), "%s", task->pkg.filename);
    g_idle_add(on_store_prog_idle, t);
}

static gboolean on_store_install_done(gpointer ud) {
    StoreInstallTask *task = (StoreInstallTask *)ud;
    StoreCtx *sc = task->sc;
    if (sc && sc->alive) {
        sc->busy = false;
        if (GTK_IS_WIDGET(sc->prog)) {
            gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(sc->prog), 0.0);
            gtk_widget_hide(sc->prog);
        }
        if (GTK_IS_WIDGET(sc->refresh_btn)) gtk_widget_set_sensitive(sc->refresh_btn, TRUE);
        if (task->ok) {
            novaos_state_load(&sc->st);
            if (!novaos_state_has_app(&sc->st, task->pkg.id) && sc->st.installed_count < 48) {
                snprintf(sc->st.installed_apps[sc->st.installed_count++], 32, "%s", task->pkg.id);
                novaos_state_save(&sc->st);
            }
            novaos_notify_shell_reload();
        }
        if (GTK_IS_WIDGET(sc->status)) gtk_label_set_text(GTK_LABEL(sc->status), task->status_msg);
        store_populate(sc);
    }
    g_free(task);
    return FALSE;
}

static gpointer store_install_thread(gpointer ud) {
    StoreInstallTask *task = (StoreInstallTask *)ud;
    const char *sdir = novaos_storage_dir();
    char pkg_dir[512], apps_dir[512], pkg_part[576], pkg_final[576], app_bin[576], tmp_dir[256];
    snprintf(pkg_dir, sizeof(pkg_dir), "%s/Packages", sdir);
    snprintf(apps_dir, sizeof(apps_dir), "%s/Apps", sdir);
    g_mkdir_with_parents(pkg_dir, 0755);
    g_mkdir_with_parents(apps_dir, 0755);

    snprintf(pkg_part, sizeof(pkg_part), "%s/%s.part", pkg_dir, task->pkg.filename);
    snprintf(pkg_final, sizeof(pkg_final), "%s/%s", pkg_dir, task->pkg.filename);
    snprintf(app_bin, sizeof(app_bin), "%s/%s", apps_dir, task->pkg.id);
    snprintf(tmp_dir, sizeof(tmp_dir), "/tmp/nosp_ext_%s_%d", task->pkg.id, (int)getpid());

    char err[256] = {0};
    bool dl_ok = novaos_http_download(task->pkg.download_url, pkg_part, store_dl_prog_cb, task, err, sizeof(err));
    if (!dl_ok && strncmp(task->pkg.download_url, STORE_GITHUB_BASE, strlen(STORE_GITHUB_BASE)) != 0) {
        char fallback_url[512];
        snprintf(fallback_url, sizeof(fallback_url), "%s/packages/%s", STORE_GITHUB_BASE, task->pkg.filename);
        dl_ok = novaos_http_download(fallback_url, pkg_part, store_dl_prog_cb, task, err, sizeof(err));
    }

    if (!dl_ok) {
        unlink(pkg_part);
        task->ok = false;
        snprintf(task->status_msg, sizeof(task->status_msg),
                 "Download failed for %s: %s", task->pkg.filename, err[0] ? err : "Network unavailable");
        g_idle_add(on_store_install_done, task);
        return NULL;
    }

    char cmd[1024];
    snprintf(cmd, sizeof(cmd),
             "rm -rf '%s' && mkdir -p '%s' && tar -xzf '%s' -C '%s' && test -f '%s/bin/%s'",
             tmp_dir, tmp_dir, pkg_part, tmp_dir, tmp_dir, task->pkg.id);
    if (system(cmd) != 0) {
        snprintf(cmd, sizeof(cmd), "rm -rf '%s'", tmp_dir);
        (void)system(cmd);
        unlink(pkg_part);
        task->ok = false;
        snprintf(task->status_msg, sizeof(task->status_msg),
                 "Invalid .NOSP archive for %s (missing bin/%s).", task->pkg.filename, task->pkg.id);
        g_idle_add(on_store_install_done, task);
        return NULL;
    }

    char app_tmp[600];
    snprintf(app_tmp, sizeof(app_tmp), "%s.tmp", app_bin);
    snprintf(cmd, sizeof(cmd), "install -m 0755 '%s/bin/%s' '%s' && rm -rf '%s'",
             tmp_dir, task->pkg.id, app_tmp, tmp_dir);
    if (system(cmd) != 0 || rename(app_tmp, app_bin) != 0 || rename(pkg_part, pkg_final) != 0) {
        unlink(app_tmp);
        unlink(pkg_part);
        task->ok = false;
        snprintf(task->status_msg, sizeof(task->status_msg),
                 "Failed to install %s into storage/Apps.", task->pkg.filename);
        g_idle_add(on_store_install_done, task);
        return NULL;
    }

    task->ok = true;
    snprintf(task->status_msg, sizeof(task->status_msg),
             "Downloaded & installed %s (%s) -> %s",
             task->pkg.filename, task->pkg.size_str[0] ? task->pkg.size_str : ".NOSP", app_bin);
    g_idle_add(on_store_install_done, task);
    return NULL;
}

static void on_store_install(GtkButton *b, gpointer ud) {
    StoreCtx *sc = g_object_get_data(G_OBJECT(b), "sc");
    int idx = GPOINTER_TO_INT(ud);
    if (!sc || sc->busy || idx < 0 || idx >= sc->pkg_count) return;
    sc->busy = true;
    if (GTK_IS_WIDGET(sc->refresh_btn)) gtk_widget_set_sensitive(sc->refresh_btn, FALSE);
    char msg[256];
    snprintf(msg, sizeof(msg), "Downloading %s from %s...",
             sc->pkgs[idx].filename, sc->server_label[0] ? sc->server_label : "server");
    gtk_label_set_text(GTK_LABEL(sc->status), msg);
    gtk_widget_show(sc->prog);
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(sc->prog), 0.0);
    gtk_progress_bar_set_text(GTK_PROGRESS_BAR(sc->prog), sc->pkgs[idx].filename);
    store_populate(sc);

    StoreInstallTask *task = g_new0(StoreInstallTask, 1);
    task->sc = sc;
    task->pkg = sc->pkgs[idx];
    g_thread_unref(g_thread_new("nosp-dl", store_install_thread, task));
}

static void on_store_uninstall(GtkButton *b, gpointer ud) {
    StoreCtx *sc = g_object_get_data(G_OBJECT(b), "sc");
    int idx = GPOINTER_TO_INT(ud);
    if (!sc || sc->busy || idx < 0 || idx >= sc->pkg_count) return;
    const StorePkg *pkg = &sc->pkgs[idx];
    novaos_state_load(&sc->st);
    for (int i = 0; i < sc->st.installed_count; i++) {
        if (strcmp(sc->st.installed_apps[i], pkg->id) == 0) {
            for (int j = i; j < sc->st.installed_count - 1; j++)
                snprintf(sc->st.installed_apps[j], 32, "%s", sc->st.installed_apps[j + 1]);
            sc->st.installed_count--;
            break;
        }
    }
    char p[576];
    snprintf(p, sizeof(p), "%s/Apps/%s", novaos_storage_dir(), pkg->id);
    unlink(p);
    snprintf(p, sizeof(p), "%s/Packages/%s", novaos_storage_dir(), pkg->filename);
    unlink(p);
    novaos_state_save(&sc->st);
    novaos_notify_shell_reload();
    char msg[192];
    snprintf(msg, sizeof(msg), "Uninstalled %s (%s removed).", pkg->name, pkg->filename);
    gtk_label_set_text(GTK_LABEL(sc->status), msg);
    store_populate(sc);
}

static void on_store_open(GtkButton *b, gpointer ud) {
    StoreCtx *sc = g_object_get_data(G_OBJECT(b), "sc");
    int idx = GPOINTER_TO_INT(ud);
    if (!sc || idx < 0 || idx >= sc->pkg_count) return;
    novaos_launch_app(sc->pkgs[idx].id, NULL);
}

static gboolean app_binary_installed(const NovaState *st, const char *id) {
    if (!novaos_state_has_app(st, id)) return FALSE;
    char p[512];
    snprintf(p, sizeof(p), "%s/Apps/%s", novaos_storage_dir(), id);
    return g_file_test(p, G_FILE_TEST_IS_EXECUTABLE);
}

static void store_populate(StoreCtx *sc) {
    if (!sc || !sc->alive || !GTK_IS_WIDGET(sc->list)) return;
    GList *ch = gtk_container_get_children(GTK_CONTAINER(sc->list));
    for (GList *l = ch; l; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(ch);

    novaos_state_load(&sc->st);
    const char *q_raw = GTK_IS_ENTRY(sc->search_ent) ? gtk_entry_get_text(GTK_ENTRY(sc->search_ent)) : "";
    char *q = g_ascii_strdown(q_raw ? q_raw : "", -1);

    for (int i = 0; i < sc->pkg_count; i++) {
        const StorePkg *pkg = &sc->pkgs[i];
        if (q && *q) {
            char *hay = g_strdup_printf("%s %s %s %s", pkg->id, pkg->name, pkg->filename, pkg->category);
            char *hl = g_ascii_strdown(hay, -1);
            bool match = (strstr(hl, q) != NULL);
            g_free(hay); g_free(hl);
            if (!match) continue;
        }

        GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
        gtk_widget_set_margin_start(row, 10); gtk_widget_set_margin_end(row, 10);
        gtk_widget_set_margin_top(row, 8); gtk_widget_set_margin_bottom(row, 8);
        GdkPixbuf *pb = novaos_load_app_icon(pkg->id, 34);
        if (pb) { gtk_box_pack_start(GTK_BOX(row), gtk_image_new_from_pixbuf(pb), FALSE, FALSE, 0); g_object_unref(pb); }

        GtkWidget *info = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
        const char *disp_name = novaos_app_name(&sc->st, pkg->id, pkg->name);
        gchar *mk = g_markup_printf_escaped(
            "<b>%s</b>  <span size='small' alpha='75%%'>%s • %s • v%s • %s</span>",
            disp_name, pkg->filename, pkg->category[0] ? pkg->category : "App",
            pkg->version[0] ? pkg->version : "2.00.27400",
            pkg->size_str[0] ? pkg->size_str : ".NOSP");
        GtkWidget *lbl = gtk_label_new(NULL);
        gtk_label_set_markup(GTK_LABEL(lbl), mk);
        g_free(mk);
        gtk_widget_set_halign(lbl, GTK_ALIGN_START);
        gtk_box_pack_start(GTK_BOX(info), lbl, FALSE, FALSE, 0);
        if (pkg->description[0]) {
            GtkWidget *dlbl = gtk_label_new(pkg->description);
            gtk_style_context_add_class(gtk_widget_get_style_context(dlbl), "dim");
            gtk_widget_set_halign(dlbl, GTK_ALIGN_START);
            gtk_label_set_ellipsize(GTK_LABEL(dlbl), PANGO_ELLIPSIZE_END);
            gtk_box_pack_start(GTK_BOX(info), dlbl, FALSE, FALSE, 0);
        }
        gtk_box_pack_start(GTK_BOX(row), info, TRUE, TRUE, 0);

        bool inst = app_binary_installed(&sc->st, pkg->id);
        if (inst) {
            GtkWidget *ob = gtk_button_new_with_label(novaos_tr(&sc->st, "store_open"));
            gtk_style_context_add_class(gtk_widget_get_style_context(ob), "primary");
            g_object_set_data(G_OBJECT(ob), "sc", sc);
            g_signal_connect(ob, "clicked", G_CALLBACK(on_store_open), GINT_TO_POINTER(i));
            gtk_box_pack_start(GTK_BOX(row), ob, FALSE, FALSE, 0);

            GtkWidget *ub = gtk_button_new_with_label(novaos_tr(&sc->st, "store_uninstall"));
            gtk_widget_set_sensitive(ub, !sc->busy);
            g_object_set_data(G_OBJECT(ub), "sc", sc);
            g_signal_connect(ub, "clicked", G_CALLBACK(on_store_uninstall), GINT_TO_POINTER(i));
            gtk_box_pack_start(GTK_BOX(row), ub, FALSE, FALSE, 0);
        } else {
            GtkWidget *ib = gtk_button_new_with_label(novaos_tr(&sc->st, "store_install"));
            gtk_style_context_add_class(gtk_widget_get_style_context(ib), "primary");
            gtk_widget_set_sensitive(ib, !sc->busy);
            g_object_set_data(G_OBJECT(ib), "sc", sc);
            g_signal_connect(ib, "clicked", G_CALLBACK(on_store_install), GINT_TO_POINTER(i));
            gtk_box_pack_start(GTK_BOX(row), ib, FALSE, FALSE, 0);
        }
        gtk_list_box_insert(GTK_LIST_BOX(sc->list), row, -1);
    }
    g_free(q);
    gtk_widget_show_all(sc->list);
}

static gboolean on_store_fetch_done(gpointer ud) {
    StoreFetchResult *r = (StoreFetchResult *)ud;
    StoreCtx *sc = r->sc;
    if (sc && sc->alive) {
        if (r->ok) {
            sc->pkg_count = r->count;
            memcpy(sc->pkgs, r->pkgs, (size_t)r->count * sizeof(StorePkg));
            sc->server_online = true;
            snprintf(sc->server_label, sizeof(sc->server_label), "%s", r->server_label);
        } else {
            sc->server_online = false;
            /* Show already-installed local .NOSP apps so users can open/uninstall even offline */
            novaos_state_load(&sc->st);
            sc->pkg_count = 0;
            int cnt = 0; const NovaAppDef *defs = novaos_all_apps(&cnt);
            for (int i = 0; i < cnt && sc->pkg_count < 128; i++) {
                if (defs[i].core) continue;
                if (!app_binary_installed(&sc->st, defs[i].id)) continue;
                StorePkg *p = &sc->pkgs[sc->pkg_count++];
                snprintf(p->id, sizeof(p->id), "%s", defs[i].id);
                snprintf(p->name, sizeof(p->name), "%s", defs[i].label);
                snprintf(p->filename, sizeof(p->filename), "%s", defs[i].nosp);
                snprintf(p->category, sizeof(p->category), "Installed");
                snprintf(p->version, sizeof(p->version), "2.00.27400");
                snprintf(p->download_url, sizeof(p->download_url), "%s/packages/%s", STORE_GITHUB_BASE, defs[i].nosp);
            }
        }
        if (GTK_IS_WIDGET(sc->refresh_btn)) gtk_widget_set_sensitive(sc->refresh_btn, TRUE);
        if (GTK_IS_WIDGET(sc->status)) gtk_label_set_text(GTK_LABEL(sc->status), r->status_msg);
        store_populate(sc);
    }
    g_free(r);
    return FALSE;
}

static bool try_fetch_catalog(const char *catalog_url, const char *base_prefix, StoreFetchResult *res, int timeout_sec) {
    NovaHttpResp resp;
    if (!novaos_http_get(catalog_url, &resp, timeout_sec) || resp.http_code != 200 || !resp.data) {
        novaos_http_free(&resp);
        return false;
    }
    NovaJson *root = nj_parse(resp.data);
    novaos_http_free(&resp);
    if (!root) return false;
    NovaJson *arr = (root->type == NJ_ARRAY) ? root : nj_obj_get(root, "packages");
    if (!arr || arr->type != NJ_ARRAY || arr->count == 0) {
        nj_free(root);
        return false;
    }
    int n = 0;
    for (size_t i = 0; i < arr->count && n < 128; i++) {
        NovaJson *it = arr->items[i];
        if (!it || it->type != NJ_OBJECT) continue;
        const char *id = nj_obj_str(it, "id", "");
        const char *fn = nj_obj_str(it, "filename", "");
        if (!*id || !*fn) continue;
        StorePkg *p = &res->pkgs[n++];
        memset(p, 0, sizeof(*p));
        snprintf(p->id, sizeof(p->id), "%s", id);
        snprintf(p->name, sizeof(p->name), "%s", nj_obj_str(it, "name", id));
        snprintf(p->filename, sizeof(p->filename), "%s", fn);
        snprintf(p->category, sizeof(p->category), "%s", nj_obj_str(it, "category", "Apps"));
        snprintf(p->version, sizeof(p->version), "%s", nj_obj_str(it, "version", "2.00.27400"));
        snprintf(p->size_str, sizeof(p->size_str), "%s", nj_obj_str(it, "size", ""));
        snprintf(p->description, sizeof(p->description), "%s", nj_obj_str(it, "description", ""));
        const char *durl = nj_obj_str(it, "download_url", "");
        if (durl && *durl) snprintf(p->download_url, sizeof(p->download_url), "%s", durl);
        else snprintf(p->download_url, sizeof(p->download_url), "%s/packages/%s", base_prefix, fn);
    }
    nj_free(root);
    res->count = n;
    return n > 0;
}

static gpointer store_fetch_thread(gpointer ud) {
    StoreFetchResult *r = (StoreFetchResult *)ud;
    const char *env_srv = g_getenv("NOVAOS_NOSP_SERVER");
    if (env_srv && *env_srv) {
        char url[512];
        snprintf(url, sizeof(url), "%s/catalog.json", env_srv);
        if (try_fetch_catalog(url, env_srv, r, 4)) {
            r->ok = true;
            snprintf(r->server_label, sizeof(r->server_label), "%s", env_srv);
            snprintf(r->status_msg, sizeof(r->status_msg),
                     "Connected to NOSP Server (%s) — %d packages available", env_srv, r->count);
            g_idle_add(on_store_fetch_done, r);
            return NULL;
        }
    }
    if (try_fetch_catalog("http://10.0.2.2:8095/catalog.json", "http://10.0.2.2:8095", r, 2)) {
        r->ok = true;
        snprintf(r->server_label, sizeof(r->server_label), "10.0.2.2:8095");
        snprintf(r->status_msg, sizeof(r->status_msg),
                 "Connected to NOSP Mirror (10.0.2.2:8095) — %d packages available", r->count);
        g_idle_add(on_store_fetch_done, r);
        return NULL;
    }
    char gh_cat[512];
    snprintf(gh_cat, sizeof(gh_cat), "%s/catalog.json", STORE_GITHUB_BASE);
    if (try_fetch_catalog(gh_cat, STORE_GITHUB_BASE, r, 15)) {
        r->ok = true;
        snprintf(r->server_label, sizeof(r->server_label), "github.com/aidaninvents/Nova-OS");
        snprintf(r->status_msg, sizeof(r->status_msg),
                 "Connected to Nova OS Official Server (GitHub nosp-repo) — %d .NOSP packages", r->count);
        g_idle_add(on_store_fetch_done, r);
        return NULL;
    }
    r->ok = false;
    snprintf(r->status_msg, sizeof(r->status_msg), "%s", novaos_tr(&r->sc->st, "store_offline"));
    g_idle_add(on_store_fetch_done, r);
    return NULL;
}

static void store_start_fetch(StoreCtx *sc) {
    if (!sc || sc->busy) return;
    if (GTK_IS_WIDGET(sc->refresh_btn)) gtk_widget_set_sensitive(sc->refresh_btn, FALSE);
    gtk_label_set_text(GTK_LABEL(sc->status), novaos_tr(&sc->st, "store_connecting"));
    StoreFetchResult *r = g_new0(StoreFetchResult, 1);
    r->sc = sc;
    g_thread_unref(g_thread_new("nosp-catalog", store_fetch_thread, r));
}

static void on_store_refresh(GtkButton *b, StoreCtx *sc) {
    (void)b;
    store_start_fetch(sc);
}

static void on_store_search(GtkEditable *e, StoreCtx *sc) {
    (void)e;
    store_populate(sc);
}

static void on_store_destroy(GtkWidget *w, StoreCtx *sc) {
    (void)w;
    sc->alive = false;
}

static void build_app_store(GtkWidget *body, const NovaState *st) {
    StoreCtx *sc = g_new0(StoreCtx, 1);
    sc->st = *st;
    sc->alive = true;

    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    sc->root_box = box;
    g_signal_connect(box, "destroy", G_CALLBACK(on_store_destroy), sc);
    gtk_widget_set_margin_start(box, 16); gtk_widget_set_margin_end(box, 16);
    gtk_widget_set_margin_top(box, 12); gtk_widget_set_margin_bottom(box, 14);
    gtk_box_pack_start(GTK_BOX(box),
                       na_make_title_row(novaos_tr(st, "store_title"), novaos_tr(st, "store_sub")),
                       FALSE, FALSE, 0);

    GtkWidget *toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    sc->search_ent = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(sc->search_ent), novaos_tr(st, "store_search"));
    g_signal_connect(sc->search_ent, "changed", G_CALLBACK(on_store_search), sc);
    sc->refresh_btn = gtk_button_new_with_label(novaos_tr(st, "store_refresh"));
    g_signal_connect(sc->refresh_btn, "clicked", G_CALLBACK(on_store_refresh), sc);
    gtk_box_pack_start(GTK_BOX(toolbar), sc->search_ent, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(toolbar), sc->refresh_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), toolbar, FALSE, FALSE, 0);

    sc->status = gtk_label_new(novaos_tr(st, "store_connecting"));
    gtk_widget_set_halign(sc->status, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(box), sc->status, FALSE, FALSE, 0);

    sc->prog = gtk_progress_bar_new();
    gtk_progress_bar_set_show_text(GTK_PROGRESS_BAR(sc->prog), TRUE);
    gtk_widget_set_no_show_all(sc->prog, TRUE);
    gtk_box_pack_start(GTK_BOX(box), sc->prog, FALSE, FALSE, 0);

    GtkWidget *scr = gtk_scrolled_window_new(NULL, NULL);
    sc->list = gtk_list_box_new();
    gtk_container_add(GTK_CONTAINER(scr), sc->list);
    gtk_box_pack_start(GTK_BOX(box), scr, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(body), box, TRUE, TRUE, 0);

    store_start_fetch(sc);
}

/* ==================== 4. TASK MANAGER & DISK MANAGER ==================== */
#ifndef NOVAOS_CORE_ONLY
typedef struct { GtkWidget *lbl, *tv, *pid_ent; } SysMonCtx;
static gboolean sysmon_refresh(gpointer ud) {
    SysMonCtx *sm = ud;
    if (!GTK_IS_WIDGET(sm->tv)) return FALSE;
    char cpu[128], ram[128];
    novaos_detect_cpu(cpu, sizeof(cpu)); novaos_detect_ram(ram, sizeof(ram));
    char hdr[320]; snprintf(hdr, sizeof(hdr), "CPU: %s   |   RAM: %s", cpu, ram);
    gtk_label_set_text(GTK_LABEL(sm->lbl), hdr);
    char *ps = na_capture_cmd("ps -eo pid,pcpu,pmem,comm --sort=-pcpu | head -30");
    na_set_textview(sm->tv, ps); g_free(ps);
    return TRUE;
}
static void on_kill_pid(GtkButton *b, SysMonCtx *sm) {
    (void)b; int pid = atoi(gtk_entry_get_text(GTK_ENTRY(sm->pid_ent)));
    if (pid > 1) { kill(pid, SIGTERM); sysmon_refresh(sm); }
}
static void build_app_sysmonitor(GtkWidget *body, const NovaState *st) {
    (void)st; SysMonCtx *sm = g_new0(SysMonCtx, 1);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_start(box, 16); gtk_widget_set_margin_end(box, 16); gtk_widget_set_margin_top(box, 12); gtk_widget_set_margin_bottom(box, 14);
    gtk_box_pack_start(GTK_BOX(box), na_make_title_row("Task Manager", "Real /proc CPU, RAM & process monitor"), FALSE, FALSE, 0);
    sm->lbl = gtk_label_new(""); gtk_widget_set_halign(sm->lbl, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(box), sm->lbl, FALSE, FALSE, 0);
    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    sm->tv = gtk_text_view_new(); gtk_text_view_set_editable(GTK_TEXT_VIEW(sm->tv), FALSE); gtk_text_view_set_monospace(GTK_TEXT_VIEW(sm->tv), TRUE);
    gtk_container_add(GTK_CONTAINER(sc), sm->tv);
    gtk_box_pack_start(GTK_BOX(box), sc, TRUE, TRUE, 0);
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    sm->pid_ent = gtk_entry_new(); gtk_entry_set_placeholder_text(GTK_ENTRY(sm->pid_ent), "PID to end");
    GtkWidget *kb = gtk_button_new_with_label("End Process");
    g_signal_connect(kb, "clicked", G_CALLBACK(on_kill_pid), sm);
    gtk_box_pack_start(GTK_BOX(row), sm->pid_ent, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), kb, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), row, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(body), box, TRUE, TRUE, 0);
    sysmon_refresh(sm);
    g_timeout_add_seconds(2, sysmon_refresh, sm);
}

static void on_disk_ref(GtkButton *b, GtkWidget *tv) {
    (void)b;
    char *out = na_capture_cmd("echo '=== Block Devices (lsblk) ===' && lsblk -o NAME,SIZE,TYPE,FSTYPE,MOUNTPOINT,MODEL && echo '' && echo '=== Filesystems (df -h) ===' && df -h");
    na_set_textview(tv, out); g_free(out);
}
static void build_app_diskutil(GtkWidget *body, const NovaState *st) {
    (void)st;
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_start(box, 16); gtk_widget_set_margin_end(box, 16); gtk_widget_set_margin_top(box, 12); gtk_widget_set_margin_bottom(box, 14);
    gtk_box_pack_start(GTK_BOX(box), na_make_title_row("Disk Manager", "Live lsblk partitions & df storage"), FALSE, FALSE, 0);
    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    GtkWidget *tv = gtk_text_view_new(); gtk_text_view_set_editable(GTK_TEXT_VIEW(tv), FALSE); gtk_text_view_set_monospace(GTK_TEXT_VIEW(tv), TRUE);
    gtk_container_add(GTK_CONTAINER(sc), tv);
    GtkWidget *rf = gtk_button_new_with_label("Refresh Disks");
    g_signal_connect(rf, "clicked", G_CALLBACK(on_disk_ref), tv);
    gtk_box_pack_start(GTK_BOX(box), rf, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), sc, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(body), box, TRUE, TRUE, 0);
    on_disk_ref(NULL, tv);
}

/* ==================== 5. NETTOOLS, DEVTOOLS, WEATHER ==================== */
typedef struct { GtkWidget *host, *tv; } NetCtx;
static void on_net_ping(GtkButton *b, NetCtx *n) {
    (void)b; char cmd[512]; snprintf(cmd, sizeof(cmd), "ping -c 4 '%s' 2>&1", gtk_entry_get_text(GTK_ENTRY(n->host)));
    char *o = na_capture_cmd(cmd); na_set_textview(n->tv, o); g_free(o);
}
static void on_net_dns(GtkButton *b, NetCtx *n) {
    (void)b; char cmd[512]; snprintf(cmd, sizeof(cmd), "(nslookup '%s' 2>&1 || getent hosts '%s' 2>&1)", gtk_entry_get_text(GTK_ENTRY(n->host)), gtk_entry_get_text(GTK_ENTRY(n->host)));
    char *o = na_capture_cmd(cmd); na_set_textview(n->tv, o); g_free(o);
}
static void on_net_rt(GtkButton *b, NetCtx *n) {
    (void)b; char *o = na_capture_cmd("ip route 2>&1 && echo '--- Sockets ---' && cat /proc/net/tcp | head -20");
    na_set_textview(n->tv, o); g_free(o);
}
static void build_app_nettools(GtkWidget *body, const NovaState *st) {
    (void)st; NetCtx *n = g_new0(NetCtx, 1);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_start(box, 16); gtk_widget_set_margin_end(box, 16); gtk_widget_set_margin_top(box, 12); gtk_widget_set_margin_bottom(box, 14);
    gtk_box_pack_start(GTK_BOX(box), na_make_title_row("NetTools", "Real ping, DNS & Linux routing diagnostics"), FALSE, FALSE, 0);
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    n->host = gtk_entry_new(); gtk_entry_set_text(GTK_ENTRY(n->host), "1.1.1.1");
    GtkWidget *bp = gtk_button_new_with_label("Ping"); gtk_style_context_add_class(gtk_widget_get_style_context(bp), "primary");
    GtkWidget *bd = gtk_button_new_with_label("DNS Lookup");
    GtkWidget *br = gtk_button_new_with_label("Routes");
    g_signal_connect(bp, "clicked", G_CALLBACK(on_net_ping), n);
    g_signal_connect(bd, "clicked", G_CALLBACK(on_net_dns), n);
    g_signal_connect(br, "clicked", G_CALLBACK(on_net_rt), n);
    gtk_box_pack_start(GTK_BOX(row), n->host, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(row), bp, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), bd, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), br, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), row, FALSE, FALSE, 0);
    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    n->tv = gtk_text_view_new(); gtk_text_view_set_editable(GTK_TEXT_VIEW(n->tv), FALSE); gtk_text_view_set_monospace(GTK_TEXT_VIEW(n->tv), TRUE);
    gtk_container_add(GTK_CONTAINER(sc), n->tv);
    gtk_box_pack_start(GTK_BOX(box), sc, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(body), box, TRUE, TRUE, 0);
}

static void on_dev_fetch(GtkButton *b, NetCtx *d) {
    (void)b;
    const char *url = gtk_entry_get_text(GTK_ENTRY(d->host));
    NovaHttpResp r;
    if (novaos_http_get(url, &r, 10)) {
        char *hdr = g_strdup_printf("HTTP %ld (%zu bytes):\n\n%s", r.http_code, r.len, r.data ? r.data : "");
        na_set_textview(d->tv, hdr); g_free(hdr);
    } else {
        na_set_textview(d->tv, r.error);
    }
    novaos_http_free(&r);
}
static void build_app_devtools(GtkWidget *body, const NovaState *st) {
    (void)st; NetCtx *d = g_new0(NetCtx, 1);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_start(box, 16); gtk_widget_set_margin_end(box, 16); gtk_widget_set_margin_top(box, 12); gtk_widget_set_margin_bottom(box, 14);
    gtk_box_pack_start(GTK_BOX(box), na_make_title_row("DevTools", "libcurl HTTP/REST API Inspector"), FALSE, FALSE, 0);
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    d->host = gtk_entry_new(); gtk_entry_set_text(GTK_ENTRY(d->host), "https://api.github.com");
    GtkWidget *go = gtk_button_new_with_label("Send GET"); gtk_style_context_add_class(gtk_widget_get_style_context(go), "primary");
    g_signal_connect(go, "clicked", G_CALLBACK(on_dev_fetch), d);
    gtk_box_pack_start(GTK_BOX(row), d->host, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(row), go, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), row, FALSE, FALSE, 0);
    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    d->tv = gtk_text_view_new(); gtk_text_view_set_editable(GTK_TEXT_VIEW(d->tv), FALSE); gtk_text_view_set_monospace(GTK_TEXT_VIEW(d->tv), TRUE);
    gtk_container_add(GTK_CONTAINER(sc), d->tv);
    gtk_box_pack_start(GTK_BOX(box), sc, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(body), box, TRUE, TRUE, 0);
}

static void on_weather_go(GtkButton *b, NetCtx *w) {
    (void)b;
    const char *city = gtk_entry_get_text(GTK_ENTRY(w->host));
    char gurl[512]; gchar *esc = g_uri_escape_string(city && *city ? city : "Chicago", NULL, FALSE);
    snprintf(gurl, sizeof(gurl), "https://geocoding-api.open-meteo.com/v1/search?name=%s&count=1", esc);
    g_free(esc);
    NovaHttpResp gr;
    if (!novaos_http_get(gurl, &gr, 8) || !gr.data) { na_set_textview(w->tv, "Weather offline / lookup failed."); novaos_http_free(&gr); return; }
    NovaJson *gj = nj_parse(gr.data); novaos_http_free(&gr);
    NovaJson *res = nj_obj_get(gj, "results");
    if (!res || res->type != NJ_ARRAY || res->count == 0) { na_set_textview(w->tv, "City not found."); nj_free(gj); return; }
    NovaJson *first = res->items[0];
    double lat = nj_obj_num(first, "latitude", 41.88), lon = nj_obj_num(first, "longitude", -87.63);
    const char *cname = nj_obj_str(first, "name", city);
    const char *ctry = nj_obj_str(first, "country", "");
    char wurl[512]; snprintf(wurl, sizeof(wurl), "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f&current_weather=true&temperature_unit=fahrenheit", lat, lon);
    NovaHttpResp wr;
    if (novaos_http_get(wurl, &wr, 8) && wr.data) {
        NovaJson *wj = nj_parse(wr.data);
        NovaJson *cw = nj_obj_get(wj, "current_weather");
        double temp = nj_obj_num(cw, "temperature", 0), wind = nj_obj_num(cw, "windspeed", 0);
        char buf[512]; snprintf(buf, sizeof(buf), "Location: %s, %s (%.2f, %.2f)\nTemperature: %.1f F\nWind Speed: %.1f km/h\n", cname, ctry, lat, lon, temp, wind);
        na_set_textview(w->tv, buf);
        nj_free(wj);
    } else na_set_textview(w->tv, "Failed to fetch forecast.");
    novaos_http_free(&wr); nj_free(gj);
}
static void build_app_weather(GtkWidget *body, const NovaState *st) {
    (void)st; NetCtx *w = g_new0(NetCtx, 1);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_start(box, 16); gtk_widget_set_margin_end(box, 16); gtk_widget_set_margin_top(box, 12); gtk_widget_set_margin_bottom(box, 14);
    gtk_box_pack_start(GTK_BOX(box), na_make_title_row("Weather", "Live Open-Meteo telemetry via libcurl"), FALSE, FALSE, 0);
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    w->host = gtk_entry_new(); gtk_entry_set_text(GTK_ENTRY(w->host), "Chicago");
    GtkWidget *go = gtk_button_new_with_label("Check Weather"); gtk_style_context_add_class(gtk_widget_get_style_context(go), "primary");
    g_signal_connect(go, "clicked", G_CALLBACK(on_weather_go), w);
    gtk_box_pack_start(GTK_BOX(row), w->host, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(row), go, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), row, FALSE, FALSE, 0);
    w->tv = gtk_text_view_new(); gtk_text_view_set_editable(GTK_TEXT_VIEW(w->tv), FALSE);
    gtk_box_pack_start(GTK_BOX(box), w->tv, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(body), box, TRUE, TRUE, 0);
    on_weather_go(NULL, w);
}

/* ==================== 6. NOTEPAD & CODE STUDIO ==================== */
typedef struct { GtkWidget *tv, *out, *lang, *path_lbl; char cur_path[512]; } EditorCtx;
static void on_ed_open(GtkButton *b, EditorCtx *e) {
    (void)b;
    GtkWidget *d = gtk_file_chooser_dialog_new("Open File", NULL, GTK_FILE_CHOOSER_ACTION_OPEN, "Cancel", GTK_RESPONSE_CANCEL, "Open", GTK_RESPONSE_ACCEPT, NULL);
    gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(d), novaos_storage_dir());
    if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
        char *fn = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
        gchar *cnt = NULL;
        if (fn && g_file_get_contents(fn, &cnt, NULL, NULL)) {
            na_set_textview(e->tv, cnt); g_free(cnt);
            snprintf(e->cur_path, sizeof(e->cur_path), "%s", fn);
            if (e->path_lbl) gtk_label_set_text(GTK_LABEL(e->path_lbl), fn);
        }
        g_free(fn);
    }
    gtk_widget_destroy(d);
}
static void on_ed_save(GtkButton *b, EditorCtx *e) {
    (void)b;
    if (!e->cur_path[0]) {
        GtkWidget *d = gtk_file_chooser_dialog_new("Save File", NULL, GTK_FILE_CHOOSER_ACTION_SAVE, "Cancel", GTK_RESPONSE_CANCEL, "Save", GTK_RESPONSE_ACCEPT, NULL);
        gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(d), novaos_storage_dir());
        gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(d), "untitled.txt");
        if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
            char *fn = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
            if (fn) { snprintf(e->cur_path, sizeof(e->cur_path), "%s", fn); g_free(fn); }
        }
        gtk_widget_destroy(d);
    }
    if (e->cur_path[0]) {
        char *txt = na_get_textview(e->tv);
        g_file_set_contents(e->cur_path, txt, -1, NULL);
        g_free(txt);
        if (e->path_lbl) gtk_label_set_text(GTK_LABEL(e->path_lbl), e->cur_path);
    }
}
static void on_code_run(GtkButton *b, EditorCtx *e) {
    (void)b;
    char *txt = na_get_textview(e->tv);
    int idx = gtk_combo_box_get_active(GTK_COMBO_BOX(e->lang));
    char *res = NULL;
    if (idx == 0) {
        g_file_set_contents("/tmp/nova_code.py", txt, -1, NULL);
        res = na_capture_cmd("python3 /tmp/nova_code.py 2>&1");
    } else if (idx == 1) {
        g_file_set_contents("/tmp/nova_code.c", txt, -1, NULL);
        res = na_capture_cmd("gcc /tmp/nova_code.c -o /tmp/nova_code_bin -lm 2>&1 && /tmp/nova_code_bin 2>&1");
    } else {
        g_file_set_contents("/tmp/nova_code.sh", txt, -1, NULL);
        res = na_capture_cmd("bash /tmp/nova_code.sh 2>&1");
    }
    na_set_textview(e->out, res); g_free(res); g_free(txt);
}
static void build_app_editor(GtkWidget *body, bool ide, const char *arg_path) {
    EditorCtx *e = g_new0(EditorCtx, 1);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_margin_start(box, 10); gtk_widget_set_margin_end(box, 10); gtk_widget_set_margin_top(box, 8); gtk_widget_set_margin_bottom(box, 10);
    GtkWidget *tb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *bo = gtk_button_new_with_label("Open");
    GtkWidget *bs = gtk_button_new_with_label("Save");
    g_signal_connect(bo, "clicked", G_CALLBACK(on_ed_open), e);
    g_signal_connect(bs, "clicked", G_CALLBACK(on_ed_save), e);
    gtk_box_pack_start(GTK_BOX(tb), bo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tb), bs, FALSE, FALSE, 0);
    if (ide) {
        e->lang = gtk_combo_box_text_new();
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(e->lang), "Python 3");
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(e->lang), "C (gcc)");
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(e->lang), "Bash");
        gtk_combo_box_set_active(GTK_COMBO_BOX(e->lang), 0);
        GtkWidget *br = gtk_button_new_with_label("▶ Run");
        gtk_style_context_add_class(gtk_widget_get_style_context(br), "primary");
        g_signal_connect(br, "clicked", G_CALLBACK(on_code_run), e);
        gtk_box_pack_start(GTK_BOX(tb), e->lang, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(tb), br, FALSE, FALSE, 0);
    }
    e->path_lbl = gtk_label_new("New document");
    gtk_box_pack_end(GTK_BOX(tb), e->path_lbl, FALSE, FALSE, 6);
    gtk_box_pack_start(GTK_BOX(box), tb, FALSE, FALSE, 0);

    e->tv = gtk_text_view_new();
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(e->tv), ide);
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(e->tv), GTK_WRAP_WORD_CHAR);
    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_container_add(GTK_CONTAINER(sc), e->tv);

    if (ide) {
        GtkWidget *pn = gtk_paned_new(GTK_ORIENTATION_VERTICAL);
        gtk_paned_set_position(GTK_PANED(pn), 320);
        e->out = gtk_text_view_new(); gtk_text_view_set_editable(GTK_TEXT_VIEW(e->out), FALSE); gtk_text_view_set_monospace(GTK_TEXT_VIEW(e->out), TRUE);
        GtkWidget *so = gtk_scrolled_window_new(NULL, NULL); gtk_container_add(GTK_CONTAINER(so), e->out);
        gtk_paned_add1(GTK_PANED(pn), sc); gtk_paned_add2(GTK_PANED(pn), so);
        gtk_box_pack_start(GTK_BOX(box), pn, TRUE, TRUE, 0);
        na_set_textview(e->tv, "print('Hello from Nova Code Studio!')\n");
    } else {
        gtk_box_pack_start(GTK_BOX(box), sc, TRUE, TRUE, 0);
    }
    if (arg_path && *arg_path) {
        gchar *cnt = NULL;
        if (g_file_get_contents(arg_path, &cnt, NULL, NULL)) {
            na_set_textview(e->tv, cnt); g_free(cnt);
            snprintf(e->cur_path, sizeof(e->cur_path), "%s", arg_path);
            gtk_label_set_text(GTK_LABEL(e->path_lbl), arg_path);
        }
    }
    gtk_box_pack_start(GTK_BOX(body), box, TRUE, TRUE, 0);
}

/* ==================== 7. TASKS, JOURNAL, BUDGET, STICKY NOTES ==================== */
typedef struct { GtkWidget *list, *ent, *amt; NovaJson *arr; char path[512]; int mode; } ListJsonCtx;
static void lj_refresh(ListJsonCtx *c) {
    GList *ch = gtk_container_get_children(GTK_CONTAINER(c->list));
    for (GList *l = ch; l; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(ch);
    if (c->arr && c->arr->type == NJ_ARRAY) {
        for (size_t i = 0; i < c->arr->count; i++) {
            const char *t = (c->arr->items[i] && c->arr->items[i]->sval) ? c->arr->items[i]->sval : "";
            GtkWidget *l = gtk_label_new(t ? t : "");
            gtk_widget_set_halign(l, GTK_ALIGN_START);
            gtk_widget_set_margin_top(l, 6); gtk_widget_set_margin_bottom(l, 6); gtk_widget_set_margin_start(l, 8);
            gtk_list_box_insert(GTK_LIST_BOX(c->list), l, -1);
        }
    }
    gtk_widget_show_all(c->list);
}
static void on_lj_add(GtkButton *b, ListJsonCtx *c) {
    (void)b;
    const char *txt = gtk_entry_get_text(GTK_ENTRY(c->ent));
    if (!txt || !*txt) return;
    char line[512];
    if (c->mode == 1 && c->amt) {
        snprintf(line, sizeof(line), "$%s  —  %s", gtk_entry_get_text(GTK_ENTRY(c->amt)), txt);
        gtk_entry_set_text(GTK_ENTRY(c->amt), "");
    } else if (c->mode == 2) {
        time_t now = time(NULL); struct tm tm; localtime_r(&now, &tm);
        char d[32]; strftime(d, sizeof(d), "%Y-%m-%d %H:%M", &tm);
        snprintf(line, sizeof(line), "[%s] %s", d, txt);
    } else {
        snprintf(line, sizeof(line), "%s", txt);
    }
    nj_array_add(c->arr, nj_new_string(line));
    nj_write_file(c->path, c->arr);
    gtk_entry_set_text(GTK_ENTRY(c->ent), "");
    lj_refresh(c);
}
static void build_app_list_json(GtkWidget *body, const char *title, const char *sub, const char *reljson, int mode) {
    ListJsonCtx *c = g_new0(ListJsonCtx, 1); c->mode = mode;
    snprintf(c->path, sizeof(c->path), "%s/%s", novaos_storage_dir(), reljson);
    c->arr = nj_parse_file(c->path);
    if (!c->arr || c->arr->type != NJ_ARRAY) c->arr = nj_new_array();
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_start(box, 16); gtk_widget_set_margin_end(box, 16); gtk_widget_set_margin_top(box, 12); gtk_widget_set_margin_bottom(box, 14);
    gtk_box_pack_start(GTK_BOX(box), na_make_title_row(title, sub), FALSE, FALSE, 0);
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    if (mode == 1) {
        c->amt = gtk_entry_new(); gtk_entry_set_placeholder_text(GTK_ENTRY(c->amt), "Amount (e.g. -24.50)");
        gtk_box_pack_start(GTK_BOX(row), c->amt, FALSE, FALSE, 0);
    }
    c->ent = gtk_entry_new(); gtk_entry_set_placeholder_text(GTK_ENTRY(c->ent), "Enter entry...");
    GtkWidget *add = gtk_button_new_with_label("Add"); gtk_style_context_add_class(gtk_widget_get_style_context(add), "primary");
    g_signal_connect(add, "clicked", G_CALLBACK(on_lj_add), c);
    gtk_box_pack_start(GTK_BOX(row), c->ent, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(row), add, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), row, FALSE, FALSE, 0);
    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    c->list = gtk_list_box_new();
    gtk_container_add(GTK_CONTAINER(sc), c->list);
    gtk_box_pack_start(GTK_BOX(box), sc, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(body), box, TRUE, TRUE, 0);
    lj_refresh(c);
}

/* ==================== 8. MEDIA APPS (RECORDER, VIDEO, DVD, MUSIC, PHOTOS, EXE->WINE64) ==================== */
typedef struct { GtkWidget *status; char last_wav[512]; pid_t rec_pid; } RecCtx;
static void on_rec_start(GtkButton *b, RecCtx *rc) {
    (void)b;
    if (rc->rec_pid > 0) return;
    snprintf(rc->last_wav, sizeof(rc->last_wav), "%s/Music/rec_%ld.wav", novaos_storage_dir(), (long)time(NULL));
    pid_t p = fork();
    if (p == 0) { execlp("arecord", "arecord", "-q", "-f", "cd", rc->last_wav, (char *)NULL); _exit(127); }
    rc->rec_pid = p;
    gtk_label_set_text(GTK_LABEL(rc->status), "Recording via ALSA arecord...");
}
static void on_rec_stop(GtkButton *b, RecCtx *rc) {
    (void)b;
    if (rc->rec_pid > 0) { kill(rc->rec_pid, SIGTERM); waitpid(rc->rec_pid, NULL, 0); rc->rec_pid = 0; }
    char msg[600]; snprintf(msg, sizeof(msg), "Saved: %s", rc->last_wav[0] ? rc->last_wav : "(none)");
    gtk_label_set_text(GTK_LABEL(rc->status), msg);
}
static void on_rec_play(GtkButton *b, RecCtx *rc) {
    (void)b; if (!rc->last_wav[0]) return;
    char cmd[600]; snprintf(cmd, sizeof(cmd), "aplay -q '%s' &", rc->last_wav); na_spawn_detached(cmd);
}
static void build_app_recorder(GtkWidget *body, const NovaState *st) {
    (void)st; RecCtx *rc = g_new0(RecCtx, 1);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_start(box, 18); gtk_widget_set_margin_end(box, 18); gtk_widget_set_margin_top(box, 16);
    gtk_box_pack_start(GTK_BOX(box), na_make_title_row("Voice Recorder", "Real ALSA arecord / aplay WAV studio"), FALSE, FALSE, 0);
    rc->status = gtk_label_new("Ready");
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *b1 = gtk_button_new_with_label("● Record"), *b2 = gtk_button_new_with_label("■ Stop"), *b3 = gtk_button_new_with_label("▶ Play Last");
    gtk_style_context_add_class(gtk_widget_get_style_context(b1), "primary");
    g_signal_connect(b1, "clicked", G_CALLBACK(on_rec_start), rc);
    g_signal_connect(b2, "clicked", G_CALLBACK(on_rec_stop), rc);
    g_signal_connect(b3, "clicked", G_CALLBACK(on_rec_play), rc);
    gtk_box_pack_start(GTK_BOX(row), b1, TRUE, TRUE, 0); gtk_box_pack_start(GTK_BOX(row), b2, TRUE, TRUE, 0); gtk_box_pack_start(GTK_BOX(row), b3, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(box), rc->status, FALSE, FALSE, 6);
    gtk_box_pack_start(GTK_BOX(box), row, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(body), box, TRUE, TRUE, 0);
}

static void on_mpv_pick(GtkButton *b, gpointer ud) {
    (void)b; bool audio_only = GPOINTER_TO_INT(ud) != 0;
    GtkWidget *d = gtk_file_chooser_dialog_new("Select Media File", NULL, GTK_FILE_CHOOSER_ACTION_OPEN, "Cancel", GTK_RESPONSE_CANCEL, "Play", GTK_RESPONSE_ACCEPT, NULL);
    gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(d), novaos_storage_dir());
    if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
        char *fn = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
        if (fn) {
            char cmd[768]; snprintf(cmd, sizeof(cmd), "mpv %s '%s' &", audio_only ? "--force-window" : "", fn);
            na_spawn_detached(cmd); g_free(fn);
        }
    }
    gtk_widget_destroy(d);
}
static void on_mpv_stop(GtkButton *b, gpointer ud) { (void)b; (void)ud; na_spawn_detached("pkill -TERM mpv 2>/dev/null || true"); }
static void on_dvd_play(GtkButton *b, gpointer ud) { (void)b; (void)ud; na_spawn_detached("mpv dvd:// --dvd-device=/dev/sr0 &"); }
static void on_dvd_eject(GtkButton *b, gpointer ud) { (void)b; (void)ud; na_spawn_detached("eject /dev/sr0 2>/dev/null || true"); }

static void build_app_media(GtkWidget *body, const char *mode, const char *arg_path) {
    bool is_dvd = strcmp(mode, "dvdplayer") == 0;
    bool is_music = strcmp(mode, "musicstudio") == 0;
    if (arg_path && *arg_path) {
        char cmd[768]; snprintf(cmd, sizeof(cmd), "mpv '%s' &", arg_path);
        na_spawn_detached(cmd);
    }
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_start(box, 18); gtk_widget_set_margin_end(box, 18); gtk_widget_set_margin_top(box, 16);
    gtk_box_pack_start(GTK_BOX(box), na_make_title_row(is_dvd ? "DVD Player" : is_music ? "Music Player" : "Video Player",
                                                       "Powered by native mpv media engine"), FALSE, FALSE, 0);
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    if (is_dvd) {
        GtkWidget *bp = gtk_button_new_with_label("▶ Play DVD (/dev/sr0)"), *be = gtk_button_new_with_label("⏏ Eject Disc");
        gtk_style_context_add_class(gtk_widget_get_style_context(bp), "primary");
        g_signal_connect(bp, "clicked", G_CALLBACK(on_dvd_play), NULL);
        g_signal_connect(be, "clicked", G_CALLBACK(on_dvd_eject), NULL);
        gtk_box_pack_start(GTK_BOX(row), bp, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(row), be, FALSE, FALSE, 0);
    } else {
        GtkWidget *bo = gtk_button_new_with_label("Open & Play File...");
        gtk_style_context_add_class(gtk_widget_get_style_context(bo), "primary");
        g_signal_connect(bo, "clicked", G_CALLBACK(on_mpv_pick), GINT_TO_POINTER(is_music ? 1 : 0));
        gtk_box_pack_start(GTK_BOX(row), bo, FALSE, FALSE, 0);
    }
    GtkWidget *bs = gtk_button_new_with_label("■ Stop mpv");
    g_signal_connect(bs, "clicked", G_CALLBACK(on_mpv_stop), NULL);
    gtk_box_pack_start(GTK_BOX(row), bs, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), row, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(body), box, TRUE, TRUE, 0);
}

static void img_load(GtkWidget *img, const char *path) {
    GdkPixbuf *pb = gdk_pixbuf_new_from_file_at_scale(path, 760, 500, TRUE, NULL);
    if (pb) { gtk_image_set_from_pixbuf(GTK_IMAGE(img), pb); g_object_unref(pb); }
}
static void on_img_open(GtkButton *b, GtkWidget *img) {
    (void)b;
    GtkWidget *d = gtk_file_chooser_dialog_new("Open Image", NULL, GTK_FILE_CHOOSER_ACTION_OPEN, "Cancel", GTK_RESPONSE_CANCEL, "Open", GTK_RESPONSE_ACCEPT, NULL);
    gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(d), novaos_storage_dir());
    if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
        char *fn = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
        if (fn) { img_load(img, fn); g_free(fn); }
    }
    gtk_widget_destroy(d);
}
static void build_app_imageviewer(GtkWidget *body, const char *arg_path) {
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_start(box, 12); gtk_widget_set_margin_end(box, 12); gtk_widget_set_margin_top(box, 10); gtk_widget_set_margin_bottom(box, 12);
    GtkWidget *img = gtk_image_new();
    GtkWidget *bo = gtk_button_new_with_label("Open Photo...");
    g_signal_connect(bo, "clicked", G_CALLBACK(on_img_open), img);
    gtk_box_pack_start(GTK_BOX(box), bo, FALSE, FALSE, 0);
    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_container_add(GTK_CONTAINER(sc), img);
    gtk_box_pack_start(GTK_BOX(box), sc, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(body), box, TRUE, TRUE, 0);
    if (arg_path && *arg_path) img_load(img, arg_path);
}

typedef struct { GtkWidget *path_ent, *status; } ExeCtx;
static void on_exe_pick(GtkButton *b, ExeCtx *ec) {
    (void)b;
    GtkWidget *d = gtk_file_chooser_dialog_new("Select Windows .EXE", NULL, GTK_FILE_CHOOSER_ACTION_OPEN, "Cancel", GTK_RESPONSE_CANCEL, "Select", GTK_RESPONSE_ACCEPT, NULL);
    gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(d), novaos_storage_dir());
    if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
        char *fn = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
        if (fn) { gtk_entry_set_text(GTK_ENTRY(ec->path_ent), fn); g_free(fn); }
    }
    gtk_widget_destroy(d);
}
static void on_exe_run(GtkButton *b, ExeCtx *ec) {
    (void)b;
    const char *p = gtk_entry_get_text(GTK_ENTRY(ec->path_ent));
    if (!p || !*p) return;
    char *base = g_path_get_basename(p);
    char nosp[512]; snprintf(nosp, sizeof(nosp), "%s/Packages/%s.NOSP", novaos_storage_dir(), base);
    char meta[1024]; snprintf(meta, sizeof(meta), "{\"format\":\"NOSP-WINE\",\"exe\":\"%s\"}", p);
    g_file_set_contents(nosp, meta, -1, NULL);
    char cmd[768]; snprintf(cmd, sizeof(cmd), "wine64 '%s' >/tmp/nova_wine.log 2>&1 &", p);
    na_spawn_detached(cmd);
    gtk_label_set_text(GTK_LABEL(ec->status), "Wrapped to .NOSP & launched via wine64!");
    g_free(base);
}
static void build_app_exetonosp(GtkWidget *body, const char *arg_path) {
    ExeCtx *ec = g_new0(ExeCtx, 1);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_start(box, 18); gtk_widget_set_margin_end(box, 18); gtk_widget_set_margin_top(box, 16);
    gtk_box_pack_start(GTK_BOX(box), na_make_title_row("EXE to NOSP (Wine64)", "Package & execute real Windows PE .exe binaries"), FALSE, FALSE, 0);
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    ec->path_ent = gtk_entry_new(); gtk_entry_set_placeholder_text(GTK_ENTRY(ec->path_ent), "/opt/novaos2/storage/Downloads/app.exe");
    if (arg_path && *arg_path) gtk_entry_set_text(GTK_ENTRY(ec->path_ent), arg_path);
    GtkWidget *bp = gtk_button_new_with_label("Browse...");
    GtkWidget *br = gtk_button_new_with_label("Wrap & Launch (wine64)");
    gtk_style_context_add_class(gtk_widget_get_style_context(br), "primary");
    g_signal_connect(bp, "clicked", G_CALLBACK(on_exe_pick), ec);
    g_signal_connect(br, "clicked", G_CALLBACK(on_exe_run), ec);
    gtk_box_pack_start(GTK_BOX(row), ec->path_ent, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(row), bp, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(row), br, FALSE, FALSE, 0);
    ec->status = gtk_label_new("Select a .exe file to wrap as .NOSP and launch in Wine64.");
    gtk_box_pack_start(GTK_BOX(box), row, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), ec->status, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(body), box, TRUE, TRUE, 0);
}
#endif /* !NOVAOS_CORE_ONLY */

/* ==================== MAIN DISPATCH ==================== */
int main(int argc, char *argv[]) {
    gtk_init(&argc, &argv);
    NovaState st; novaos_state_load(&st);
    novaos_ui_init_theme(&st);

    const char *app_id = "appstore";
    const char *arg = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--app") == 0 && i + 1 < argc) app_id = argv[++i];
        else if (strcmp(argv[i], "--arg") == 0 && i + 1 < argc) arg = argv[++i];
    }
#ifdef NOVAOS_ONLY_APP
    app_id = NOVAOS_ONLY_APP;
#define NA_WANT(id) (strcmp(NOVAOS_ONLY_APP, (id)) == 0)
#else
#define NA_WANT(id) (strcmp(app_id, (id)) == 0)
#endif

    int cnt = 0; const NovaAppDef *defs = novaos_all_apps(&cnt);
    const char *title = app_id;
    for (int i = 0; i < cnt; i++) {
        if (strcmp(defs[i].id, app_id) == 0) {
            title = novaos_app_name(&st, defs[i].id, defs[i].label);
            break;
        }
    }

    int w = 820, h = 580;
    if (strcmp(app_id, "calculator") == 0 || strcmp(app_id, "tictactoe") == 0 || strcmp(app_id, "pomodoro") == 0) { w = 440; h = 540; }
    else if (strcmp(app_id, "clock") == 0 || strcmp(app_id, "memory") == 0 || strcmp(app_id, "game2048") == 0) { w = 520; h = 560; }
    else if (strcmp(app_id, "terminal") == 0 || strcmp(app_id, "codeide") == 0 || strcmp(app_id, "paintstudio") == 0) { w = 900; h = 620; }

    GtkWidget *body = NULL;
    GtkWidget *win = novaos_create_window(title, w, h, &st, &body, NULL);
    g_signal_connect(win, "destroy", G_CALLBACK(gtk_main_quit), NULL);

    if (NA_WANT("wifi")) build_app_wifi(body, &st);
    else if (NA_WANT("appstore")) build_app_store(body, &st);
#if !defined(NOVAOS_CORE_ONLY) && (!defined(NOVAOS_ONLY_APP) || defined(NOVAOS_BUILD_TERMINAL))
    else if (NA_WANT("terminal")) build_app_terminal(win, body, &st);
#endif
#ifndef NOVAOS_CORE_ONLY
    else if (NA_WANT("sysmonitor")) build_app_sysmonitor(body, &st);
    else if (NA_WANT("diskutil")) build_app_diskutil(body, &st);
    else if (NA_WANT("nettools")) build_app_nettools(body, &st);
    else if (NA_WANT("devtools")) build_app_devtools(body, &st);
    else if (NA_WANT("weather")) build_app_weather(body, &st);
    else if (NA_WANT("notepad")) build_app_editor(body, false, arg);
    else if (NA_WANT("codeide")) build_app_editor(body, true, arg);
    else if (NA_WANT("tasks")) build_app_list_json(body, novaos_app_name(&st, "tasks", "Tasks"), "Documents/tasks.json", "Documents/tasks.json", 0);
    else if (NA_WANT("journal")) build_app_list_json(body, novaos_app_name(&st, "journal", "Journal"), "Documents/journal.json", "Documents/journal.json", 2);
    else if (NA_WANT("budget")) build_app_list_json(body, novaos_app_name(&st, "budget", "Home Budget"), "Documents/budget.json", "Documents/budget.json", 1);
    else if (NA_WANT("sticky")) build_app_list_json(body, novaos_app_name(&st, "sticky", "Sticky Notes"), "notes.json", "notes.json", 0);
    else if (NA_WANT("recorder")) build_app_recorder(body, &st);
    else if (NA_WANT("videoplayer") || NA_WANT("dvdplayer") || NA_WANT("musicstudio")) build_app_media(body, app_id, arg);
    else if (NA_WANT("imageviewer")) build_app_imageviewer(body, arg);
    else if (NA_WANT("exetonosp")) build_app_exetonosp(body, arg);
    else if (NA_WANT("calculator")) build_app_calculator(body, &st);
    else if (NA_WANT("clock")) build_app_clock(body, &st);
    else if (NA_WANT("calendar")) build_app_calendar(body, &st);
    else if (NA_WANT("paintstudio")) build_app_paintstudio(body, &st);
    else if (NA_WANT("snake")) build_app_snake(body, &st);
    else if (NA_WANT("mines")) build_app_mines(body, &st);
    else if (NA_WANT("game2048")) build_app_game2048(body, &st);
    else if (NA_WANT("tictactoe")) build_app_tictactoe(body, &st);
    else if (NA_WANT("memory")) build_app_memory(body, &st);
    else if (NA_WANT("colorstudio")) build_app_colorstudio(body, &st);
    else if (NA_WANT("qrlab")) build_app_qrlab(body, &st);
    else if (NA_WANT("pomodoro")) build_app_pomodoro(body, &st);
    else if (NA_WANT("converter")) build_app_converter(body, &st);
    else if (NA_WANT("piano")) build_app_piano(body, &st);
    else if (NA_WANT("markdown")) build_app_markdown(body, &st);
#endif
    else build_app_store(body, &st);

    gtk_widget_show_all(win);
    gtk_main();
    return 0;
}
