#define _GNU_SOURCE
#include "novaos_core.h"
#include "novaos_json.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

typedef struct {
    NovaState st;
    GtkWidget *win;
    GtkWidget *stack;
    GtkWidget *sb_btns[6];

    /* About */
    GtkWidget *ab_lbl;

    /* Screen */
    GtkWidget *scr_info_lbl;
    GtkWidget *scr_combo;
    GtkWidget *scr_best_btn;
    char best_mode[32];

    /* Activation */
    GtkWidget *act_box;
    GtkWidget *act_banner;
    GtkWidget *act_inp;
    GtkWidget *act_change_area;
    GtkWidget *act_change_btn;
    GtkWidget *act_msg;

    /* Date & Time */
    GtkWidget *dt_tz;
    GtkWidget *dt_24h;
    GtkWidget *dt_sec;
    GtkWidget *dt_manual;

    /* Update */
    GtkWidget *upd_stack;
    GtkWidget *upd_chan_lbl;
    GtkWidget *beta_btn;
    GtkWidget *beta_status_lbl;
    GtkWidget *beta_chan_combo;
    GtkWidget *upd_res_title;
    GtkWidget *upd_res_sub;
    GtkWidget *upd_dl_btn;
    GtkWidget *upd_prog_lbl;
    char found_pkg_id[64];
    char found_ver[32];
    char found_asset[128];
    char found_url[512];
} SettingsCtx;

static SettingsCtx g_set;
static const char *TAB_NAMES[] = {"about", "screen", "personalization", "activation", "datetime", "update"};

static void switch_tab(SettingsCtx *c, int idx) {
    for (int i = 0; i < 6; i++) {
        GtkStyleContext *sc = gtk_widget_get_style_context(c->sb_btns[i]);
        if (i == idx) gtk_style_context_add_class(sc, "active");
        else gtk_style_context_remove_class(sc, "active");
    }
    gtk_stack_set_visible_child_name(GTK_STACK(c->stack), TAB_NAMES[idx]);
}

static void on_sb_click(GtkButton *b, gpointer data) {
    (void)b;
    switch_tab(&g_set, GPOINTER_TO_INT(data));
}

static void refresh_about(SettingsCtx *c) {
    char cpu[128], ram[64], gpu[128], out[64], cur[32], best[32];
    NovaDisplayMode modes[4];
    novaos_detect_cpu(cpu, sizeof(cpu));
    novaos_detect_ram(ram, sizeof(ram));
    novaos_detect_gpu(gpu, sizeof(gpu));
    novaos_get_display_modes(out, sizeof(out), cur, sizeof(cur), best, sizeof(best), modes, 4);
    char kb_desc[96];
    if (c->st.keyboard_layout_2[0])
        snprintf(kb_desc, sizeof(kb_desc), "%s + %s (Alt+Shift)", c->st.keyboard_layout, c->st.keyboard_layout_2);
    else
        snprintf(kb_desc, sizeof(kb_desc), "%s", c->st.keyboard_layout[0] ? c->st.keyboard_layout : "us");
    char txt[1024];
    snprintf(txt, sizeof(txt),
        "%s:\t%s (Build %s)\n"
        "%s:\t\tNova OS 2.00 %s (%s)\n"
        "%s:\t\t%s\n"
        "%s:\t\t%s  •  %s: %s\n"
        "CPU:\t\t%s\n"
        "%s:\t\t%s\n"
        "GPU:\t\t%s\n"
        "%s:\t\t%s (%s)\n"
        "%s:\t%s\n"
        "%s:\t\t%s%s\n"
        "%s:\t%s",
        novaos_tr(&c->st, "ab_ver"), NOVAOS_VERSION_NAME, c->st.build,
        novaos_tr(&c->st, "ab_ed"), c->st.edition,
        c->st.activated ? novaos_tr(&c->st, "ab_act_yes") : novaos_tr(&c->st, "ab_act_no"),
        novaos_tr(&c->st, "ab_acct"), c->st.username,
        novaos_tr(&c->st, "ab_lang"), c->st.language, novaos_tr(&c->st, "ab_kb"), kb_desc,
        cpu,
        novaos_tr(&c->st, "ab_mem"), ram,
        gpu,
        novaos_tr(&c->st, "ab_disp"), cur, out,
        novaos_tr(&c->st, "ab_spin"), c->st.boot_spinner,
        novaos_tr(&c->st, "ab_chan"), c->st.update_channel[0] ? c->st.update_channel : "MR",
        c->st.beta_enrolled ? " (Beta)" : "",
        novaos_tr(&c->st, "ab_last"), c->st.last_update_package[0] ? c->st.last_update_package : "-"
    );
    gtk_label_set_text(GTK_LABEL(c->ab_lbl), txt);
}

static void refresh_screen_modes(SettingsCtx *c) {
    char out[64], cur[32], best[32], gpu[128];
    NovaDisplayMode modes[64];
    novaos_detect_gpu(gpu, sizeof(gpu));
    int n = novaos_get_display_modes(out, sizeof(out), cur, sizeof(cur), best, sizeof(best), modes, 64);
    snprintf(c->best_mode, sizeof(c->best_mode), "%s", best);

    char info[512];
    snprintf(info, sizeof(info),
        novaos_tr(&c->st, "scr_info_fmt"),
        gpu, out, cur, best, n);
    gtk_label_set_text(GTK_LABEL(c->scr_info_lbl), info);

    char btxt[96];
    snprintf(btxt, sizeof(btxt), "%s (%s)", novaos_tr(&c->st, "scr_autofit"), best);
    gtk_button_set_label(GTK_BUTTON(c->scr_best_btn), btxt);

    gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(c->scr_combo));
    for (int i = 0; i < n; i++) {
        gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(c->scr_combo), modes[i].mode, modes[i].mode);
    }
    if (n > 0) gtk_combo_box_set_active_id(GTK_COMBO_BOX(c->scr_combo), cur);
}

