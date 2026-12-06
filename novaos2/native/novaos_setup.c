/*
 * novaos-setup - Native GTK3 + Cairo Out-Of-Box Setup Wizard for Nova OS 2.00 Beta 5.
 * Includes Language, Primary/Secondary Keyboard Layout, Activation/Quick Install,
 * Edition, Account/PIN, Target Disk (novaos-install-disk), and Live Desktop.
 */
#define _GNU_SOURCE
#include "novaos_core.h"
#include "novaos_json.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct {
    NovaState st;
    char disc_key[64];
    char entered_key[64];
    bool quick_install;
    bool no_launch_shell;
    int step; /* 0=lang, 10=kb, 1=key, 2=edition, 3=account, 4=disk */
    char selected_disk[64];

    GtkWidget *bg_win;
    GtkWidget *card;
    GtkWidget *stack;
    GtkWidget *title_lbl;
    GtkWidget *brand_lbl;

    /* Step 0: Language */
    GtkWidget *s0_lbl, *s0_sub, *s0_combo, *s0_live, *s0_inst;
    /* Step kb: Keyboard */
    GtkWidget *skb_lbl, *skb_sub, *skb_l1, *skb_c1, *skb_l2, *skb_c2, *skb_hint, *skb_back, *skb_next;
    /* Step 1: Product Key */
    GtkWidget *s1_lbl, *s1_sub, *s1_entry, *s1_err, *s1_nokey, *s1_back, *s1_next;
    /* Step 2: Edition */
    GtkWidget *s2_lbl, *s2_home_r, *s2_pro_r, *s2_back, *s2_next;
    /* Step 3: Account */
    GtkWidget *s3_lbl, *s3_ulbl, *s3_user, *s3_plbl, *s3_pin, *s3_skip, *s3_back, *s3_next;
    /* Step 4: Disk */
    GtkWidget *s4_lbl, *s4_list, *s4_back, *s4_inst;
    char disk_paths[16][64];
    int disk_count;
    int disk_sel_idx;

    /* Fullscreen installing view */
    GtkWidget *inst_overlay;
    GtkWidget *inst_status_lbl;
    GtkWidget *inst_done_box;
    GtkWidget *btn_reb, *btn_desk;
    guint poll_timer;
} SetupCtx;

static SetupCtx g_ctx;

static void refresh_i18n(SetupCtx *c) {
    const char *lg = c->st.language;
    gtk_label_set_text(GTK_LABEL(c->title_lbl), novaos_i18n_tr(lg, "setup_win_title"));
    gtk_label_set_text(GTK_LABEL(c->brand_lbl), novaos_i18n_tr(lg, "setup_win_title"));

    gtk_label_set_text(GTK_LABEL(c->s0_lbl), novaos_i18n_tr(lg, "lang_title"));
    gtk_label_set_text(GTK_LABEL(c->s0_sub), novaos_i18n_tr(lg, "lang_sub"));
    gtk_button_set_label(GTK_BUTTON(c->s0_live), novaos_i18n_tr(lg, "try_live"));
    gtk_button_set_label(GTK_BUTTON(c->s0_inst), novaos_i18n_tr(lg, "install_now"));

    gtk_label_set_text(GTK_LABEL(c->skb_lbl), novaos_i18n_tr(lg, "kb_title"));
    gtk_label_set_text(GTK_LABEL(c->skb_sub), novaos_i18n_tr(lg, "kb_sub"));
    gtk_label_set_text(GTK_LABEL(c->skb_l1), novaos_i18n_tr(lg, "kb_primary"));
    gtk_label_set_text(GTK_LABEL(c->skb_l2), novaos_i18n_tr(lg, "kb_second"));
    gtk_label_set_text(GTK_LABEL(c->skb_hint), novaos_i18n_tr(lg, "kb_hint"));
    gtk_button_set_label(GTK_BUTTON(c->skb_back), novaos_i18n_tr(lg, "back"));
    gtk_button_set_label(GTK_BUTTON(c->skb_next), novaos_i18n_tr(lg, "next"));

    gtk_label_set_text(GTK_LABEL(c->s1_lbl), novaos_i18n_tr(lg, "key_title"));
    gtk_label_set_text(GTK_LABEL(c->s1_sub), novaos_i18n_tr(lg, "key_sub"));
    gtk_button_set_label(GTK_BUTTON(c->s1_nokey), novaos_i18n_tr(lg, "no_key"));
    gtk_button_set_label(GTK_BUTTON(c->s1_back), novaos_i18n_tr(lg, "back"));
    gtk_button_set_label(GTK_BUTTON(c->s1_next), novaos_i18n_tr(lg, "next"));

    gtk_label_set_text(GTK_LABEL(c->s2_lbl), novaos_i18n_tr(lg, "ed_title"));
    gtk_button_set_label(GTK_BUTTON(c->s2_home_r), novaos_i18n_tr(lg, "ed_home"));
    gtk_button_set_label(GTK_BUTTON(c->s2_pro_r), novaos_i18n_tr(lg, "ed_pro"));
    gtk_button_set_label(GTK_BUTTON(c->s2_back), novaos_i18n_tr(lg, "back"));
    gtk_button_set_label(GTK_BUTTON(c->s2_next), novaos_i18n_tr(lg, "next"));

    gtk_label_set_text(GTK_LABEL(c->s3_lbl), novaos_i18n_tr(lg, "acct_title"));
    gtk_label_set_text(GTK_LABEL(c->s3_ulbl), novaos_i18n_tr(lg, "acct_user"));
    gtk_label_set_text(GTK_LABEL(c->s3_plbl), novaos_i18n_tr(lg, "acct_pin"));
    gtk_button_set_label(GTK_BUTTON(c->s3_skip), novaos_i18n_tr(lg, "no_thanks"));
    gtk_button_set_label(GTK_BUTTON(c->s3_back), novaos_i18n_tr(lg, "back"));
    gtk_button_set_label(GTK_BUTTON(c->s3_next), novaos_i18n_tr(lg, "next"));

    gtk_label_set_text(GTK_LABEL(c->s4_lbl), novaos_i18n_tr(lg, "disk_title"));
    gtk_button_set_label(GTK_BUTTON(c->s4_back), novaos_i18n_tr(lg, "back"));
    gtk_button_set_label(GTK_BUTTON(c->s4_inst), novaos_i18n_tr(lg, "install_now"));

    gtk_label_set_text(GTK_LABEL(c->inst_status_lbl), novaos_i18n_tr(lg, "inst_msg"));
    gtk_button_set_label(GTK_BUTTON(c->btn_reb), novaos_i18n_tr(lg, "restart_now"));
    gtk_button_set_label(GTK_BUTTON(c->btn_desk), novaos_i18n_tr(lg, "cont_desk"));
}

