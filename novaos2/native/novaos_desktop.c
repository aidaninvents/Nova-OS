/*
 * novaos-browser - Native standalone Chrome/WebKit2GTK browser for Nova OS 2.00 Beta 5.
 * Uses Nova OS native window chrome, rounded corners, and downloads to Downloads/.
 */
#include "novaos_core.h"
#include <webkit2/webkit2.h>
#include <stdlib.h>
#include <string.h>
#include <execinfo.h>
#include <signal.h>
#include <unistd.h>

static void segv_handler(int sig) {
    void *arr[24];
    int n = backtrace(arr, 24);
    fprintf(stderr, "[novaos-browser] SIGNAL %d backtrace:\n", sig);
    backtrace_symbols_fd(arr, n, STDERR_FILENO);
    _exit(128 + sig);
}

typedef struct {
    NovaState st;
    GtkWidget *win;
    GtkWidget *title_lbl;
    GtkWidget *url_entry;
    GtkWidget *status_lbl;
    GtkWidget *notebook;
} NovaBrowserWin;

static NovaBrowserWin *g_bw = NULL;

static WebKitWebView *get_current_webview(NovaBrowserWin *bw) {
    gint idx = gtk_notebook_get_current_page(GTK_NOTEBOOK(bw->notebook));
    if (idx < 0) return NULL;
    return WEBKIT_WEB_VIEW(gtk_notebook_get_nth_page(GTK_NOTEBOOK(bw->notebook), idx));
}

static void on_uri_changed(WebKitWebView *wv, GParamSpec *pspec, NovaBrowserWin *bw) {
    (void)pspec;
    if (wv == get_current_webview(bw)) {
        const gchar *uri = webkit_web_view_get_uri(wv);
        if (uri) gtk_entry_set_text(GTK_ENTRY(bw->url_entry), uri);
    }
}

static void on_title_changed(WebKitWebView *wv, GParamSpec *pspec, NovaBrowserWin *bw) {
    (void)pspec;
    const gchar *t = webkit_web_view_get_title(wv);
    if (t && *t && g_utf8_validate(t, -1, NULL)) {
        GtkWidget *tab_lbl = gtk_notebook_get_tab_label(GTK_NOTEBOOK(bw->notebook), GTK_WIDGET(wv));
        if (tab_lbl && GTK_IS_LABEL(tab_lbl)) {
            gchar *short_t = g_utf8_substring(t, 0, MIN(g_utf8_strlen(t, -1), (glong)24));
            gtk_label_set_text(GTK_LABEL(tab_lbl), short_t);
            g_free(short_t);
        }
        if (wv == get_current_webview(bw) && bw->title_lbl) {
            char wt[256];
            snprintf(wt, sizeof(wt), "Nova Chrome — %s", t);
            gtk_label_set_text(GTK_LABEL(bw->title_lbl), wt);
        }
    }
}

static void on_switch_page(GtkNotebook *nb, GtkWidget *page, guint page_num, NovaBrowserWin *bw) {
    (void)nb; (void)page_num;
    if (!page || !WEBKIT_IS_WEB_VIEW(page)) return;
    const gchar *uri = webkit_web_view_get_uri(WEBKIT_WEB_VIEW(page));
    if (uri) gtk_entry_set_text(GTK_ENTRY(bw->url_entry), uri);
}

static void on_browser_load_changed(WebKitWebView *wv, WebKitLoadEvent ev, NovaBrowserWin *bw) {
    (void)wv;
    if (!bw || !bw->status_lbl) return;
    if (ev == WEBKIT_LOAD_STARTED || ev == WEBKIT_LOAD_COMMITTED) {
        gtk_label_set_text(GTK_LABEL(bw->status_lbl), novaos_tr(&bw->st, "loading"));
    } else if (ev == WEBKIT_LOAD_FINISHED) {
        gtk_label_set_text(GTK_LABEL(bw->status_lbl), novaos_tr(&bw->st, "ready"));
    }
}