static void on_scr_apply(GtkButton *b, gpointer data) {
    (void)b;
    SettingsCtx *c = (SettingsCtx *)data;
    const char *m = gtk_combo_box_get_active_id(GTK_COMBO_BOX(c->scr_combo));
    if (m) {
        char applied[32];
        c->st.display_auto = false;
        snprintf(c->st.display_mode, sizeof(c->st.display_mode), "%s", m);
        novaos_apply_display_mode(m, false, applied, sizeof(applied));
        novaos_state_save(&c->st);
        refresh_screen_modes(c);
        refresh_about(c);
    }
}

static void on_scr_autofit(GtkButton *b, gpointer data) {
    (void)b;
    SettingsCtx *c = (SettingsCtx *)data;
    char applied[32];
    c->st.display_auto = true;
    snprintf(c->st.display_mode, sizeof(c->st.display_mode), "auto");
    novaos_apply_display_mode(NULL, true, applied, sizeof(applied));
    novaos_state_save(&c->st);
    refresh_screen_modes(c);
    refresh_about(c);
}

static void on_theme_set(GtkButton *b, gpointer data) {
    (void)b;
    const char *th = (const char *)data;
    snprintf(g_set.st.theme, sizeof(g_set.st.theme), "%s", th);
    novaos_state_save(&g_set.st);
    novaos_ui_init_theme(&g_set.st);
    novaos_notify_shell_reload();
}

static void on_wp_preset(GtkButton *b, gpointer data) {
    (void)b;
    const char *th = (const char *)data;
    g_set.st.wallpaper[0] = '\0';
    snprintf(g_set.st.theme, sizeof(g_set.st.theme), "%s", th);
    novaos_state_save(&g_set.st);
    novaos_ui_init_theme(&g_set.st);
    novaos_notify_shell_reload();
}

static void on_wp_local(GtkButton *b, gpointer data) {
    (void)b; (void)data;
    GtkWidget *dlg = gtk_file_chooser_dialog_new("Choose Wallpaper Image",
        GTK_WINDOW(g_set.win), GTK_FILE_CHOOSER_ACTION_OPEN,
        "_Cancel", GTK_RESPONSE_CANCEL, "_Open", GTK_RESPONSE_ACCEPT, NULL);
    GtkFileFilter *flt = gtk_file_filter_new();
    gtk_file_filter_set_name(flt, "Images (PNG, JPG, WebP, BMP)");
    gtk_file_filter_add_mime_type(flt, "image/*");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dlg), flt);
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        char *fn = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dlg));
        if (fn) {
            const char *base = strrchr(fn, '/');
            char dest[600];
            snprintf(dest, sizeof(dest), "%s/Pictures/%s", novaos_storage_dir(), base ? base + 1 : fn);
            gchar *bytes = NULL; gsize blen = 0;
            if (g_file_get_contents(fn, &bytes, &blen, NULL)) {
                g_file_set_contents(dest, bytes, (gssize)blen, NULL);
                g_free(bytes);
                snprintf(g_set.st.wallpaper, sizeof(g_set.st.wallpaper), "Pictures/%s", base ? base + 1 : fn);
            } else {
                snprintf(g_set.st.wallpaper, sizeof(g_set.st.wallpaper), "%s", fn);
            }
            novaos_state_save(&g_set.st);
            novaos_notify_shell_reload();
            g_free(fn);
        }
    }
    gtk_widget_destroy(dlg);
}

static void on_font_changed(GtkComboBoxText *cb, gpointer d) {
    (void)d;
    const char *f = gtk_combo_box_get_active_id(GTK_COMBO_BOX(cb));
    if (f) {
        snprintf(g_set.st.system_font, sizeof(g_set.st.system_font), "%s", f);
        novaos_state_save(&g_set.st);
        novaos_ui_init_theme(&g_set.st);
        novaos_notify_shell_reload();
    }
}

static void on_spin_set(GtkButton *b, gpointer data) {
    (void)b;
    const char *sp = (const char *)data;
    snprintf(g_set.st.boot_spinner, sizeof(g_set.st.boot_spinner), "%s", sp);
    novaos_state_save(&g_set.st);
    refresh_about(&g_set);
    novaos_notify_shell_reload();
}

static void refresh_activation_ui(SettingsCtx *c) {
    if (c->st.activated) {
        char msg[256];
        snprintf(msg, sizeof(msg), "Nova OS 2.00 %s %s\n%s %s",
                 c->st.edition, novaos_tr(&c->st, "act_is_act"),
                 novaos_tr(&c->st, "act_key_lbl"),
                 c->st.activation_key[0] ? c->st.activation_key : "Digital");
        gtk_label_set_text(GTK_LABEL(c->act_banner), msg);
        gtk_widget_hide(c->act_inp);
        gtk_widget_show(c->act_change_btn);
        gtk_widget_hide(c->act_change_area);
    } else {
        gtk_label_set_text(GTK_LABEL(c->act_banner), novaos_tr(&c->st, "act_not_act"));
        gtk_widget_show(c->act_inp);
        gtk_widget_hide(c->act_change_btn);
        gtk_widget_hide(c->act_change_area);
    }
}

