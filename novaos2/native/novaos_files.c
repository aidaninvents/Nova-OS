#define _GNU_SOURCE
#include "novaos_core.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

typedef struct {
    NovaState st;
    GtkWidget *win;
    GtkWidget *addr_entry;
    GtkWidget *status_lbl;
    GtkWidget *content_box;
    GtkWidget *sb_drives_box;

    char cur_drive[8];   /* "ThisPC", "C", "A", "B" */
    char cur_rel[512];   /* relative path inside drive */
    char selected_full[1024];
    bool selected_is_dir;
} FilesCtx;

static FilesCtx g_fs;

static void refresh_view(FilesCtx *f);

static bool probe_floppy_mount(const char *dev, const char *mnt) {
    if (!g_file_test(dev, G_FILE_TEST_EXISTS)) return false;
    g_mkdir_with_parents(mnt, 0755);
    char check[256];
    snprintf(check, sizeof(check), "mountpoint -q '%s' 2>/dev/null || mount -o ro '%s' '%s' 2>/dev/null", mnt, dev, mnt);
    return system(check) == 0;
}

static void get_drive_root(const char *drive, char *out, size_t sz) {
    if (strcmp(drive, "A") == 0 && g_file_test("/mnt/floppyA", G_FILE_TEST_IS_DIR)) {
        snprintf(out, sz, "/mnt/floppyA");
    } else if (strcmp(drive, "B") == 0 && g_file_test("/mnt/floppyB", G_FILE_TEST_IS_DIR)) {
        snprintf(out, sz, "/mnt/floppyB");
    } else {
        snprintf(out, sz, "%s", novaos_storage_dir());
    }
}

static void build_full_path(const char *drive, const char *rel, char *out, size_t sz) {
    char root[512];
    get_drive_root(drive, root, sizeof(root));
    if (!rel || !*rel) snprintf(out, sz, "%s", root);
    else snprintf(out, sz, "%s/%s", root, rel);
}

static void format_bytes(unsigned long long b, char *out, size_t sz) {
    if (b >= 1024ULL * 1024 * 1024) snprintf(out, sz, "%.2f GB", (double)b / (1024.0 * 1024 * 1024));
    else if (b >= 1024ULL * 1024) snprintf(out, sz, "%.1f MB", (double)b / (1024.0 * 1024));
    else if (b >= 1024ULL) snprintf(out, sz, "%.1f KB", (double)b / 1024.0);
    else snprintf(out, sz, "%llu B", b);
}

static void open_file_native(const char *full) {
    if (!full || !*full) return;
    const char *ext = strrchr(full, '.');
    if (ext) {
        if (strcasecmp(ext, ".mp4") == 0 || strcasecmp(ext, ".mkv") == 0 ||
            strcasecmp(ext, ".webm") == 0 || strcasecmp(ext, ".avi") == 0) {
            novaos_launch_app("videoplayer", full);
            return;
        }
        if (strcasecmp(ext, ".mp3") == 0 || strcasecmp(ext, ".wav") == 0 ||
            strcasecmp(ext, ".ogg") == 0 || strcasecmp(ext, ".flac") == 0) {
            novaos_launch_app("musicstudio", full);
            return;
        }
        if (strcasecmp(ext, ".png") == 0 || strcasecmp(ext, ".jpg") == 0 ||
            strcasecmp(ext, ".jpeg") == 0 || strcasecmp(ext, ".webp") == 0 ||
            strcasecmp(ext, ".bmp") == 0 || strcasecmp(ext, ".gif") == 0) {
            novaos_launch_app("imageviewer", full);
            return;
        }
        if (strcasecmp(ext, ".exe") == 0) {
            if (fork() == 0) {
                setsid();
                execlp("wine64", "wine64", full, (char *)NULL);
                execlp("wine", "wine", full, (char *)NULL);
                _exit(127);
            }
            return;
        }
        if (strcasecmp(ext, ".c") == 0 || strcasecmp(ext, ".py") == 0 || strcasecmp(ext, ".sh") == 0 ||
            strcasecmp(ext, ".js") == 0 || strcasecmp(ext, ".json") == 0) {
            novaos_launch_app("codeide", full);
            return;
        }
    }
    novaos_launch_app("notepad", full);
}