static gboolean on_browser_load_failed(WebKitWebView *wv, WebKitLoadEvent ev, gchar *failing_uri, GError *error, NovaBrowserWin *bw) {
    (void)wv; (void)ev; (void)failing_uri;
    if (bw && bw->status_lbl) {
        gtk_label_set_text(GTK_LABEL(bw->status_lbl), error ? error->message : "Connection error");
    }
    return FALSE;
}

static void on_download_finished(WebKitDownload *dl, gpointer data) {
    (void)data;
    const gchar *dest = webkit_download_get_destination(dl);
    if (g_bw && g_bw->status_lbl && GTK_IS_LABEL(g_bw->status_lbl)) {
        gchar *base = dest ? g_path_get_basename(dest) : g_strdup("file");
        gchar *msg = g_strdup_printf("Saved Downloads/%s", base);
        gtk_label_set_text(GTK_LABEL(g_bw->status_lbl), msg);
        g_free(msg);
        g_free(base);
    }
}

static void on_download_failed(WebKitDownload *dl, GError *err, gpointer data) {
    (void)dl; (void)data;
    if (g_bw && g_bw->status_lbl && GTK_IS_LABEL(g_bw->status_lbl)) {
        gtk_label_set_text(GTK_LABEL(g_bw->status_lbl), err ? err->message : "Download failed");
    }
}

static gboolean on_download_decide_dest(WebKitDownload *dl, gchar *suggested_filename, gpointer data) {
    (void)data;
    char dl_dir[512];
    snprintf(dl_dir, sizeof(dl_dir), "%s/Downloads", novaos_storage_dir());
    g_mkdir_with_parents(dl_dir, 0755);
    const gchar *fname = (suggested_filename && *suggested_filename) ? suggested_filename : "download.bin";
    gchar *dest_path = g_build_filename(dl_dir, fname, NULL);
    gchar *dest_uri = g_filename_to_uri(dest_path, NULL, NULL);
    if (g_bw && g_bw->status_lbl && GTK_IS_LABEL(g_bw->status_lbl)) {
        gchar *msg = g_strdup_printf("Downloading %s...", fname);
        gtk_label_set_text(GTK_LABEL(g_bw->status_lbl), msg);
        g_free(msg);
    }
    webkit_download_set_destination(dl, dest_uri);
    g_free(dest_uri);
    g_free(dest_path);
    return TRUE;
}

static void on_download_started(WebKitWebContext *ctx, WebKitDownload *dl, gpointer data) {
    (void)ctx; (void)data;
    g_signal_connect(dl, "decide-destination", G_CALLBACK(on_download_decide_dest), NULL);
    g_signal_connect(dl, "finished", G_CALLBACK(on_download_finished), NULL);
    g_signal_connect(dl, "failed", G_CALLBACK(on_download_failed), NULL);
}

static void configure_webview_settings(WebKitWebView *wv) {
    WebKitSettings *st = webkit_web_view_get_settings(wv);
    webkit_settings_set_enable_javascript(st, TRUE);
    webkit_settings_set_enable_mediasource(st, TRUE);
    webkit_settings_set_enable_media_stream(st, TRUE);
    webkit_settings_set_enable_webaudio(st, TRUE);
    webkit_settings_set_enable_webgl(st, TRUE);
    webkit_settings_set_media_playback_requires_user_gesture(st, FALSE);
    webkit_settings_set_enable_page_cache(st, TRUE);
    webkit_settings_set_hardware_acceleration_policy(st, WEBKIT_HARDWARE_ACCELERATION_POLICY_ON_DEMAND);
    webkit_settings_set_user_agent(st,
        "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/130.0.0.0 Safari/537.36");
}