static void apply_kb_from_combos(SetupCtx *c) {
    const char *k1 = gtk_combo_box_get_active_id(GTK_COMBO_BOX(c->skb_c1));
    const char *k2 = gtk_combo_box_get_active_id(GTK_COMBO_BOX(c->skb_c2));
    snprintf(c->st.keyboard_layout, sizeof(c->st.keyboard_layout), "%s", k1 ? k1 : "us");
    if (k2 && strcmp(k2, "none") != 0 && strcmp(k2, c->st.keyboard_layout) != 0)
        snprintf(c->st.keyboard_layout_2, sizeof(c->st.keyboard_layout_2), "%s", k2);
    else
        c->st.keyboard_layout_2[0] = '\0';
    novaos_apply_keyboard(c->st.keyboard_layout, c->st.keyboard_layout_2);
}

static void launch_shell_and_quit(SetupCtx *c) {
    novaos_apply_keyboard(c->st.keyboard_layout, c->st.keyboard_layout_2);
    novaos_state_save(&c->st);
    if (!c->no_launch_shell) {
        pid_t p = fork();
        if (p == 0) {
            setsid();
            const char *bin = g_file_test("/usr/local/bin/novaos-shell", G_FILE_TEST_IS_EXECUTABLE)
                ? "/usr/local/bin/novaos-shell" : "./novaos-shell";
            execl(bin, bin, (char *)NULL);
            _exit(127);
        }
    }
    gtk_main_quit();
}

static void show_step(SetupCtx *c, int step) {
    c->step = step;
    char name[16];
    if (step == 10) snprintf(name, sizeof(name), "stepkb");
    else snprintf(name, sizeof(name), "step%d", step);
    gtk_stack_set_visible_child_name(GTK_STACK(c->stack), name);
    if (step == 1 && c->s1_entry) gtk_widget_grab_focus(c->s1_entry);
    else if (step == 2 && c->s2_next) gtk_widget_grab_focus(c->s2_next);
    else if (step == 3 && c->s3_skip) gtk_widget_grab_focus(c->s3_skip);
    else if (step == 4 && c->s4_inst) gtk_widget_grab_focus(c->s4_inst);
}

static void populate_disks(SetupCtx *c) {
    GList *ch = gtk_container_get_children(GTK_CONTAINER(c->s4_list));
    for (GList *it = ch; it; it = it->next) gtk_widget_destroy(GTK_WIDGET(it->data));
    g_list_free(ch);
    c->disk_count = 0;

    FILE *fp = popen("lsblk -b -d -n -o NAME,SIZE,MODEL,TRAN 2>/dev/null", "r");
    if (fp) {
        char line[256];
        while (fgets(line, sizeof(line), fp) && c->disk_count < 16) {
            char name[32] = {0}, size_s[32] = {0}, rest[160] = {0};
            if (sscanf(line, "%31s %31s %159[^\n]", name, size_s, rest) >= 2) {
                if (strncmp(name, "loop", 4) == 0 || strncmp(name, "sr", 2) == 0 ||
                    strncmp(name, "zram", 4) == 0 || strncmp(name, "fd", 2) == 0)
                    continue;
                unsigned long long bytes = strtoull(size_s, NULL, 10);
                double gb = (double)bytes / (1024.0 * 1024.0 * 1024.0);
                snprintf(c->disk_paths[c->disk_count], 64, "/dev/%s", name);
                char row_txt[256];
                g_strstrip(rest);
                snprintf(row_txt, sizeof(row_txt), "Drive %d: /dev/%s  (%.1f GB)  %s",
                         c->disk_count, name, gb, rest[0] ? rest : "Virtual/Fixed Disk");
                GtkWidget *lbl = gtk_label_new(row_txt);
                gtk_widget_set_halign(lbl, GTK_ALIGN_START);
                gtk_widget_set_margin_start(lbl, 10); gtk_widget_set_margin_end(lbl, 10);
                gtk_widget_set_margin_top(lbl, 8); gtk_widget_set_margin_bottom(lbl, 8);
                gtk_list_box_insert(GTK_LIST_BOX(c->s4_list), lbl, -1);
                c->disk_count++;
            }
        }
        pclose(fp);
    }
    if (c->disk_count == 0) {
        snprintf(c->disk_paths[0], 64, "/dev/sda");
        c->disk_count = 1;
        GtkWidget *lbl = gtk_label_new("Drive 0: /dev/sda (Virtual Disk)");
        gtk_widget_set_halign(lbl, GTK_ALIGN_START);
        gtk_widget_set_margin_top(lbl, 8); gtk_widget_set_margin_bottom(lbl, 8);
        gtk_list_box_insert(GTK_LIST_BOX(c->s4_list), lbl, -1);
    }
    gtk_widget_show_all(c->s4_list);
    GtkListBoxRow *first = gtk_list_box_get_row_at_index(GTK_LIST_BOX(c->s4_list), 0);
    if (first) gtk_list_box_select_row(GTK_LIST_BOX(c->s4_list), first);
    snprintf(c->selected_disk, sizeof(c->selected_disk), "%s", c->disk_paths[0]);
}