static void nav_to(FilesCtx *f, const char *drive, const char *rel) {
    snprintf(f->cur_drive, sizeof(f->cur_drive), "%s", drive ? drive : "ThisPC");
    snprintf(f->cur_rel, sizeof(f->cur_rel), "%s", rel ? rel : "");
    f->selected_full[0] = '\0';
    refresh_view(f);
}

static void on_sb_nav(GtkButton *b, gpointer data) {
    (void)b;
    const char *spec = (const char *)data;
    if (strcmp(spec, "ThisPC") == 0) nav_to(&g_fs, "ThisPC", "");
    else if (strcmp(spec, "A:") == 0) nav_to(&g_fs, "A", "");
    else if (strcmp(spec, "B:") == 0) nav_to(&g_fs, "B", "");
    else if (strcmp(spec, "C:") == 0) nav_to(&g_fs, "C", "");
    else nav_to(&g_fs, "C", spec);
}

static void on_drive_card_click(GtkButton *b, gpointer data) {
    (void)b;
    nav_to(&g_fs, (const char *)data, "");
}

typedef struct {
    char name[256];
    char rel[512];
    char full[1024];
    bool is_dir;
} RowItem;

static void on_list_row_act(GtkListBox *lb, GtkListBoxRow *row, gpointer data) {
    (void)lb; (void)data;
    if (!row) return;
    RowItem *ri = (RowItem *)g_object_get_data(G_OBJECT(row), "ritem");
    if (!ri) return;
    if (ri->is_dir) nav_to(&g_fs, g_fs.cur_drive, ri->rel);
    else open_file_native(ri->full);
}

static void on_list_row_sel(GtkListBox *lb, GtkListBoxRow *row, gpointer data) {
    (void)lb; (void)data;
    if (!row) return;
    RowItem *ri = (RowItem *)g_object_get_data(G_OBJECT(row), "ritem");
    if (!ri) return;
    snprintf(g_fs.selected_full, sizeof(g_fs.selected_full), "%s", ri->full);
    g_fs.selected_is_dir = ri->is_dir;
}