static void apply_activation_key(SettingsCtx *c, const char *raw) {
    char iso_l[32], dk[64], ed[16];
    novaos_iso_defaults(iso_l, sizeof(iso_l), dk, sizeof(dk));
    if (!novaos_validate_product_key(raw, dk, ed, sizeof(ed))) {
        gtk_label_set_text(GTK_LABEL(c->act_msg), novaos_tr(&c->st, "act_bad_key"));
        return;
    }
    c->st.activated = true;
    c->st.activation_bypassed = false;
    snprintf(c->st.activation_key, sizeof(c->st.activation_key), "%s", raw);
    snprintf(c->st.edition, sizeof(c->st.edition), "%s", ed);
    novaos_state_set_edition_apps(&c->st, ed);
    novaos_state_save(&c->st);
    novaos_notify_shell_reload();
    gtk_label_set_text(GTK_LABEL(c->act_msg), novaos_tr(&c->st, "act_ok"));
    refresh_activation_ui(c);
    refresh_about(c);
}

static void on_act_submit(GtkButton *b, gpointer d) {
    (void)b;
    GtkWidget *entry = GTK_WIDGET(d);
    apply_activation_key(&g_set, gtk_entry_get_text(GTK_ENTRY(entry)));
}

static void on_act_show_change(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    gtk_widget_hide(g_set.act_change_btn);
    gtk_widget_show_all(g_set.act_change_area);
}
static void on_act_cancel_change(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    gtk_widget_hide(g_set.act_change_area);
    gtk_widget_show(g_set.act_change_btn);
}

static void on_dt_save(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    const char *tz = gtk_combo_box_get_active_id(GTK_COMBO_BOX(g_set.dt_tz));
    if (tz) {
        snprintf(g_set.st.timezone, sizeof(g_set.st.timezone), "%s", tz);
        char cmd[128];
        snprintf(cmd, sizeof(cmd), "timedatectl set-timezone '%s' 2>/dev/null || true", tz);
        system(cmd);
    }
    g_set.st.use_24h = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(g_set.dt_24h));
    g_set.st.show_seconds = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(g_set.dt_sec));
    const char *man = gtk_entry_get_text(GTK_ENTRY(g_set.dt_manual));
    if (man && strlen(man) >= 10) {
        char cmd[128];
        snprintf(cmd, sizeof(cmd), "date -s '%s' 2>/dev/null || true", man);
        system(cmd);
    }
    novaos_state_save(&g_set.st);
    novaos_notify_shell_reload();
}

/* Real UT<Target>F<From> Push Update Checker + Downloader */
static int ver_cmp_tuple(const char *v1, const char *v2) {
    bool is1_a = (strncasecmp(v1, "1.", 2) == 0);
    bool is1_b = (strncasecmp(v2, "1.", 2) == 0);
    if (is1_a != is1_b) return is1_a ? -1 : 1;
    long a = 0, b = 0;
    for (const char *p = v1; *p; p++) if (isdigit((unsigned char)*p)) a = a * 10 + (*p - '0');
    for (const char *p = v2; *p; p++) if (isdigit((unsigned char)*p)) b = b * 10 + (*p - '0');
    if (a < b) return -1;
    if (a > b) return 1;
    return 0;
}

static bool parse_ut_asset(const char *name, char *to_out, size_t tsz, char *from_out, size_t fsz) {
    if (!name || (name[0] != 'U' && name[0] != 'u') || (name[1] != 'T' && name[1] != 't')) return false;
    const char *fpos = strchr(name + 2, 'F');
    if (!fpos) fpos = strchr(name + 2, 'f');
    if (!fpos || fpos == name + 2) return false;
    const char *ext = NULL;
    if (g_str_has_suffix(name, ".tar.gz")) ext = name + strlen(name) - 7;
    else if (g_str_has_suffix(name, ".tgz")) ext = name + strlen(name) - 4;
    else if (g_str_has_suffix(name, ".zip")) ext = name + strlen(name) - 4;
    if (!ext || ext <= fpos + 1) return false;

    size_t tl = (size_t)(fpos - (name + 2));
    size_t fl = (size_t)(ext - (fpos + 1));
    if (tl >= tsz || fl >= fsz) return false;
    memcpy(to_out, name + 2, tl); to_out[tl] = '\0';
    memcpy(from_out, fpos + 1, fl); from_out[fl] = '\0';
    return true;
}

typedef struct {
    bool ok;
    bool available;
    char pkg_id[64];
    char to_ver[32];
    char asset[128];
    char url[512];
    double size_mb;
    char msg[512];
} UpdCheckRes;

static gboolean on_upd_check_done(gpointer data) {
    UpdCheckRes *r = (UpdCheckRes *)data;
    if (!r->ok) {
        gtk_label_set_text(GTK_LABEL(g_set.upd_res_title), "Update Check Failed");
        gtk_label_set_text(GTK_LABEL(g_set.upd_res_sub), r->msg);
        gtk_widget_hide(g_set.upd_dl_btn);
    } else if (r->available) {
        snprintf(g_set.found_pkg_id, sizeof(g_set.found_pkg_id), "%s", r->pkg_id);
        snprintf(g_set.found_ver, sizeof(g_set.found_ver), "%s", r->to_ver);
        snprintf(g_set.found_asset, sizeof(g_set.found_asset), "%s", r->asset);
        snprintf(g_set.found_url, sizeof(g_set.found_url), "%s", r->url);
        char t[128];
        snprintf(t, sizeof(t), "Update Found: %s", r->pkg_id);
        gtk_label_set_text(GTK_LABEL(g_set.upd_res_title), t);
        gtk_label_set_text(GTK_LABEL(g_set.upd_res_sub), r->msg);
        gtk_widget_show(g_set.upd_dl_btn);
    } else {
        gtk_label_set_text(GTK_LABEL(g_set.upd_res_title), "No Updates found:");
        gtk_label_set_text(GTK_LABEL(g_set.upd_res_sub), r->msg);
        gtk_widget_hide(g_set.upd_dl_btn);
    }
    gtk_stack_set_visible_child_name(GTK_STACK(g_set.upd_stack), "result");
    g_free(r);
    return FALSE;
}