static void on_lang_changed(GtkComboBoxText *cb, gpointer data) {
    SetupCtx *c = (SetupCtx *)data;
    const char *id = gtk_combo_box_get_active_id(GTK_COMBO_BOX(cb));
    if (id) {
        snprintf(c->st.language, sizeof(c->st.language), "%s", id);
        const char *dkb = novaos_default_kb_for_lang(id);
        snprintf(c->st.keyboard_layout, sizeof(c->st.keyboard_layout), "%s", dkb);
        if (c->skb_c1) gtk_combo_box_set_active_id(GTK_COMBO_BOX(c->skb_c1), dkb);
        refresh_i18n(c);
    }
}

static void on_try_live(GtkButton *b, gpointer data) {
    (void)b;
    SetupCtx *c = (SetupCtx *)data;
    c->st.activated = false;
    c->st.activation_bypassed = true;
    c->st.oobe_done = true;
    launch_shell_and_quit(c);
}

static void on_s0_install(GtkButton *b, gpointer data) { (void)b; show_step((SetupCtx *)data, 10); }
static void on_kb_next(GtkButton *b, gpointer data) {
    (void)b;
    SetupCtx *c = (SetupCtx *)data;
    apply_kb_from_combos(c);
    show_step(c, 1);
}

static void on_s1_nokey(GtkButton *b, gpointer data) {
    (void)b;
    SetupCtx *c = (SetupCtx *)data;
    c->quick_install = true;
    c->entered_key[0] = '\0';
    c->st.activated = false;
    c->st.activation_bypassed = true;
    c->st.activation_key[0] = '\0';
    gtk_label_set_text(GTK_LABEL(c->s1_err), "");
    show_step(c, 2);
}

static void on_s1_next(GtkButton *b, gpointer data) {
    (void)b;
    SetupCtx *c = (SetupCtx *)data;
    const char *raw = gtk_entry_get_text(GTK_ENTRY(c->s1_entry));
    char ed[16] = {0};
    if (!novaos_validate_product_key(raw, c->disc_key, ed, sizeof(ed))) {
        gtk_label_set_text(GTK_LABEL(c->s1_err), novaos_i18n_tr(c->st.language, "key_err"));
        return;
    }
    gtk_label_set_text(GTK_LABEL(c->s1_err), "");
    c->quick_install = false;
    snprintf(c->entered_key, sizeof(c->entered_key), "%s", raw);
    c->st.activated = true;
    c->st.activation_bypassed = false;
    snprintf(c->st.activation_key, sizeof(c->st.activation_key), "%s", raw);
    snprintf(c->st.edition, sizeof(c->st.edition), "%s", ed);
    novaos_state_set_edition_apps(&c->st, ed);
    if (strcmp(ed, "Home") == 0) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(c->s2_home_r), TRUE);
    else gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(c->s2_pro_r), TRUE);
    show_step(c, 2);
}

static void on_s2_next(GtkButton *b, gpointer data) {
    (void)b;
    SetupCtx *c = (SetupCtx *)data;
    const char *ed = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(c->s2_home_r)) ? "Home" : "Pro";
    snprintf(c->st.edition, sizeof(c->st.edition), "%s", ed);
    novaos_state_set_edition_apps(&c->st, ed);
    show_step(c, 3);
}

static void on_s3_continue(SetupCtx *c, bool skip_pin) {
    const char *u = gtk_entry_get_text(GTK_ENTRY(c->s3_user));
    if (!skip_pin && u && *u) {
        snprintf(c->st.username, sizeof(c->st.username), "%s", u);
        g_strstrip(c->st.username);
        if (!c->st.username[0]) snprintf(c->st.username, sizeof(c->st.username), "User");
    } else {
        snprintf(c->st.username, sizeof(c->st.username), "User");
    }
    const char *pin = gtk_entry_get_text(GTK_ENTRY(c->s3_pin));
    if (!skip_pin && pin && *pin) {
        c->st.has_pin = true;
        novaos_hash_pin(pin, c->st.pin_hash, sizeof(c->st.pin_hash));
    } else {
        c->st.has_pin = false;
        c->st.pin_hash[0] = '\0';
    }
    c->st.oobe_done = true;
    populate_disks(c);
    show_step(c, 4);
}