static void add_browser_tab(NovaBrowserWin *bw, const gchar *url) {
    WebKitWebView *wv = WEBKIT_WEB_VIEW(webkit_web_view_new());
    configure_webview_settings(wv);
    g_signal_connect(wv, "notify::uri", G_CALLBACK(on_uri_changed), bw);
    g_signal_connect(wv, "notify::title", G_CALLBACK(on_title_changed), bw);
    g_signal_connect(wv, "load-changed", G_CALLBACK(on_browser_load_changed), bw);
    g_signal_connect(wv, "load-failed", G_CALLBACK(on_browser_load_failed), bw);

    GtkWidget *tab_lbl = gtk_label_new("New Tab");
    gtk_notebook_append_page(GTK_NOTEBOOK(bw->notebook), GTK_WIDGET(wv), tab_lbl);
    gtk_widget_show_all(GTK_WIDGET(wv));
    gint idx = gtk_notebook_page_num(GTK_NOTEBOOK(bw->notebook), GTK_WIDGET(wv));
    gtk_notebook_set_current_page(GTK_NOTEBOOK(bw->notebook), idx);
    webkit_web_view_load_uri(wv, url);
}

static void on_url_activate(GtkEntry *entry, NovaBrowserWin *bw) {
    const gchar *txt = gtk_entry_get_text(entry);
    if (!txt || !*txt) return;
    gchar *url = NULL;
    if (g_str_has_prefix(txt, "http://") || g_str_has_prefix(txt, "https://") || g_str_has_prefix(txt, "file://")) {
        url = g_strdup(txt);
    } else if (strchr(txt, '.') && !strchr(txt, ' ')) {
        url = g_strdup_printf("https://%s", txt);
    } else {
        gchar *esc = g_uri_escape_string(txt, NULL, FALSE);
        url = g_strdup_printf("https://www.google.com/search?q=%s", esc);
        g_free(esc);
    }
    WebKitWebView *wv = get_current_webview(bw);
    if (wv) webkit_web_view_load_uri(wv, url);
    g_free(url);
}

static void on_back(GtkButton *b, NovaBrowserWin *bw) {
    (void)b;
    WebKitWebView *wv = get_current_webview(bw);
    if (wv && webkit_web_view_can_go_back(wv)) webkit_web_view_go_back(wv);
}
static void on_fwd(GtkButton *b, NovaBrowserWin *bw) {
    (void)b;
    WebKitWebView *wv = get_current_webview(bw);
    if (wv && webkit_web_view_can_go_forward(wv)) webkit_web_view_go_forward(wv);
}
static void on_reload(GtkButton *b, NovaBrowserWin *bw) {
    (void)b;
    WebKitWebView *wv = get_current_webview(bw);
    if (wv) webkit_web_view_reload(wv);
}
static void on_new_tab(GtkButton *b, NovaBrowserWin *bw) {
    (void)b;
    add_browser_tab(bw, "https://www.google.com");
}
static void on_close_tab(GtkButton *b, NovaBrowserWin *bw) {
    (void)b;
    gint n = gtk_notebook_get_n_pages(GTK_NOTEBOOK(bw->notebook));
    if (n > 1) {
        gint idx = gtk_notebook_get_current_page(GTK_NOTEBOOK(bw->notebook));
        gtk_notebook_remove_page(GTK_NOTEBOOK(bw->notebook), idx);
    }
}
static void on_yt_btn(GtkButton *b, NovaBrowserWin *bw) {
    (void)b;
    WebKitWebView *wv = get_current_webview(bw);
    if (wv) webkit_web_view_load_uri(wv, "https://www.youtube.com");
}
static void on_wiki_btn(GtkButton *b, NovaBrowserWin *bw) {
    (void)b;
    WebKitWebView *wv = get_current_webview(bw);
    if (wv) webkit_web_view_load_uri(wv, "https://www.wikipedia.org");
}