static gpointer upd_check_thread(gpointer data) {
    (void)data;
    UpdCheckRes *r = g_new0(UpdCheckRes, 1);
    const char *feed = getenv("NOVAOS_UPDATE_API");
    if (!feed || !*feed) feed = NOVAOS_GITHUB_API;

    NovaHttpResp resp;
    if (!novaos_http_get(feed, &resp, 10)) {
        r->ok = false;
        snprintf(r->msg, sizeof(r->msg), "Unable to reach Nova OS Update Server.\n(%s)", resp.error);
        novaos_http_free(&resp);
        g_idle_add(on_upd_check_done, r);
        return NULL;
    }

    NovaJson *arr = nj_parse(resp.data);
    novaos_http_free(&resp);
    r->ok = true;

    if (arr && arr->type == NJ_ARRAY) {
        bool allow_beta = (g_set.st.beta_enrolled || strcmp(g_set.st.update_channel, "SR") == 0);
        for (size_t i = 0; i < arr->count; i++) {
            NovaJson *rel = arr->items[i];
            if (nj_obj_bool(rel, "draft", false)) continue;
            if (!allow_beta && nj_obj_bool(rel, "prerelease", false)) continue;
            NovaJson *assets = nj_obj_get(rel, "assets");
            if (!assets || assets->type != NJ_ARRAY) continue;
            for (size_t k = 0; k < assets->count; k++) {
                NovaJson *as = assets->items[k];
                const char *aname = nj_obj_str(as, "name", "");
                const char *dl = nj_obj_str(as, "browser_download_url", "");
                char to_v[32], from_v[32];
                if (!*dl || !parse_ut_asset(aname, to_v, sizeof(to_v), from_v, sizeof(from_v))) continue;
                bool match = (strcasecmp(from_v, g_set.st.build) == 0 || strcasecmp(from_v, "ALL") == 0);
                if (!match) continue;
                if (ver_cmp_tuple(to_v, g_set.st.build) <= 0) continue;
                if (!r->available || ver_cmp_tuple(to_v, r->to_ver) > 0) {
                    r->available = true;
                    snprintf(r->pkg_id, sizeof(r->pkg_id), "UT%sF%s", to_v, from_v);
                    snprintf(r->to_ver, sizeof(r->to_ver), "%s", to_v);
                    snprintf(r->asset, sizeof(r->asset), "%s", aname);
                    snprintf(r->url, sizeof(r->url), "%s", dl);
                    r->size_mb = nj_obj_num(as, "size", 0) / (1024.0 * 1024.0);
                    snprintf(r->msg, sizeof(r->msg), "Nova OS (%s) from (%s)\nAsset: %s (%.2f MB)",
                             to_v, from_v, aname, r->size_mb);
                }
            }
        }
    }
    nj_free(arr);
    if (!r->available) {
        snprintf(r->msg, sizeof(r->msg), "You are already on the\nlatest version of Nova OS (%s)", g_set.st.build);
    }
    g_idle_add(on_upd_check_done, r);
    return NULL;
}

static void refresh_beta_ui(void) {
    bool sr = (strcmp(g_set.st.update_channel, "SR") == 0 || g_set.st.beta_enrolled);
    if (g_set.upd_chan_lbl) {
        gtk_label_set_text(GTK_LABEL(g_set.upd_chan_lbl),
            novaos_tr(&g_set.st, sr ? "beta_chan_sr" : "beta_chan_mr"));
    }
    if (g_set.beta_btn) {
        gtk_button_set_label(GTK_BUTTON(g_set.beta_btn),
            novaos_tr(&g_set.st, g_set.st.beta_enrolled ? "beta_applied_btn" : "beta_btn"));
    }
    if (g_set.beta_status_lbl) {
        gtk_label_set_text(GTK_LABEL(g_set.beta_status_lbl),
            g_set.st.beta_enrolled ? novaos_tr(&g_set.st, "beta_applied_msg") : "");
    }
    if (g_set.beta_chan_combo) {
        gtk_combo_box_set_active_id(GTK_COMBO_BOX(g_set.beta_chan_combo), sr ? "SR" : "MR");
    }
}

static void on_apply_beta_click(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    g_set.st.beta_enrolled = true;
    snprintf(g_set.st.update_channel, sizeof(g_set.st.update_channel), "SR");
    novaos_state_save(&g_set.st);
    refresh_beta_ui();
    refresh_about(&g_set);
}

static void on_chan_changed(GtkComboBoxText *cb, gpointer d) {
    (void)d;
    const char *id = gtk_combo_box_get_active_id(GTK_COMBO_BOX(cb));
    if (id && (strcmp(id, "MR") == 0 || strcmp(id, "SR") == 0)) {
        snprintf(g_set.st.update_channel, sizeof(g_set.st.update_channel), "%s", id);
        if (strcmp(id, "SR") == 0) g_set.st.beta_enrolled = true;
        novaos_state_save(&g_set.st);
        refresh_beta_ui();
        refresh_about(&g_set);
    }
}