static void on_s3_skip(GtkButton *b, gpointer data) { (void)b; on_s3_continue((SetupCtx *)data, true); }
static void on_s3_next(GtkButton *b, gpointer data) { (void)b; on_s3_continue((SetupCtx *)data, false); }

static void on_disk_row_sel(GtkListBox *lb, GtkListBoxRow *row, gpointer data) {
    (void)lb;
    SetupCtx *c = (SetupCtx *)data;
    if (!row) return;
    int idx = gtk_list_box_row_get_index(row);
    if (idx >= 0 && idx < c->disk_count) {
        c->disk_sel_idx = idx;
        snprintf(c->selected_disk, sizeof(c->selected_disk), "%s", c->disk_paths[idx]);
    }
}

static gboolean poll_install_progress(gpointer data) {
    SetupCtx *c = (SetupCtx *)data;
    NovaJson *j = nj_parse_file("/tmp/novaos_install_status.json");
    if (j) {
        const char *st_txt = nj_obj_str(j, "stage", "Installing Nova OS...");
        int pct = (int)nj_obj_num(j, "percent", 0);
        bool done = nj_obj_bool(j, "done", false);
        char msg[256];
        snprintf(msg, sizeof(msg), "%s (%d%%)", st_txt, pct);
        gtk_label_set_text(GTK_LABEL(c->inst_status_lbl), msg);
        nj_free(j);
        if (done) {
            gtk_widget_show_all(c->inst_done_box);
            if (c->btn_reb) gtk_widget_grab_focus(c->btn_reb);
            c->poll_timer = 0;
            return FALSE;
        }
    }
    return TRUE;
}

static void on_s4_install(GtkButton *b, gpointer data) {
    (void)b;
    SetupCtx *c = (SetupCtx *)data;
    c->st.oobe_done = true;
    novaos_state_save(&c->st);

    gtk_widget_hide(c->card);
    gtk_widget_show_all(c->inst_overlay);
    gtk_widget_hide(c->inst_done_box);

    if (g_file_test("/usr/local/sbin/novaos-install-disk", G_FILE_TEST_IS_EXECUTABLE) &&
        g_file_test(c->selected_disk, G_FILE_TEST_EXISTS)) {
        pid_t p = fork();
        if (p == 0) {
            setsid();
            execl("/usr/local/sbin/novaos-install-disk", "novaos-install-disk",
                  c->selected_disk, c->st.edition, c->st.language, c->entered_key,
                  c->st.keyboard_layout, c->st.keyboard_layout_2, (char *)NULL);
            _exit(127);
        }
        c->poll_timer = g_timeout_add(450, poll_install_progress, c);
    } else {
        g_file_set_contents("/tmp/novaos_install_status.json",
            "{\"running\":false,\"percent\":100,\"stage\":\"Quick Install complete!\",\"done\":true}", -1, NULL);
        c->poll_timer = g_timeout_add(500, poll_install_progress, c);
    }
}

static void on_reboot_btn(GtkButton *b, gpointer data) {
    (void)b; (void)data;
    g_file_set_contents("/tmp/.novaos_rebooting", "1", 1, NULL);
    if (system("reboot -f 2>/dev/null") != 0) gtk_main_quit();
}

static void on_cont_desk_btn(GtkButton *b, gpointer data) {
    (void)b;
    launch_shell_and_quit((SetupCtx *)data);
}

static gboolean on_setup_key(GtkWidget *w, GdkEventKey *ev, gpointer data) {
    (void)w;
    SetupCtx *c = (SetupCtx *)data;
    if (ev->keyval == GDK_KEY_Escape) {
        on_try_live(NULL, c);
        return TRUE;
    }
    if ((ev->keyval == GDK_KEY_Return || ev->keyval == GDK_KEY_KP_Enter) && c->step == 0) {
        if (gtk_widget_has_focus(c->s0_live)) { on_try_live(NULL, c); return TRUE; }
    }
    return FALSE;
}

static void on_back_step(GtkButton *b, gpointer data) {
    (void)b;
    show_step(&g_ctx, GPOINTER_TO_INT(data));
}

static gboolean on_bg_draw(GtkWidget *w, cairo_t *cr, gpointer data) {
    (void)data;
    GtkAllocation a;
    gtk_widget_get_allocation(w, &a);
    cairo_pattern_t *pat = cairo_pattern_create_linear(0, 0, a.width, a.height);
    cairo_pattern_add_color_stop_rgb(pat, 0.0, 0.0, 0.22, 0.45);
    cairo_pattern_add_color_stop_rgb(pat, 0.55, 0.0, 0.40, 0.72);
    cairo_pattern_add_color_stop_rgb(pat, 1.0, 0.0, 0.30, 0.55);
    cairo_set_source(cr, pat);
    cairo_paint(cr);
    cairo_pattern_destroy(pat);
    return FALSE;
}

