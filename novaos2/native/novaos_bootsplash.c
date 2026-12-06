#include <gtk/gtk.h>
#include <pango/pangocairo.h>
#include <fontconfig/fontconfig.h>
#include <math.h>
#include <string.h>
#include <unistd.h>

static GdkPixbuf *g_logo = NULL;
static guint g_frame = 0;
static gunichar g_first = 0xE100; /* newbootspin.fnt (E100-E176) by default */
static guint g_count = 119;
static PangoFontDescription *g_spin_desc = NULL;
static PangoFontDescription *g_text_desc = NULL;
static gboolean g_use_font = FALSE;
static gchar g_status[256] = "Starting Nova OS 2.00 Beta 5...";
static gchar g_last_drawn_status[256] = "";

static void read_boot_stage(void) {
    const gchar *paths[] = { "/run/novaos_boot_stage", "/tmp/novaos_boot_stage", NULL };
    for (int i = 0; paths[i]; i++) {
        gchar *buf = NULL;
        gsize len = 0;
        if (g_file_get_contents(paths[i], &buf, &len, NULL) && buf) {
            g_strstrip(buf);
            if (*buf) {
                g_strlcpy(g_status, buf, sizeof(g_status));
                g_free(buf);
                return;
            }
            g_free(buf);
        }
    }
}

static void detect_spinner_mode(void) {
    gchar *contents = NULL;
    gsize len = 0;
    if (g_file_get_contents("/opt/novaos2/system_state.json", &contents, &len, NULL) && contents) {
        if (strstr(contents, "oldbootspin") != NULL) {
            g_first = 0xE052; /* oldbootspin.fnt (E052-E0CB) */
            g_count = 122;
        }
        g_free(contents);
    }
    const gchar *font_paths[] = {
        "/opt/novaos2/assets/segoe_slboot.ttf",
        "/usr/share/fonts/truetype/novaos/segoe_slboot.ttf",
        NULL
    };
    for (int i = 0; font_paths[i]; i++) {
        if (g_file_test(font_paths[i], G_FILE_TEST_EXISTS)) {
            if (FcConfigAppFontAddFile(NULL, (const FcChar8 *)font_paths[i])) {
                g_use_font = TRUE;
                break;
            }
        }
    }
    g_spin_desc = pango_font_description_from_string("Segoe Boot Semilight 34");
    g_text_desc = pango_font_description_from_string("Segoe Boot Semilight 15");
    read_boot_stage();
}

static gboolean on_draw(GtkWidget *w, cairo_t *cr, gpointer data) {
    GtkAllocation a;
    gtk_widget_get_allocation(w, &a);
    double cx = a.width / 2.0;
    double cy = a.height / 2.0;

    cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
    cairo_paint(cr);

    if (g_logo) {
        double lw = gdk_pixbuf_get_width(g_logo);
        double lh = gdk_pixbuf_get_height(g_logo);
        double sc = 185.0 / (lw > lh ? lw : lh);
        cairo_save(cr);
        cairo_translate(cr, cx - (lw * sc) / 2.0, cy - 110.0 - (lh * sc) / 2.0);
        cairo_scale(cr, sc, sc);
        gdk_cairo_set_source_pixbuf(cr, g_logo, 0, 0);
        cairo_paint(cr);
        cairo_restore(cr);
    }

    double sy = cy + 68.0;
    if (g_use_font && g_spin_desc) {
        gchar utf8[8] = {0};
        gint ulen = g_unichar_to_utf8(g_first + (g_frame % g_count), utf8);
        utf8[ulen] = '\0';
        PangoLayout *lay = pango_cairo_create_layout(cr);
        pango_layout_set_font_description(lay, g_spin_desc);
        pango_layout_set_text(lay, utf8, ulen);
        int pw = 0, ph = 0;
        pango_layout_get_pixel_size(lay, &pw, &ph);
        cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
        cairo_move_to(cr, cx - pw / 2.0, sy - ph / 2.0);
        pango_cairo_show_layout(cr, lay);
        g_object_unref(lay);
    } else {
        /* Fallback sweeping new-style ring if font missing */
        double a0 = (g_frame % 48) * (2.0 * G_PI / 48.0);
        cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
        cairo_set_line_width(cr, 3.8);
        cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
        cairo_arc(cr, cx, sy, 18.0, a0, a0 + 3.6);
        cairo_stroke(cr);
    }

    if (g_text_desc && g_status[0]) {
        PangoLayout *tlay = pango_cairo_create_layout(cr);
        pango_layout_set_font_description(tlay, g_text_desc);
        pango_layout_set_text(tlay, g_status, -1);
        int tw = 0, th = 0;
        pango_layout_get_pixel_size(tlay, &tw, &th);
        cairo_set_source_rgb(cr, 0.86, 0.91, 0.97);
        cairo_move_to(cr, cx - tw / 2.0, cy + 122.0);
        pango_cairo_show_layout(cr, tlay);
        g_object_unref(tlay);
        g_strlcpy(g_last_drawn_status, g_status, sizeof(g_last_drawn_status));
    }
    return FALSE;
}

static gboolean on_tick(gpointer w) {
    if (g_file_test("/tmp/.novaos_ui_ready", G_FILE_TEST_EXISTS)) {
        gtk_main_quit();
        return FALSE;
    }
    g_frame = (g_frame + 1) % g_count;
    read_boot_stage();
    GtkAllocation a;
    gtk_widget_get_allocation(GTK_WIDGET(w), &a);
    if (g_strcmp0(g_status, g_last_drawn_status) != 0) {
        gtk_widget_queue_draw_area(GTK_WIDGET(w), (a.width / 2) - 400, (a.height / 2) + 8, 800, 175);
    } else {
        gtk_widget_queue_draw_area(GTK_WIDGET(w), (a.width / 2) - 60, (a.height / 2) + 8, 120, 120);
    }
    return TRUE;
}

int main(int argc, char *argv[]) {
    gtk_init(&argc, &argv);
    detect_spinner_mode();

    GdkScreen *scr = gdk_screen_get_default();
    gint sw = scr ? gdk_screen_get_width(scr) : 1920;
    gint sh = scr ? gdk_screen_get_height(scr) : 1080;

    if (g_file_test("/opt/novaos2/assets/nova_n_transparent.png", G_FILE_TEST_EXISTS)) {
        g_logo = gdk_pixbuf_new_from_file("/opt/novaos2/assets/nova_n_transparent.png", NULL);
    }

    GtkWidget *win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_decorated(GTK_WINDOW(win), FALSE);
    gtk_window_set_keep_above(GTK_WINDOW(win), TRUE);
    gtk_window_set_default_size(GTK_WINDOW(win), sw, sh);
    gtk_window_move(GTK_WINDOW(win), 0, 0);

    GtkWidget *da = gtk_drawing_area_new();
    g_signal_connect(da, "draw", G_CALLBACK(on_draw), NULL);
    gtk_container_add(GTK_CONTAINER(win), da);

    gtk_widget_show_all(win);
    g_timeout_add(45, on_tick, da);
    gtk_main();
    if (g_spin_desc) pango_font_description_free(g_spin_desc);
    if (g_text_desc) pango_font_description_free(g_text_desc);
    return 0;
}