int main(int argc, char *argv[]) {
    signal(SIGSEGV, segv_handler);
    signal(SIGABRT, segv_handler);
    setenv("PULSE_SERVER", "unix:/run/pulse/native", 0);
    setenv("WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS", "1", 0);
    setenv("GST_PLUGIN_FEATURE_RANK", "openh264dec:MAX,avdec_h264:MAX,avdec_vp9:MAX,vp8dec:MAX,vp9dec:MAX", 0);

    gtk_init(&argc, &argv);

    NovaBrowserWin *bw = g_new0(NovaBrowserWin, 1);
    g_bw = bw;
    novaos_state_load(&bw->st);
    novaos_ui_init_theme(&bw->st);

    const char *start_url = "https://www.google.com";
    const char *win_title = "Nova Chrome";
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--title") == 0 && i + 1 < argc) {
            win_title = argv[++i];
        } else if (argv[i][0] != '-') {
            start_url = argv[i];
            if (strstr(start_url, "youtube.com")) win_title = "YouTube";
        }
    }

    WebKitWebContext *ctx = webkit_web_context_get_default();
    webkit_web_context_set_cache_model(ctx, WEBKIT_CACHE_MODEL_WEB_BROWSER);
    g_signal_connect(ctx, "download-started", G_CALLBACK(on_download_started), NULL);

    GtkWidget *body = NULL;
    bw->win = novaos_create_window(win_title, 1280, 820, &bw->st, &body, &bw->title_lbl);
    GdkScreen *bscr = gtk_widget_get_screen(bw->win);
    if (bscr) gtk_widget_set_visual(bw->win, gdk_screen_get_system_visual(bscr));
    g_signal_connect(bw->win, "destroy", G_CALLBACK(gtk_main_quit), NULL);

    GtkWidget *nav = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_set_margin_start(nav, 8);
    gtk_widget_set_margin_end(nav, 8);
    gtk_widget_set_margin_top(nav, 5);
    gtk_widget_set_margin_bottom(nav, 5);

    GtkWidget *b_back = gtk_button_new_with_label("←");
    GtkWidget *b_fwd  = gtk_button_new_with_label("→");
    GtkWidget *b_rel  = gtk_button_new_with_label("⟳");
    GtkWidget *b_wiki = gtk_button_new_with_label("Wiki");
    GtkWidget *b_yt   = gtk_button_new_with_label("YouTube");
    GtkWidget *b_tab  = gtk_button_new_with_label(novaos_tr(&bw->st, "new_tab"));
    GtkWidget *b_ctab = gtk_button_new_with_label(novaos_tr(&bw->st, "close_tab"));
    bw->url_entry = gtk_entry_new();
    gtk_entry_set_width_chars(GTK_ENTRY(bw->url_entry), 12);
    gtk_entry_set_text(GTK_ENTRY(bw->url_entry), start_url);
    bw->status_lbl = gtk_label_new(novaos_tr(&bw->st, "ready"));
    gtk_label_set_max_width_chars(GTK_LABEL(bw->status_lbl), 14);

    g_signal_connect(b_back, "clicked", G_CALLBACK(on_back), bw);
    g_signal_connect(b_fwd,  "clicked", G_CALLBACK(on_fwd), bw);
    g_signal_connect(b_rel,  "clicked", G_CALLBACK(on_reload), bw);
    g_signal_connect(b_wiki, "clicked", G_CALLBACK(on_wiki_btn), bw);
    g_signal_connect(b_yt,   "clicked", G_CALLBACK(on_yt_btn), bw);
    g_signal_connect(b_tab,  "clicked", G_CALLBACK(on_new_tab), bw);
    g_signal_connect(b_ctab, "clicked", G_CALLBACK(on_close_tab), bw);
    g_signal_connect(bw->url_entry, "activate", G_CALLBACK(on_url_activate), bw);

    gtk_box_pack_start(GTK_BOX(nav), b_back, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(nav), b_fwd,  FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(nav), b_rel,  FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(nav), bw->url_entry, TRUE, TRUE, 4);
    gtk_box_pack_start(GTK_BOX(nav), b_wiki, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(nav), b_yt,   FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(nav), b_tab,  FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(nav), b_ctab, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(nav), bw->status_lbl, FALSE, FALSE, 6);
    gtk_box_pack_start(GTK_BOX(body), nav, FALSE, FALSE, 0);

    bw->notebook = gtk_notebook_new();
    gtk_notebook_set_scrollable(GTK_NOTEBOOK(bw->notebook), TRUE);
    g_signal_connect(bw->notebook, "switch-page", G_CALLBACK(on_switch_page), bw);
    gtk_box_pack_start(GTK_BOX(body), bw->notebook, TRUE, TRUE, 0);

    add_browser_tab(bw, start_url);
    gtk_widget_show_all(bw->win);
    gtk_main();
    return 0;
}