static void refresh_view(FilesCtx *f) {
    GList *ch = gtk_container_get_children(GTK_CONTAINER(f->content_box));
    for (GList *it = ch; it; it = it->next) gtk_widget_destroy(GTK_WIDGET(it->data));
    g_list_free(ch);

    if (strcmp(f->cur_drive, "ThisPC") == 0) {
        gtk_entry_set_text(GTK_ENTRY(f->addr_entry), novaos_tr(&f->st, "this_pc"));
        GtkWidget *hdr = gtk_label_new(novaos_tr(&f->st, "drives_hdr"));
        gtk_widget_set_halign(hdr, GTK_ALIGN_START);
        gtk_box_pack_start(GTK_BOX(f->content_box), hdr, FALSE, FALSE, 6);

        GtkWidget *flow = gtk_flow_box_new();
        gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(flow), 3);
        gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(flow), GTK_SELECTION_NONE);

        const char *dids[3] = {"C", "A", "B"};
        const char *dnames[3] = {novaos_tr(&f->st, "local_disk"), "Floppy Disk (A:)", "Floppy Disk (B:)"};
        const char *dsub[3] = {"Local Disk", "Floppy", "Floppy"};
        int shown = 0;
        for (int i = 0; i < 3; i++) {
            if (i == 1 && !probe_floppy_mount("/dev/fd0", "/mnt/floppyA")) continue;
            if (i == 2 && !probe_floppy_mount("/dev/fd1", "/mnt/floppyB")) continue;
            char rp[512];
            get_drive_root(dids[i], rp, sizeof(rp));
            struct statvfs sv;
            char free_s[64], tot_s[64] = "";
            snprintf(free_s, sizeof(free_s), "%s", novaos_tr(&f->st, "ready"));
            if (statvfs(rp, &sv) == 0) {
                format_bytes((unsigned long long)sv.f_bavail * sv.f_frsize, free_s, sizeof(free_s));
                format_bytes((unsigned long long)sv.f_blocks * sv.f_frsize, tot_s, sizeof(tot_s));
            }
            char ctxt[256];
            snprintf(ctxt, sizeof(ctxt), "%s\n%s\n%s / %s",
                     dnames[i], dsub[i], free_s, tot_s[0] ? tot_s : free_s);
            GtkWidget *btn = gtk_button_new_with_label(ctxt);
            gtk_widget_set_size_request(btn, 220, 88);
            gtk_style_context_add_class(gtk_widget_get_style_context(btn), "nova-card");
            g_signal_connect(btn, "clicked", G_CALLBACK(on_drive_card_click), (gpointer)dids[i]);
            gtk_container_add(GTK_CONTAINER(flow), btn);
            shown++;
        }
        gtk_box_pack_start(GTK_BOX(f->content_box), flow, FALSE, FALSE, 4);
        char sbuf[96];
        snprintf(sbuf, sizeof(sbuf), "%d %s", shown, novaos_tr(&f->st, "drives_ready"));
        gtk_label_set_text(GTK_LABEL(f->status_lbl), sbuf);
        gtk_widget_show_all(f->content_box);
        return;
    }

    char addr[600], full[1024];
    if (f->cur_rel[0]) snprintf(addr, sizeof(addr), "%s:\\%s", f->cur_drive, f->cur_rel);
    else snprintf(addr, sizeof(addr), "%s:\\", f->cur_drive);
    gtk_entry_set_text(GTK_ENTRY(f->addr_entry), addr);

    build_full_path(f->cur_drive, f->cur_rel, full, sizeof(full));
    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    GtkWidget *lb = gtk_list_box_new();
    g_signal_connect(lb, "row-activated", G_CALLBACK(on_list_row_act), NULL);
    g_signal_connect(lb, "row-selected", G_CALLBACK(on_list_row_sel), NULL);
    gtk_container_add(GTK_CONTAINER(sc), lb);

    DIR *d = opendir(full);
    int items = 0;
    if (d) {
        struct dirent *de;
        while ((de = readdir(d)) != NULL) {
            if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
            RowItem *ri = g_new0(RowItem, 1);
            snprintf(ri->name, sizeof(ri->name), "%s", de->d_name);
            if (f->cur_rel[0]) snprintf(ri->rel, sizeof(ri->rel), "%s/%s", f->cur_rel, de->d_name);
            else snprintf(ri->rel, sizeof(ri->rel), "%s", de->d_name);
            snprintf(ri->full, sizeof(ri->full), "%s/%s", full, de->d_name);
            struct stat st;
            ri->is_dir = (stat(ri->full, &st) == 0 && S_ISDIR(st.st_mode));
            char sz_str[32] = "Folder";
            if (!ri->is_dir) format_bytes((unsigned long long)st.st_size, sz_str, sizeof(sz_str));

            GtkWidget *row = gtk_list_box_row_new();
            GtkWidget *rbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
            gtk_container_set_border_width(GTK_CONTAINER(rbox), 6);
            char ntxt[320];
            snprintf(ntxt, sizeof(ntxt), "%s  %s", ri->is_dir ? "[DIR]" : "     ", ri->name);
            GtkWidget *nl = gtk_label_new(ntxt);
            gtk_widget_set_halign(nl, GTK_ALIGN_START);
            GtkWidget *sl = gtk_label_new(sz_str);
            gtk_box_pack_start(GTK_BOX(rbox), nl, TRUE, TRUE, 0);
            gtk_box_pack_end(GTK_BOX(rbox), sl, FALSE, FALSE, 6);
            gtk_container_add(GTK_CONTAINER(row), rbox);
            g_object_set_data_full(G_OBJECT(row), "ritem", ri, g_free);
            gtk_list_box_insert(GTK_LIST_BOX(lb), row, -1);
            items++;
        }
        closedir(d);
    }
    gtk_box_pack_start(GTK_BOX(f->content_box), sc, TRUE, TRUE, 0);
    char sbuf[64];
    snprintf(sbuf, sizeof(sbuf), "%d item(s)", items);
    gtk_label_set_text(GTK_LABEL(f->status_lbl), sbuf);
    gtk_widget_show_all(f->content_box);
}

static void on_up_click(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    if (strcmp(g_fs.cur_drive, "ThisPC") == 0) return;
    if (!g_fs.cur_rel[0]) { nav_to(&g_fs, "ThisPC", ""); return; }
    char *slash = strrchr(g_fs.cur_rel, '/');
    if (slash) { *slash = '\0'; refresh_view(&g_fs); }
    else nav_to(&g_fs, g_fs.cur_drive, "");
}

static void on_ref_click(GtkButton *b, gpointer d) { (void)b; (void)d; refresh_view(&g_fs); }