static void setup_apply_css(void) {
    GtkCssProvider *cp = gtk_css_provider_new();
    gtk_css_provider_load_from_data(cp,
        ".setup-card { background: #FFFFFF; color: #111827; border-radius: 10px; }\n"
        ".setup-hdr { background: #FFFFFF; border-bottom: 1px solid #E5E7EB; padding: 10px 16px; }\n"
        ".setup-h1 { color: #0067B8; font-size: 20px; font-weight: bold; }\n"
        ".setup-inst-bg { background: #1B63AE; color: #FFFFFF; }\n"
        ".setup-inst-lbl { color: #FFFFFF; font-size: 26px; }\n"
        ".setup-btn-blue { background: #0067B8; color: #FFFFFF; font-weight: bold; border-radius: 4px; padding: 8px 20px; border: none; }\n"
        ".setup-btn-blue:hover { background: #005A9E; }\n"
        ".setup-link { background: transparent; color: #0067B8; border: none; }\n"
        ".setup-err { color: #DC2626; font-weight: bold; }\n",
        -1, NULL);
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),
        GTK_STYLE_PROVIDER(cp), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(cp);
}

static gboolean present_setup_cb(gpointer data) {
    SetupCtx *c = (SetupCtx *)data;
    if (c && c->bg_win && GTK_IS_WINDOW(c->bg_win)) {
        gtk_window_present(GTK_WINDOW(c->bg_win));
    }
    return FALSE;
}