static void on_upd_check_click(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    gtk_stack_set_visible_child_name(GTK_STACK(g_set.upd_stack), "looking");
    g_thread_new("upd-chk", upd_check_thread, NULL);
}

static gboolean on_upd_prog_idle(gpointer d) {
    char *s = (char *)d;
    gtk_label_set_text(GTK_LABEL(g_set.upd_prog_lbl), s);
    g_free(s);
    return FALSE;
}

static void dl_prog_cb(double now, double tot, void *ud) {
    (void)ud;
    if (tot > 0) {
        g_idle_add(on_upd_prog_idle, g_strdup_printf("Downloading %s (%.0f%%)...", g_set.found_pkg_id, (now * 100.0) / tot));
    }
}

static gboolean on_upd_install_done(gpointer data) {
    char *err = (char *)data;
    if (err && *err) {
        gtk_label_set_text(GTK_LABEL(g_set.upd_res_title), "Update Failed");
        gtk_label_set_text(GTK_LABEL(g_set.upd_res_sub), err);
        gtk_widget_hide(g_set.upd_dl_btn);
    } else {
        novaos_state_load(&g_set.st);
        refresh_about(&g_set);
        novaos_notify_shell_reload();
        gtk_label_set_text(GTK_LABEL(g_set.upd_res_title), "Update Installed!");
        char m[256];
        snprintf(m, sizeof(m), "Installed %s cleanly.\nRunning Nova OS (%s).", g_set.found_pkg_id, g_set.st.build);
        gtk_label_set_text(GTK_LABEL(g_set.upd_res_sub), m);
        gtk_widget_hide(g_set.upd_dl_btn);
    }
    g_free(err);
    gtk_stack_set_visible_child_name(GTK_STACK(g_set.upd_stack), "result");
    return FALSE;
}

static gpointer upd_install_thread(gpointer d) {
    (void)d;
    char dest[600], err[256] = {0};
    snprintf(dest, sizeof(dest), "%s/Updates/%s", novaos_storage_dir(), g_set.found_asset);
    if (!novaos_http_download(g_set.found_url, dest, dl_prog_cb, NULL, err, sizeof(err))) {
        g_idle_add(on_upd_install_done, g_strdup(err));
        return NULL;
    }
    g_idle_add(on_upd_prog_idle, g_strdup_printf("Extracting & applying %s...", g_set.found_pkg_id));
    char cmd[1024];
    snprintf(cmd, sizeof(cmd),
        "mkdir -p /tmp/novaos_upd_stage && rm -rf /tmp/novaos_upd_stage/* && "
        "(tar -xzf '%s' -C /tmp/novaos_upd_stage 2>/dev/null || unzip -q -o '%s' -d /tmp/novaos_upd_stage) && "
        "SRC=/tmp/novaos_upd_stage; [ -d \"$SRC/novaos2\" ] && SRC=\"$SRC/novaos2\"; "
        "cp -af \"$SRC/.\" '%s/' && "
        "([ ! -f /tmp/novaos_upd_stage/update.sh ] || bash /tmp/novaos_upd_stage/update.sh)",
        dest, dest, novaos_root_dir());
    if (system(cmd) != 0) {
        g_idle_add(on_upd_install_done, g_strdup("Archive extraction or apply failed."));
        return NULL;
    }
    snprintf(g_set.st.build, sizeof(g_set.st.build), "%s", g_set.found_ver);
    snprintf(g_set.st.version_label, sizeof(g_set.st.version_label), "Nova OS 2.00\n(Build %s)", g_set.found_ver);
    snprintf(g_set.st.last_update_package, sizeof(g_set.st.last_update_package), "%s", g_set.found_pkg_id);
    novaos_state_save(&g_set.st);
    g_idle_add(on_upd_install_done, g_strdup(""));
    return NULL;
}

static void on_upd_dl_click(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    gtk_stack_set_visible_child_name(GTK_STACK(g_set.upd_stack), "applying");
    g_thread_new("upd-inst", upd_install_thread, NULL);
}