static void on_new_folder(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    if (strcmp(g_fs.cur_drive, "ThisPC") == 0) nav_to(&g_fs, "C", "Downloads");
    GtkWidget *dlg = gtk_dialog_new_with_buttons("New Folder", GTK_WINDOW(g_fs.win),
        GTK_DIALOG_MODAL, "_Cancel", GTK_RESPONSE_CANCEL, "_Create", GTK_RESPONSE_ACCEPT, NULL);
    GtkWidget *ent = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(ent), "New Folder");
    gtk_container_add(GTK_CONTAINER(gtk_dialog_get_content_area(GTK_DIALOG(dlg))), ent);
    gtk_widget_show_all(dlg);
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        const char *nm = gtk_entry_get_text(GTK_ENTRY(ent));
        if (nm && *nm) {
            char cur[1024], nf[1280];
            build_full_path(g_fs.cur_drive, g_fs.cur_rel, cur, sizeof(cur));
            snprintf(nf, sizeof(nf), "%s/%s", cur, nm);
            g_mkdir_with_parents(nf, 0755);
            refresh_view(&g_fs);
        }
    }
    gtk_widget_destroy(dlg);
}

static void on_dl_url(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    if (strcmp(g_fs.cur_drive, "ThisPC") == 0) nav_to(&g_fs, "C", "Downloads");
    GtkWidget *dlg = gtk_dialog_new_with_buttons("Download File from URL", GTK_WINDOW(g_fs.win),
        GTK_DIALOG_MODAL, "_Cancel", GTK_RESPONSE_CANCEL, "_Download", GTK_RESPONSE_ACCEPT, NULL);
    GtkWidget *ent = gtk_entry_new();
    gtk_widget_set_size_request(ent, 420, -1);
    gtk_entry_set_placeholder_text(GTK_ENTRY(ent), "https://...");
    gtk_container_add(GTK_CONTAINER(gtk_dialog_get_content_area(GTK_DIALOG(dlg))), ent);
    gtk_widget_show_all(dlg);
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        const char *url = gtk_entry_get_text(GTK_ENTRY(ent));
        if (url && *url) {
            const char *base = strrchr(url, '/');
            const char *fname = (base && base[1]) ? base + 1 : "downloaded_file";
            char cur[1024], dst[1280], err[256];
            build_full_path(g_fs.cur_drive, g_fs.cur_rel, cur, sizeof(cur));
            snprintf(dst, sizeof(dst), "%s/%s", cur, fname);
            char *q = strchr(dst, '?'); if (q) *q = '\0';
            if (novaos_http_download(url, dst, NULL, NULL, err, sizeof(err))) {
                gtk_label_set_text(GTK_LABEL(g_fs.status_lbl), "Download complete!");
            } else {
                gtk_label_set_text(GTK_LABEL(g_fs.status_lbl), err);
            }
            refresh_view(&g_fs);
        }
    }
    gtk_widget_destroy(dlg);
}

static void on_del_sel(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    if (!g_fs.selected_full[0]) return;
    char cmd[1280];
    snprintf(cmd, sizeof(cmd), "rm -rf '%s'", g_fs.selected_full);
    if (system(cmd) == 0) refresh_view(&g_fs);
}