int main(int argc, char *argv[]) {
    gtk_init(&argc, &argv);
    memset(&g_ctx, 0, sizeof(g_ctx));
    novaos_state_load(&g_ctx.st);
    char iso_l[32];
    novaos_iso_defaults(iso_l, sizeof(iso_l), g_ctx.disc_key, sizeof(g_ctx.disc_key));
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--no-launch-shell") == 0) g_ctx.no_launch_shell = true;
    }

    setup_apply_css();
    GdkScreen *scr = gdk_screen_get_default();
    int sw = scr ? gdk_screen_get_width(scr) : 1280;
    int sh = scr ? gdk_screen_get_height(scr) : 800;

    g_ctx.bg_win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_decorated(GTK_WINDOW(g_ctx.bg_win), FALSE);
    gtk_window_set_default_size(GTK_WINDOW(g_ctx.bg_win), sw, sh);
    gtk_window_move(GTK_WINDOW(g_ctx.bg_win), 0, 0);
    g_signal_connect(g_ctx.bg_win, "destroy", G_CALLBACK(gtk_main_quit), NULL);
    g_signal_connect(g_ctx.bg_win, "key-press-event", G_CALLBACK(on_setup_key), &g_ctx);

    GtkWidget *ov = gtk_overlay_new();
    gtk_container_add(GTK_CONTAINER(g_ctx.bg_win), ov);
    GtkWidget *bg_da = gtk_drawing_area_new();
    g_signal_connect(bg_da, "draw", G_CALLBACK(on_bg_draw), NULL);
    gtk_container_add(GTK_CONTAINER(ov), bg_da);

    g_ctx.card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_size_request(g_ctx.card, 780, 500);
    gtk_widget_set_halign(g_ctx.card, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(g_ctx.card, GTK_ALIGN_CENTER);
    gtk_style_context_add_class(gtk_widget_get_style_context(g_ctx.card), "setup-card");
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), g_ctx.card);

    GtkWidget *hdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(hdr), "setup-hdr");
    g_ctx.title_lbl = gtk_label_new("Nova OS 2.00 Setup");
    GtkWidget *b_close = gtk_button_new_with_label("✕");
    gtk_button_set_relief(GTK_BUTTON(b_close), GTK_RELIEF_NONE);
    g_signal_connect(b_close, "clicked", G_CALLBACK(on_try_live), &g_ctx);
    gtk_box_pack_start(GTK_BOX(hdr), g_ctx.title_lbl, FALSE, FALSE, 4);
    gtk_box_pack_end(GTK_BOX(hdr), b_close, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(g_ctx.card), hdr, FALSE, FALSE, 0);

    g_ctx.stack = gtk_stack_new();
    gtk_box_pack_start(GTK_BOX(g_ctx.card), g_ctx.stack, TRUE, TRUE, 0);

    /* Step 0: Language */
    GtkWidget *p0 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_container_set_border_width(GTK_CONTAINER(p0), 28);
    GtkWidget *brand = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    char lp[512]; novaos_asset_path(lp, sizeof(lp), "nova_n_transparent.png");
    GdkPixbuf *lpb = gdk_pixbuf_new_from_file_at_size(lp, 34, 34, NULL);
    if (lpb) { gtk_box_pack_start(GTK_BOX(brand), gtk_image_new_from_pixbuf(lpb), FALSE, FALSE, 0); g_object_unref(lpb); }
    g_ctx.brand_lbl = gtk_label_new("Nova OS 2.00 Setup");
    gtk_style_context_add_class(gtk_widget_get_style_context(g_ctx.brand_lbl), "setup-h1");
    gtk_box_pack_start(GTK_BOX(brand), g_ctx.brand_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p0), brand, FALSE, FALSE, 0);

    g_ctx.s0_lbl = gtk_label_new(""); gtk_widget_set_halign(g_ctx.s0_lbl, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(p0), g_ctx.s0_lbl, FALSE, FALSE, 4);
    g_ctx.s0_combo = gtk_combo_box_text_new();
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(g_ctx.s0_combo), "en-US", "English (United States)");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(g_ctx.s0_combo), "es-ES", "Español (España / Latinoamérica)");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(g_ctx.s0_combo), "it-IT", "Italiano (Italia)");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(g_ctx.s0_combo), "fr-FR", "Français (France)");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(g_ctx.s0_combo), "de-DE", "Deutsch (Deutschland)");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(g_ctx.s0_combo), "ja-JP", "日本語 (日本)");
    gtk_combo_box_set_active_id(GTK_COMBO_BOX(g_ctx.s0_combo), g_ctx.st.language);
    g_signal_connect(g_ctx.s0_combo, "changed", G_CALLBACK(on_lang_changed), &g_ctx);
    gtk_box_pack_start(GTK_BOX(p0), g_ctx.s0_combo, FALSE, FALSE, 0);
    g_ctx.s0_sub = gtk_label_new(""); gtk_widget_set_halign(g_ctx.s0_sub, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(p0), g_ctx.s0_sub, FALSE, FALSE, 4);

    GtkWidget *f0 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    g_ctx.s0_live = gtk_button_new_with_label("Try Live Desktop");
    g_ctx.s0_inst = gtk_button_new_with_label("Install Now");
    gtk_style_context_add_class(gtk_widget_get_style_context(g_ctx.s0_inst), "setup-btn-blue");
    g_signal_connect(g_ctx.s0_live, "clicked", G_CALLBACK(on_try_live), &g_ctx);
    g_signal_connect(g_ctx.s0_inst, "clicked", G_CALLBACK(on_s0_install), &g_ctx);
    gtk_box_pack_start(GTK_BOX(f0), g_ctx.s0_live, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(f0), g_ctx.s0_inst, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(p0), f0, FALSE, FALSE, 0);
    gtk_stack_add_named(GTK_STACK(g_ctx.stack), p0, "step0");

    /* Step kb: Keyboard Layout & Optional 2nd Layout */
    GtkWidget *pkb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(pkb), 28);
    g_ctx.skb_lbl = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(g_ctx.skb_lbl), "setup-h1");
    gtk_widget_set_halign(g_ctx.skb_lbl, GTK_ALIGN_START);
    g_ctx.skb_sub = gtk_label_new(""); gtk_widget_set_halign(g_ctx.skb_sub, GTK_ALIGN_START);
    g_ctx.skb_l1 = gtk_label_new(""); gtk_widget_set_halign(g_ctx.skb_l1, GTK_ALIGN_START);
    g_ctx.skb_c1 = gtk_combo_box_text_new();
    g_ctx.skb_l2 = gtk_label_new(""); gtk_widget_set_halign(g_ctx.skb_l2, GTK_ALIGN_START);
    g_ctx.skb_c2 = gtk_combo_box_text_new();
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(g_ctx.skb_c2), "none", novaos_i18n_tr(g_ctx.st.language, "kb_none"));
    int kcnt = 0; const NovaKbLayout *kbs = novaos_kb_layouts(&kcnt);
    for (int i = 0; i < kcnt; i++) {
        gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(g_ctx.skb_c1), kbs[i].code, kbs[i].label);
        gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(g_ctx.skb_c2), kbs[i].code, kbs[i].label);
    }
    gtk_combo_box_set_active_id(GTK_COMBO_BOX(g_ctx.skb_c1), g_ctx.st.keyboard_layout);
    gtk_combo_box_set_active_id(GTK_COMBO_BOX(g_ctx.skb_c2), g_ctx.st.keyboard_layout_2[0] ? g_ctx.st.keyboard_layout_2 : "none");
    g_ctx.skb_hint = gtk_label_new(""); gtk_widget_set_halign(g_ctx.skb_hint, GTK_ALIGN_START);

    gtk_box_pack_start(GTK_BOX(pkb), g_ctx.skb_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(pkb), g_ctx.skb_sub, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(pkb), g_ctx.skb_l1, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(pkb), g_ctx.skb_c1, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(pkb), g_ctx.skb_l2, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(pkb), g_ctx.skb_c2, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(pkb), g_ctx.skb_hint, FALSE, FALSE, 4);

    GtkWidget *fkb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    g_ctx.skb_back = gtk_button_new_with_label("Back");
    g_ctx.skb_next = gtk_button_new_with_label("Next");
    gtk_style_context_add_class(gtk_widget_get_style_context(g_ctx.skb_next), "setup-btn-blue");
    g_signal_connect(g_ctx.skb_back, "clicked", G_CALLBACK(on_back_step), GINT_TO_POINTER(0));
    g_signal_connect(g_ctx.skb_next, "clicked", G_CALLBACK(on_kb_next), &g_ctx);
    gtk_box_pack_start(GTK_BOX(fkb), g_ctx.skb_back, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(fkb), g_ctx.skb_next, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(pkb), fkb, FALSE, FALSE, 0);
    gtk_stack_add_named(GTK_STACK(g_ctx.stack), pkb, "stepkb");

    /* Step 1: Product Key */
    GtkWidget *p1 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_container_set_border_width(GTK_CONTAINER(p1), 28);
    g_ctx.s1_lbl = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(g_ctx.s1_lbl), "setup-h1");
    gtk_widget_set_halign(g_ctx.s1_lbl, GTK_ALIGN_START);
    g_ctx.s1_sub = gtk_label_new(""); gtk_widget_set_halign(g_ctx.s1_sub, GTK_ALIGN_START);
    g_ctx.s1_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(g_ctx.s1_entry), "NOVA2-XXXXX-XXXXX-XXXXX-XXXXX");
    g_ctx.s1_err = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(g_ctx.s1_err), "setup-err");
    gtk_widget_set_halign(g_ctx.s1_err, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(p1), g_ctx.s1_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p1), g_ctx.s1_sub, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p1), g_ctx.s1_entry, FALSE, FALSE, 6);
    gtk_box_pack_start(GTK_BOX(p1), g_ctx.s1_err, FALSE, FALSE, 0);

    GtkWidget *f1 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    g_ctx.s1_back = gtk_button_new_with_label("Back");
    g_ctx.s1_nokey = gtk_button_new_with_label("I don't have a product key");
    gtk_style_context_add_class(gtk_widget_get_style_context(g_ctx.s1_nokey), "setup-link");
    g_ctx.s1_next = gtk_button_new_with_label("Next");
    gtk_style_context_add_class(gtk_widget_get_style_context(g_ctx.s1_next), "setup-btn-blue");
    g_signal_connect(g_ctx.s1_back, "clicked", G_CALLBACK(on_back_step), GINT_TO_POINTER(10));
    g_signal_connect(g_ctx.s1_nokey, "clicked", G_CALLBACK(on_s1_nokey), &g_ctx);
    g_signal_connect(g_ctx.s1_next, "clicked", G_CALLBACK(on_s1_next), &g_ctx);
    gtk_box_pack_start(GTK_BOX(f1), g_ctx.s1_back, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(f1), g_ctx.s1_nokey, FALSE, FALSE, 8);
    gtk_box_pack_end(GTK_BOX(f1), g_ctx.s1_next, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(p1), f1, FALSE, FALSE, 0);
    gtk_stack_add_named(GTK_STACK(g_ctx.stack), p1, "step1");

    /* Step 2: Edition */
    GtkWidget *p2 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_container_set_border_width(GTK_CONTAINER(p2), 28);
    g_ctx.s2_lbl = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(g_ctx.s2_lbl), "setup-h1");
    gtk_widget_set_halign(g_ctx.s2_lbl, GTK_ALIGN_START);
    g_ctx.s2_home_r = gtk_radio_button_new_with_label(NULL, "Nova OS 2.00 Home");
    g_ctx.s2_pro_r = gtk_radio_button_new_with_label_from_widget(GTK_RADIO_BUTTON(g_ctx.s2_home_r), "Nova OS 2.00 Pro");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(g_ctx.s2_pro_r), TRUE);
    gtk_box_pack_start(GTK_BOX(p2), g_ctx.s2_lbl, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(p2), g_ctx.s2_home_r, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(p2), g_ctx.s2_pro_r, FALSE, FALSE, 4);

    GtkWidget *f2 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    g_ctx.s2_back = gtk_button_new_with_label("Back");
    g_ctx.s2_next = gtk_button_new_with_label("Next");
    gtk_style_context_add_class(gtk_widget_get_style_context(g_ctx.s2_next), "setup-btn-blue");
    g_signal_connect(g_ctx.s2_back, "clicked", G_CALLBACK(on_back_step), GINT_TO_POINTER(1));
    g_signal_connect(g_ctx.s2_next, "clicked", G_CALLBACK(on_s2_next), &g_ctx);
    gtk_box_pack_start(GTK_BOX(f2), g_ctx.s2_back, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(f2), g_ctx.s2_next, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(p2), f2, FALSE, FALSE, 0);
    gtk_stack_add_named(GTK_STACK(g_ctx.stack), p2, "step2");

    /* Step 3: Account & PIN */
    GtkWidget *p3 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_container_set_border_width(GTK_CONTAINER(p3), 28);
    g_ctx.s3_lbl = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(g_ctx.s3_lbl), "setup-h1");
    gtk_widget_set_halign(g_ctx.s3_lbl, GTK_ALIGN_START);
    g_ctx.s3_ulbl = gtk_label_new(""); gtk_widget_set_halign(g_ctx.s3_ulbl, GTK_ALIGN_START);
    g_ctx.s3_user = gtk_entry_new(); gtk_entry_set_text(GTK_ENTRY(g_ctx.s3_user), "User");
    g_ctx.s3_plbl = gtk_label_new(""); gtk_widget_set_halign(g_ctx.s3_plbl, GTK_ALIGN_START);
    g_ctx.s3_pin = gtk_entry_new();
    gtk_entry_set_visibility(GTK_ENTRY(g_ctx.s3_pin), FALSE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(g_ctx.s3_pin), "PIN (4+ digits)");
    gtk_box_pack_start(GTK_BOX(p3), g_ctx.s3_lbl, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(p3), g_ctx.s3_ulbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p3), g_ctx.s3_user, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(p3), g_ctx.s3_plbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p3), g_ctx.s3_pin, FALSE, FALSE, 2);

    GtkWidget *f3 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    g_ctx.s3_back = gtk_button_new_with_label("Back");
    g_ctx.s3_skip = gtk_button_new_with_label("No thanks");
    g_ctx.s3_next = gtk_button_new_with_label("Next");
    gtk_style_context_add_class(gtk_widget_get_style_context(g_ctx.s3_next), "setup-btn-blue");
    g_signal_connect(g_ctx.s3_back, "clicked", G_CALLBACK(on_back_step), GINT_TO_POINTER(2));
    g_signal_connect(g_ctx.s3_skip, "clicked", G_CALLBACK(on_s3_skip), &g_ctx);
    g_signal_connect(g_ctx.s3_next, "clicked", G_CALLBACK(on_s3_next), &g_ctx);
    gtk_box_pack_start(GTK_BOX(f3), g_ctx.s3_back, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(f3), g_ctx.s3_skip, FALSE, FALSE, 4);
    gtk_box_pack_end(GTK_BOX(f3), g_ctx.s3_next, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(p3), f3, FALSE, FALSE, 0);
    gtk_stack_add_named(GTK_STACK(g_ctx.stack), p3, "step3");

    /* Step 4: Disk */
    GtkWidget *p4 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_container_set_border_width(GTK_CONTAINER(p4), 28);
    g_ctx.s4_lbl = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(g_ctx.s4_lbl), "setup-h1");
    gtk_widget_set_halign(g_ctx.s4_lbl, GTK_ALIGN_START);
    g_ctx.s4_list = gtk_list_box_new();
    g_signal_connect(g_ctx.s4_list, "row-selected", G_CALLBACK(on_disk_row_sel), &g_ctx);
    GtkWidget *sc4 = gtk_scrolled_window_new(NULL, NULL);
    gtk_container_add(GTK_CONTAINER(sc4), g_ctx.s4_list);
    gtk_box_pack_start(GTK_BOX(p4), g_ctx.s4_lbl, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(p4), sc4, TRUE, TRUE, 4);

    GtkWidget *f4 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    g_ctx.s4_back = gtk_button_new_with_label("Back");
    g_ctx.s4_inst = gtk_button_new_with_label("Install Now");
    gtk_style_context_add_class(gtk_widget_get_style_context(g_ctx.s4_inst), "setup-btn-blue");
    g_signal_connect(g_ctx.s4_back, "clicked", G_CALLBACK(on_back_step), GINT_TO_POINTER(3));
    g_signal_connect(g_ctx.s4_inst, "clicked", G_CALLBACK(on_s4_install), &g_ctx);
    gtk_box_pack_start(GTK_BOX(f4), g_ctx.s4_back, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(f4), g_ctx.s4_inst, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(p4), f4, FALSE, FALSE, 0);
    gtk_stack_add_named(GTK_STACK(g_ctx.stack), p4, "step4");

    /* Fullscreen Blue Installing Overlay */
    g_ctx.inst_overlay = gtk_box_new(GTK_ORIENTATION_VERTICAL, 18);
    gtk_style_context_add_class(gtk_widget_get_style_context(g_ctx.inst_overlay), "setup-inst-bg");
    gtk_widget_set_valign(g_ctx.inst_overlay, GTK_ALIGN_FILL);
    gtk_widget_set_halign(g_ctx.inst_overlay, GTK_ALIGN_FILL);

    GtkWidget *iv_mid = gtk_box_new(GTK_ORIENTATION_VERTICAL, 18);
    gtk_widget_set_halign(iv_mid, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(iv_mid, GTK_ALIGN_CENTER);
    GtkWidget *spin = novaos_create_spinner(&g_ctx.st, 28);
    g_ctx.inst_status_lbl = gtk_label_new("");
    gtk_label_set_line_wrap(GTK_LABEL(g_ctx.inst_status_lbl), TRUE);
    gtk_label_set_justify(GTK_LABEL(g_ctx.inst_status_lbl), GTK_JUSTIFY_CENTER);
    gtk_style_context_add_class(gtk_widget_get_style_context(g_ctx.inst_status_lbl), "setup-inst-lbl");
    g_ctx.inst_done_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 14);
    gtk_widget_set_halign(g_ctx.inst_done_box, GTK_ALIGN_CENTER);
    g_ctx.btn_reb = gtk_button_new_with_label("Restart Now");
    g_ctx.btn_desk = gtk_button_new_with_label("Continue to Desktop");
    g_signal_connect(g_ctx.btn_reb, "clicked", G_CALLBACK(on_reboot_btn), &g_ctx);
    g_signal_connect(g_ctx.btn_desk, "clicked", G_CALLBACK(on_cont_desk_btn), &g_ctx);
    gtk_box_pack_start(GTK_BOX(g_ctx.inst_done_box), g_ctx.btn_reb, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(g_ctx.inst_done_box), g_ctx.btn_desk, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(iv_mid), spin, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(iv_mid), g_ctx.inst_status_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(iv_mid), g_ctx.inst_done_box, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(g_ctx.inst_overlay), iv_mid, TRUE, TRUE, 0);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), g_ctx.inst_overlay);

    refresh_i18n(&g_ctx);
    gtk_widget_show_all(g_ctx.bg_win);
    gtk_widget_hide(g_ctx.inst_overlay);
    show_step(&g_ctx, 0);
    gtk_window_present(GTK_WINDOW(g_ctx.bg_win));
    g_timeout_add(650, present_setup_cb, &g_ctx);
    g_file_set_contents("/tmp/.novaos_ui_ready", "1", 1, NULL);

    gtk_main();
    return 0;
}