int main(int argc, char *argv[]) {
    gtk_init(&argc, &argv);
    memset(&g_set, 0, sizeof(g_set));
    novaos_state_load(&g_set.st);

    const char *init_tab = "about";
    for (int i = 1; i + 1 < argc; i++) {
        if (strcmp(argv[i], "--tab") == 0) init_tab = argv[i + 1];
    }

    GtkWidget *body = NULL, *tlbl = NULL;
    g_set.win = novaos_create_window(novaos_tr(&g_set.st, "settings"), 940, 620, &g_set.st, &body, &tlbl);
    g_signal_connect(g_set.win, "destroy", G_CALLBACK(gtk_main_quit), NULL);

    GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_box_pack_start(GTK_BOX(body), hbox, TRUE, TRUE, 0);

    GtkWidget *sb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_size_request(sb, 225, -1);
    gtk_style_context_add_class(gtk_widget_get_style_context(sb), "nova-sidebar");
    const char *sb_keys[] = {"tab_about", "tab_screen", "tab_pers", "tab_act", "tab_dt", "tab_update"};
    for (int i = 0; i < 6; i++) {
        g_set.sb_btns[i] = gtk_button_new_with_label(novaos_tr(&g_set.st, sb_keys[i]));
        gtk_style_context_add_class(gtk_widget_get_style_context(g_set.sb_btns[i]), "nova-sidebar-btn");
        g_signal_connect(g_set.sb_btns[i], "clicked", G_CALLBACK(on_sb_click), GINT_TO_POINTER(i));
        gtk_box_pack_start(GTK_BOX(sb), g_set.sb_btns[i], FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(hbox), sb, FALSE, FALSE, 0);

    g_set.stack = gtk_stack_new();
    gtk_box_pack_start(GTK_BOX(hbox), g_set.stack, TRUE, TRUE, 0);

    /* Tab 0: About */
    GtkWidget *p0 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_container_set_border_width(GTK_CONTAINER(p0), 24);
    GtkWidget *h0 = gtk_label_new(novaos_tr(&g_set.st, "about_hdr"));
    gtk_widget_set_halign(h0, GTK_ALIGN_START);
    g_set.ab_lbl = gtk_label_new("");
    gtk_label_set_selectable(GTK_LABEL(g_set.ab_lbl), TRUE);
    gtk_widget_set_halign(g_set.ab_lbl, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(p0), h0, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p0), g_set.ab_lbl, FALSE, FALSE, 8);
    gtk_stack_add_named(GTK_STACK(g_set.stack), p0, "about");

    /* Tab 1: Screen */
    GtkWidget *p1 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_container_set_border_width(GTK_CONTAINER(p1), 24);
    g_set.scr_info_lbl = gtk_label_new("");
    gtk_widget_set_halign(g_set.scr_info_lbl, GTK_ALIGN_START);
    g_set.scr_best_btn = gtk_button_new_with_label(novaos_tr(&g_set.st, "scr_autofit"));
    gtk_style_context_add_class(gtk_widget_get_style_context(g_set.scr_best_btn), "nova-btn-primary");
    g_signal_connect(g_set.scr_best_btn, "clicked", G_CALLBACK(on_scr_autofit), &g_set);
    GtkWidget *scr_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    g_set.scr_combo = gtk_combo_box_text_new();
    GtkWidget *b_apply = gtk_button_new_with_label(novaos_tr(&g_set.st, "scr_apply"));
    gtk_style_context_add_class(gtk_widget_get_style_context(b_apply), "nova-btn-secondary");
    g_signal_connect(b_apply, "clicked", G_CALLBACK(on_scr_apply), &g_set);
    gtk_box_pack_start(GTK_BOX(scr_row), g_set.scr_combo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(scr_row), b_apply, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p1), gtk_label_new(novaos_tr(&g_set.st, "scr_hdr")), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p1), g_set.scr_info_lbl, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(p1), g_set.scr_best_btn, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(p1), scr_row, FALSE, FALSE, 8);
    gtk_stack_add_named(GTK_STACK(g_set.stack), p1, "screen");

    /* Tab 2: Personalization */
    GtkWidget *p2 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_container_set_border_width(GTK_CONTAINER(p2), 24);
    GtkWidget *th_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *bt_l = gtk_button_new_with_label(novaos_tr(&g_set.st, "theme_light"));
    GtkWidget *bt_d = gtk_button_new_with_label(novaos_tr(&g_set.st, "theme_dark"));
    g_signal_connect(bt_l, "clicked", G_CALLBACK(on_theme_set), "light");
    g_signal_connect(bt_d, "clicked", G_CALLBACK(on_theme_set), "dark");
    gtk_box_pack_start(GTK_BOX(th_row), gtk_label_new(novaos_tr(&g_set.st, "theme_lbl")), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(th_row), bt_l, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(th_row), bt_d, FALSE, FALSE, 0);

    GtkWidget *wp_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *bw_l = gtk_button_new_with_label(novaos_tr(&g_set.st, "wp_light"));
    GtkWidget *bw_d = gtk_button_new_with_label(novaos_tr(&g_set.st, "wp_dark"));
    GtkWidget *bw_f = gtk_button_new_with_label(novaos_tr(&g_set.st, "wp_browse"));
    gtk_style_context_add_class(gtk_widget_get_style_context(bw_f), "nova-btn-primary");
    g_signal_connect(bw_l, "clicked", G_CALLBACK(on_wp_preset), "light");
    g_signal_connect(bw_d, "clicked", G_CALLBACK(on_wp_preset), "dark");
    g_signal_connect(bw_f, "clicked", G_CALLBACK(on_wp_local), NULL);
    gtk_box_pack_start(GTK_BOX(wp_row), bw_l, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(wp_row), bw_d, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(wp_row), bw_f, FALSE, FALSE, 0);

    GtkWidget *fn_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *fc = gtk_combo_box_text_new();
    const char *fonts[] = {"Segoe UI", "Inter", "Roboto", "Ubuntu", "DejaVu Sans", "Liberation Sans", NULL};
    for (int i = 0; fonts[i]; i++) gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(fc), fonts[i], fonts[i]);
    gtk_combo_box_set_active_id(GTK_COMBO_BOX(fc), g_set.st.system_font);
    g_signal_connect(fc, "changed", G_CALLBACK(on_font_changed), NULL);
    gtk_box_pack_start(GTK_BOX(fn_row), gtk_label_new(novaos_tr(&g_set.st, "sys_font")), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(fn_row), fc, FALSE, FALSE, 0);

    GtkWidget *sp_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *bs_n = gtk_button_new_with_label(novaos_tr(&g_set.st, "spin_new"));
    GtkWidget *bs_o = gtk_button_new_with_label(novaos_tr(&g_set.st, "spin_old"));
    g_signal_connect(bs_n, "clicked", G_CALLBACK(on_spin_set), "newbootspin.fnt");
    g_signal_connect(bs_o, "clicked", G_CALLBACK(on_spin_set), "oldbootspin.fnt");
    gtk_box_pack_start(GTK_BOX(sp_row), gtk_label_new(novaos_tr(&g_set.st, "boot_spin")), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(sp_row), bs_n, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(sp_row), bs_o, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(p2), th_row, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(p2), wp_row, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(p2), fn_row, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(p2), sp_row, FALSE, FALSE, 4);
    gtk_stack_add_named(GTK_STACK(g_set.stack), p2, "personalization");

    /* Tab 3: Activation */
    GtkWidget *p3 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_container_set_border_width(GTK_CONTAINER(p3), 24);
    g_set.act_banner = gtk_label_new("");
    gtk_widget_set_halign(g_set.act_banner, GTK_ALIGN_START);

    g_set.act_inp = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *ek1 = gtk_entry_new();
    gtk_entry_set_width_chars(GTK_ENTRY(ek1), 16);
    gtk_entry_set_placeholder_text(GTK_ENTRY(ek1), novaos_tr(&g_set.st, "act_key_lbl"));
    GtkWidget *bk1 = gtk_button_new_with_label(novaos_tr(&g_set.st, "act_btn"));
    gtk_style_context_add_class(gtk_widget_get_style_context(bk1), "nova-btn-primary");
    g_signal_connect(bk1, "clicked", G_CALLBACK(on_act_submit), ek1);
    gtk_box_pack_start(GTK_BOX(g_set.act_inp), ek1, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(g_set.act_inp), bk1, FALSE, FALSE, 0);

    g_set.act_change_btn = gtk_button_new_with_label(novaos_tr(&g_set.st, "act_change"));
    g_signal_connect(g_set.act_change_btn, "clicked", G_CALLBACK(on_act_show_change), NULL);

    g_set.act_change_area = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *ek2 = gtk_entry_new();
    gtk_entry_set_width_chars(GTK_ENTRY(ek2), 14);
    gtk_entry_set_placeholder_text(GTK_ENTRY(ek2), novaos_tr(&g_set.st, "act_change_prompt"));
    GtkWidget *bk2 = gtk_button_new_with_label(novaos_tr(&g_set.st, "act_btn"));
    GtkWidget *bc2 = gtk_button_new_with_label(novaos_tr(&g_set.st, "cancel"));
    gtk_style_context_add_class(gtk_widget_get_style_context(bk2), "nova-btn-primary");
    g_signal_connect(bk2, "clicked", G_CALLBACK(on_act_submit), ek2);
    g_signal_connect(bc2, "clicked", G_CALLBACK(on_act_cancel_change), NULL);
    gtk_box_pack_start(GTK_BOX(g_set.act_change_area), ek2, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(g_set.act_change_area), bk2, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(g_set.act_change_area), bc2, FALSE, FALSE, 0);

    g_set.act_msg = gtk_label_new("");
    gtk_box_pack_start(GTK_BOX(p3), g_set.act_banner, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(p3), g_set.act_inp, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(p3), g_set.act_change_btn, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(p3), g_set.act_change_area, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(p3), g_set.act_msg, FALSE, FALSE, 4);
    gtk_stack_add_named(GTK_STACK(g_set.stack), p3, "activation");

    /* Tab 4: Date & Time */
    GtkWidget *p4 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_container_set_border_width(GTK_CONTAINER(p4), 24);
    g_set.dt_tz = gtk_combo_box_text_new();
    const char *tzs[] = {"America/Chicago", "America/New_York", "America/Denver", "America/Los_Angeles",
                         "UTC", "Europe/London", "Europe/Madrid", "Europe/Rome", "Asia/Tokyo", NULL};
    for (int i = 0; tzs[i]; i++) gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(g_set.dt_tz), tzs[i], tzs[i]);
    gtk_combo_box_set_active_id(GTK_COMBO_BOX(g_set.dt_tz), g_set.st.timezone);
    g_set.dt_24h = gtk_check_button_new_with_label(novaos_tr(&g_set.st, "dt_24h"));
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(g_set.dt_24h), g_set.st.use_24h);
    g_set.dt_sec = gtk_check_button_new_with_label(novaos_tr(&g_set.st, "dt_sec"));
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(g_set.dt_sec), g_set.st.show_seconds);
    g_set.dt_manual = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(g_set.dt_manual), "YYYY-MM-DD HH:MM:SS");
    GtkWidget *b_dt = gtk_button_new_with_label(novaos_tr(&g_set.st, "dt_save"));
    gtk_style_context_add_class(gtk_widget_get_style_context(b_dt), "nova-btn-primary");
    g_signal_connect(b_dt, "clicked", G_CALLBACK(on_dt_save), NULL);
    gtk_box_pack_start(GTK_BOX(p4), gtk_label_new(novaos_tr(&g_set.st, "dt_hdr")), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p4), g_set.dt_tz, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p4), g_set.dt_24h, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p4), g_set.dt_sec, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p4), g_set.dt_manual, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p4), b_dt, FALSE, FALSE, 6);
    gtk_stack_add_named(GTK_STACK(g_set.stack), p4, "datetime");

    /* Tab 5: Update (UT<To>F<From>) + Apply for Beta Testing (MR / SR) */
    g_set.upd_stack = gtk_stack_new();
    GtkWidget *u0 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_container_set_border_width(GTK_CONTAINER(u0), 24);
    char uhead[192];
    snprintf(uhead, sizeof(uhead), "%s\nBuild: %s • Feed: UT<Target>F%s",
             novaos_tr(&g_set.st, "upd_hdr"), g_set.st.build, g_set.st.build);
    GtkWidget *uh = gtk_label_new(uhead);
    gtk_label_set_justify(GTK_LABEL(uh), GTK_JUSTIFY_CENTER);
    g_set.upd_chan_lbl = gtk_label_new("");
    GtkWidget *b_chk = gtk_button_new_with_label(novaos_tr(&g_set.st, "upd_check"));
    gtk_style_context_add_class(gtk_widget_get_style_context(b_chk), "nova-btn-primary");
    gtk_widget_set_halign(b_chk, GTK_ALIGN_CENTER);
    g_signal_connect(b_chk, "clicked", G_CALLBACK(on_upd_check_click), NULL);

    GtkWidget *beta_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(beta_box), "card");
    GtkWidget *bh = gtk_label_new(novaos_tr(&g_set.st, "beta_title"));
    gtk_widget_set_halign(bh, GTK_ALIGN_START);
    GtkWidget *bd = gtk_label_new(novaos_tr(&g_set.st, "beta_desc"));
    gtk_label_set_line_wrap(GTK_LABEL(bd), TRUE);
    gtk_widget_set_halign(bd, GTK_ALIGN_START);

    GtkWidget *brow = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    g_set.beta_btn = gtk_button_new_with_label(novaos_tr(&g_set.st, "beta_btn"));
    gtk_style_context_add_class(gtk_widget_get_style_context(g_set.beta_btn), "nova-btn-primary");
    gtk_widget_set_halign(g_set.beta_btn, GTK_ALIGN_START);
    g_signal_connect(g_set.beta_btn, "clicked", G_CALLBACK(on_apply_beta_click), NULL);
    g_set.beta_chan_combo = gtk_combo_box_text_new();
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(g_set.beta_chan_combo), "MR", "MR (Main Release)");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(g_set.beta_chan_combo), "SR", "SR (Side Release / Beta)");
    gtk_widget_set_halign(g_set.beta_chan_combo, GTK_ALIGN_START);
    g_signal_connect(g_set.beta_chan_combo, "changed", G_CALLBACK(on_chan_changed), NULL);
    gtk_box_pack_start(GTK_BOX(brow), g_set.beta_chan_combo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(brow), g_set.beta_btn, FALSE, FALSE, 0);

    g_set.beta_status_lbl = gtk_label_new("");
    gtk_label_set_line_wrap(GTK_LABEL(g_set.beta_status_lbl), TRUE);
    gtk_widget_set_halign(g_set.beta_status_lbl, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(beta_box), bh, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(beta_box), bd, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(beta_box), brow, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(beta_box), g_set.beta_status_lbl, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(u0), uh, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(u0), g_set.upd_chan_lbl, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(u0), b_chk, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(u0), beta_box, FALSE, FALSE, 8);
    gtk_stack_add_named(GTK_STACK(g_set.upd_stack), u0, "initial");

    GtkWidget *u_look = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 14);
    gtk_widget_set_halign(u_look, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(u_look, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(u_look), gtk_label_new(novaos_tr(&g_set.st, "upd_check")), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(u_look), novaos_create_spinner(&g_set.st, 22), FALSE, FALSE, 0);
    gtk_stack_add_named(GTK_STACK(g_set.upd_stack), u_look, "looking");

    GtkWidget *u_res = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_container_set_border_width(GTK_CONTAINER(u_res), 28);
    g_set.upd_res_title = gtk_label_new("");
    g_set.upd_res_sub = gtk_label_new("");
    gtk_label_set_justify(GTK_LABEL(g_set.upd_res_sub), GTK_JUSTIFY_CENTER);
    g_set.upd_dl_btn = gtk_button_new_with_label(novaos_tr(&g_set.st, "upd_install"));
    gtk_style_context_add_class(gtk_widget_get_style_context(g_set.upd_dl_btn), "nova-btn-primary");
    gtk_widget_set_halign(g_set.upd_dl_btn, GTK_ALIGN_CENTER);
    g_signal_connect(g_set.upd_dl_btn, "clicked", G_CALLBACK(on_upd_dl_click), NULL);
    GtkWidget *b_rechk = gtk_button_new_with_label(novaos_tr(&g_set.st, "upd_check"));
    gtk_widget_set_halign(b_rechk, GTK_ALIGN_CENTER);
    g_signal_connect(b_rechk, "clicked", G_CALLBACK(on_upd_check_click), NULL);
    gtk_box_pack_start(GTK_BOX(u_res), g_set.upd_res_title, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(u_res), g_set.upd_res_sub, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(u_res), g_set.upd_dl_btn, FALSE, FALSE, 6);
    gtk_box_pack_start(GTK_BOX(u_res), b_rechk, FALSE, FALSE, 4);
    gtk_stack_add_named(GTK_STACK(g_set.upd_stack), u_res, "result");

    GtkWidget *u_app = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_set_valign(u_app, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(u_app, GTK_ALIGN_CENTER);
    g_set.upd_prog_lbl = gtk_label_new("Downloading update...");
    gtk_box_pack_start(GTK_BOX(u_app), novaos_create_spinner(&g_set.st, 26), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(u_app), g_set.upd_prog_lbl, FALSE, FALSE, 0);
    gtk_stack_add_named(GTK_STACK(g_set.upd_stack), u_app, "applying");
    gtk_stack_add_named(GTK_STACK(g_set.stack), g_set.upd_stack, "update");

    refresh_about(&g_set);
    refresh_screen_modes(&g_set);
    refresh_activation_ui(&g_set);
    refresh_beta_ui();

    gtk_widget_show_all(g_set.win);
    refresh_activation_ui(&g_set);
    gtk_widget_hide(g_set.upd_dl_btn);

    int start_idx = 0;
    for (int i = 0; i < 6; i++) {
        if (strcmp(init_tab, TAB_NAMES[i]) == 0) start_idx = i;
    }
    switch_tab(&g_set, start_idx);

    gtk_main();
    return 0;
}