int main(int argc, char *argv[]) {
    gtk_init(&argc, &argv);
    memset(&g_fs, 0, sizeof(g_fs));
    novaos_state_load(&g_fs.st);

    const char *init_path = "ThisPC";
    for (int i = 1; i + 1 < argc; i++) {
        if (strcmp(argv[i], "--path") == 0) init_path = argv[i + 1];
    }

    GtkWidget *body = NULL;
    g_fs.win = novaos_create_window(novaos_tr(&g_fs.st, "files"), 960, 620, &g_fs.st, &body, NULL);
    g_signal_connect(g_fs.win, "destroy", G_CALLBACK(gtk_main_quit), NULL);

    /* Toolbar */
    GtkWidget *tb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_container_set_border_width(GTK_CONTAINER(tb), 8);
    GtkWidget *b_up = gtk_button_new_with_label(novaos_tr(&g_fs.st, "up"));
    GtkWidget *b_ref = gtk_button_new_with_label("⟳");
    g_fs.addr_entry = gtk_entry_new();
    gtk_editable_set_editable(GTK_EDITABLE(g_fs.addr_entry), FALSE);
    GtkWidget *b_nf = gtk_button_new_with_label(novaos_tr(&g_fs.st, "new_folder"));
    GtkWidget *b_dl = gtk_button_new_with_label(novaos_tr(&g_fs.st, "dl_url"));
    GtkWidget *b_del = gtk_button_new_with_label(novaos_tr(&g_fs.st, "delete"));
    gtk_style_context_add_class(gtk_widget_get_style_context(b_dl), "nova-btn-primary");
    g_signal_connect(b_up, "clicked", G_CALLBACK(on_up_click), NULL);
    g_signal_connect(b_ref, "clicked", G_CALLBACK(on_ref_click), NULL);
    g_signal_connect(b_nf, "clicked", G_CALLBACK(on_new_folder), NULL);
    g_signal_connect(b_dl, "clicked", G_CALLBACK(on_dl_url), NULL);
    g_signal_connect(b_del, "clicked", G_CALLBACK(on_del_sel), NULL);
    gtk_box_pack_start(GTK_BOX(tb), b_up, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tb), b_ref, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tb), g_fs.addr_entry, TRUE, TRUE, 4);
    gtk_box_pack_start(GTK_BOX(tb), b_nf, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tb), b_dl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tb), b_del, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(body), tb, FALSE, FALSE, 0);

    GtkWidget *main_h = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_box_pack_start(GTK_BOX(body), main_h, TRUE, TRUE, 0);

    /* Sidebar */
    GtkWidget *sb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_size_request(sb, 190, -1);
    gtk_style_context_add_class(gtk_widget_get_style_context(sb), "nova-sidebar");
    const char *qa_lbls[] = {
        novaos_tr(&g_fs.st, "this_pc"), novaos_tr(&g_fs.st, "local_disk"),
        novaos_tr(&g_fs.st, "desktop"), novaos_tr(&g_fs.st, "downloads"),
        novaos_tr(&g_fs.st, "documents"), novaos_tr(&g_fs.st, "pictures"),
        novaos_tr(&g_fs.st, "videos"), novaos_tr(&g_fs.st, "music"),
        novaos_tr(&g_fs.st, "packages")
    };
    const char *qa_vals[] = {"ThisPC", "C:", "Desktop", "Downloads", "Documents", "Pictures", "Videos", "Music", "Packages"};
    for (int i = 0; i < 9; i++) {
        GtkWidget *b = gtk_button_new_with_label(qa_lbls[i]);
        gtk_style_context_add_class(gtk_widget_get_style_context(b), "nova-sidebar-btn");
        g_signal_connect(b, "clicked", G_CALLBACK(on_sb_nav), (gpointer)qa_vals[i]);
        gtk_box_pack_start(GTK_BOX(sb), b, FALSE, FALSE, 0);
    }
    if (probe_floppy_mount("/dev/fd0", "/mnt/floppyA")) {
        GtkWidget *ba = gtk_button_new_with_label("Floppy (A:)");
        gtk_style_context_add_class(gtk_widget_get_style_context(ba), "nova-sidebar-btn");
        g_signal_connect(ba, "clicked", G_CALLBACK(on_sb_nav), "A:");
        gtk_box_pack_start(GTK_BOX(sb), ba, FALSE, FALSE, 0);
    }
    if (probe_floppy_mount("/dev/fd1", "/mnt/floppyB")) {
        GtkWidget *bb = gtk_button_new_with_label("Floppy (B:)");
        gtk_style_context_add_class(gtk_widget_get_style_context(bb), "nova-sidebar-btn");
        g_signal_connect(bb, "clicked", G_CALLBACK(on_sb_nav), "B:");
        gtk_box_pack_start(GTK_BOX(sb), bb, FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(main_h), sb, FALSE, FALSE, 0);

    GtkWidget *right_v = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    g_fs.content_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_container_set_border_width(GTK_CONTAINER(g_fs.content_box), 12);
    g_fs.status_lbl = gtk_label_new(novaos_tr(&g_fs.st, "ready"));
    gtk_widget_set_halign(g_fs.status_lbl, GTK_ALIGN_START);
    gtk_widget_set_margin_start(g_fs.status_lbl, 12);
    gtk_widget_set_margin_bottom(g_fs.status_lbl, 6);
    gtk_box_pack_start(GTK_BOX(right_v), g_fs.content_box, TRUE, TRUE, 0);
    gtk_box_pack_end(GTK_BOX(right_v), g_fs.status_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(main_h), right_v, TRUE, TRUE, 0);

    gtk_widget_show_all(g_fs.win);
    if (strcmp(init_path, "ThisPC") == 0) nav_to(&g_fs, "ThisPC", "");
    else nav_to(&g_fs, "C", init_path);

    gtk_main();
    return 0;
}
