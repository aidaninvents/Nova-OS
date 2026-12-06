/*
 * novaos_apps_games.h - Native interactive GTK3/Cairo productivity, studio & game apps
 * for Nova OS 2.00 Beta 5.
 */
#ifndef NOVAOS_APPS_GAMES_H
#define NOVAOS_APPS_GAMES_H

#include "novaos_core.h"
#include "novaos_json.h"
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static GtkWidget *na_make_title_row(const char *heading, const char *sub) {
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_margin_bottom(box, 8);
    GtkWidget *h = gtk_label_new(NULL);
    gchar *mh = g_markup_printf_escaped("<span weight='bold' size='large'>%s</span>", heading);
    gtk_label_set_markup(GTK_LABEL(h), mh);
    g_free(mh);
    gtk_widget_set_halign(h, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(box), h, FALSE, FALSE, 0);
    if (sub && *sub) {
        GtkWidget *s = gtk_label_new(sub);
        gtk_style_context_add_class(gtk_widget_get_style_context(s), "dim");
        gtk_widget_set_halign(s, GTK_ALIGN_START);
        gtk_box_pack_start(GTK_BOX(box), s, FALSE, FALSE, 0);
    }
    return box;
}

/* ==================== CALCULATOR ==================== */
typedef struct {
    GtkWidget *disp;
    char expr[256];
} CalcCtx;

static double calc_eval_expr(const char *s, bool *ok) {
    /* Shunting-yard / recursive descent over + - * / ( ) */
    const char *p = s;
    double vals[64]; char ops[64];
    int vn = 0, on = 0;
    bool expect_num = true;
    *ok = true;
    while (*p) {
        if (isspace((unsigned char)*p)) { p++; continue; }
        if (expect_num && (isdigit((unsigned char)*p) || *p == '.' || *p == '-')) {
            char *end = NULL;
            double v = strtod(p, &end);
            if (end == p) { *ok = false; return 0; }
            if (vn < 64) vals[vn++] = v;
            p = end;
            expect_num = false;
        } else if (*p == '(') {
            if (on < 64) ops[on++] = '(';
            p++;
            expect_num = true;
        } else if (*p == ')') {
            while (on > 0 && ops[on - 1] != '(') {
                char op = ops[--on];
                if (vn < 2) { *ok = false; return 0; }
                double b = vals[--vn], a = vals[--vn];
                vals[vn++] = (op == '+') ? a + b : (op == '-') ? a - b : (op == '*') ? a * b : (b != 0 ? a / b : 0);
            }
            if (on > 0 && ops[on - 1] == '(') on--;
            p++;
            expect_num = false;
        } else if (strchr("+-*/", *p)) {
            int prec = (*p == '*' || *p == '/') ? 2 : 1;
            while (on > 0 && ops[on - 1] != '(' && ((ops[on - 1] == '*' || ops[on - 1] == '/') ? 2 : 1) >= prec) {
                char op = ops[--on];
                if (vn < 2) { *ok = false; return 0; }
                double b = vals[--vn], a = vals[--vn];
                vals[vn++] = (op == '+') ? a + b : (op == '-') ? a - b : (op == '*') ? a * b : (b != 0 ? a / b : 0);
            }
            if (on < 64) ops[on++] = *p;
            p++;
            expect_num = true;
        } else {
            *ok = false; return 0;
        }
    }
    while (on > 0) {
        char op = ops[--on];
        if (op == '(' || vn < 2) { *ok = false; return 0; }
        double b = vals[--vn], a = vals[--vn];
        if (op == '/' && b == 0) { *ok = false; return 0; }
        vals[vn++] = (op == '+') ? a + b : (op == '-') ? a - b : (op == '*') ? a * b : a / b;
    }
    if (vn != 1) { *ok = false; return 0; }
    return vals[0];
}

static void on_calc_btn(GtkButton *b, CalcCtx *c) {
    const char *lbl = gtk_button_get_label(b);
    if (strcmp(lbl, "C") == 0) {
        c->expr[0] = '\0';
        gtk_entry_set_text(GTK_ENTRY(c->disp), "0");
        return;
    }
    if (strcmp(lbl, "←") == 0) {
        size_t n = strlen(c->expr);
        if (n > 0) c->expr[n - 1] = '\0';
        gtk_entry_set_text(GTK_ENTRY(c->disp), c->expr[0] ? c->expr : "0");
        return;
    }
    if (strcmp(lbl, "=") == 0) {
        bool ok = false;
        double r = calc_eval_expr(c->expr, &ok);
        if (!ok) {
            gtk_entry_set_text(GTK_ENTRY(c->disp), "Error");
            c->expr[0] = '\0';
        } else {
            snprintf(c->expr, sizeof(c->expr), "%.10g", r);
            gtk_entry_set_text(GTK_ENTRY(c->disp), c->expr);
        }
        return;
    }
    if (strlen(c->expr) + strlen(lbl) + 1 < sizeof(c->expr)) {
        strcat(c->expr, lbl);
        gtk_entry_set_text(GTK_ENTRY(c->disp), c->expr);
    }
}

static void build_app_calculator(GtkWidget *body, const NovaState *st) {
    (void)st;
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_start(box, 16); gtk_widget_set_margin_end(box, 16);
    gtk_widget_set_margin_top(box, 14); gtk_widget_set_margin_bottom(box, 16);
    gtk_box_pack_start(GTK_BOX(body), box, TRUE, TRUE, 0);

    CalcCtx *c = g_new0(CalcCtx, 1);
    c->disp = gtk_entry_new();
    gtk_entry_set_alignment(GTK_ENTRY(c->disp), 1.0f);
    gtk_entry_set_text(GTK_ENTRY(c->disp), "0");
    gtk_editable_set_editable(GTK_EDITABLE(c->disp), FALSE);
    gtk_widget_set_size_request(c->disp, -1, 52);
    gtk_box_pack_start(GTK_BOX(box), c->disp, FALSE, FALSE, 0);

    const char *keys[5][4] = {
        {"(", ")", "←", "C"},
        {"7", "8", "9", "/"},
        {"4", "5", "6", "*"},
        {"1", "2", "3", "-"},
        {"0", ".", "=", "+"}
    };
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 6);
    gtk_grid_set_row_homogeneous(GTK_GRID(grid), TRUE);
    gtk_grid_set_column_homogeneous(GTK_GRID(grid), TRUE);
    for (int r = 0; r < 5; r++) {
        for (int col = 0; col < 4; col++) {
            GtkWidget *btn = gtk_button_new_with_label(keys[r][col]);
            if (strcmp(keys[r][col], "=") == 0)
                gtk_style_context_add_class(gtk_widget_get_style_context(btn), "primary");
            g_signal_connect(btn, "clicked", G_CALLBACK(on_calc_btn), c);
            gtk_grid_attach(GTK_GRID(grid), btn, col, r, 1, 1);
        }
    }
    gtk_box_pack_start(GTK_BOX(box), grid, TRUE, TRUE, 0);
}

/* ==================== CLOCK + STOPWATCH + TIMER ==================== */
typedef struct {
    GtkWidget *time_lbl, *date_lbl, *tz_lbl, *sw_lbl, *tm_lbl;
    gboolean sw_run, tm_run;
    gint64 sw_ms, tm_sec;
} ClockCtx;

static gboolean on_clock_tick(gpointer ud) {
    ClockCtx *cx = ud;
    if (!GTK_IS_WIDGET(cx->time_lbl)) return FALSE;
    time_t now = time(NULL);
    struct tm tmv; localtime_r(&now, &tmv);
    char tb[64], db[96];
    strftime(tb, sizeof(tb), "%H:%M:%S", &tmv);
    strftime(db, sizeof(db), "%A, %B %d, %Y", &tmv);
    gchar *mk = g_markup_printf_escaped("<span weight='bold' size='32000'>%s</span>", tb);
    gtk_label_set_markup(GTK_LABEL(cx->time_lbl), mk);
    g_free(mk);
    gtk_label_set_text(GTK_LABEL(cx->date_lbl), db);

    struct tm u; gmtime_r(&now, &u);
    char wb[256];
    snprintf(wb, sizeof(wb), "UTC: %02d:%02d  |  New York: %02d:%02d  |  Tokyo: %02d:%02d",
             u.tm_hour, u.tm_min, (u.tm_hour + 19) % 24, u.tm_min, (u.tm_hour + 9) % 24, u.tm_min);
    gtk_label_set_text(GTK_LABEL(cx->tz_lbl), wb);

    if (cx->sw_run) {
        cx->sw_ms += 250;
        gint64 s = cx->sw_ms / 1000;
        char sb[64];
        snprintf(sb, sizeof(sb), "%02lld:%02lld.%d", (long long)(s / 60), (long long)(s % 60), (int)((cx->sw_ms % 1000) / 100));
        gtk_label_set_text(GTK_LABEL(cx->sw_lbl), sb);
    }
    return TRUE;
}

static gboolean on_timer_1s(gpointer ud) {
    ClockCtx *cx = ud;
    if (!GTK_IS_WIDGET(cx->tm_lbl)) return FALSE;
    if (cx->tm_run && cx->tm_sec > 0) {
        cx->tm_sec--;
        char tb[64];
        snprintf(tb, sizeof(tb), "%02lld:%02lld", (long long)(cx->tm_sec / 60), (long long)(cx->tm_sec % 60));
        gtk_label_set_text(GTK_LABEL(cx->tm_lbl), tb);
        if (cx->tm_sec == 0) cx->tm_run = FALSE;
    }
    return TRUE;
}

static void on_sw_toggle(GtkButton *b, ClockCtx *c) { (void)b; c->sw_run = !c->sw_run; }
static void on_sw_reset(GtkButton *b, ClockCtx *c) { (void)b; c->sw_run = FALSE; c->sw_ms = 0; gtk_label_set_text(GTK_LABEL(c->sw_lbl), "00:00.0"); }
static void on_tm_add(GtkButton *b, ClockCtx *c) {
    (void)b; c->tm_sec += 60; c->tm_run = TRUE;
    char tb[64]; snprintf(tb, sizeof(tb), "%02lld:%02lld", (long long)(c->tm_sec / 60), (long long)(c->tm_sec % 60));
    gtk_label_set_text(GTK_LABEL(c->tm_lbl), tb);
}
static void on_tm_reset(GtkButton *b, ClockCtx *c) { (void)b; c->tm_run = FALSE; c->tm_sec = 0; gtk_label_set_text(GTK_LABEL(c->tm_lbl), "00:00"); }

static void build_app_clock(GtkWidget *body, const NovaState *st) {
    (void)st;
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_start(box, 18); gtk_widget_set_margin_end(box, 18);
    gtk_widget_set_margin_top(box, 16); gtk_widget_set_margin_bottom(box, 16);
    gtk_box_pack_start(GTK_BOX(body), box, TRUE, TRUE, 0);

    ClockCtx *cx = g_new0(ClockCtx, 1);
    cx->time_lbl = gtk_label_new("");
    cx->date_lbl = gtk_label_new("");
    cx->tz_lbl = gtk_label_new("");
    gtk_box_pack_start(GTK_BOX(box), cx->time_lbl, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(box), cx->date_lbl, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), cx->tz_lbl, FALSE, FALSE, 4);

    GtkWidget *sw_card = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_style_context_add_class(gtk_widget_get_style_context(sw_card), "card");
    cx->sw_lbl = gtk_label_new("00:00.0");
    GtkWidget *sw_btn = gtk_button_new_with_label("Start / Pause");
    GtkWidget *sw_rst = gtk_button_new_with_label("Reset");
    g_signal_connect(sw_btn, "clicked", G_CALLBACK(on_sw_toggle), cx);
    g_signal_connect(sw_rst, "clicked", G_CALLBACK(on_sw_reset), cx);
    gtk_box_pack_start(GTK_BOX(sw_card), gtk_label_new("Stopwatch:"), FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(sw_card), cx->sw_lbl, TRUE, TRUE, 4);
    gtk_box_pack_start(GTK_BOX(sw_card), sw_btn, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(sw_card), sw_rst, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(box), sw_card, FALSE, FALSE, 0);

    GtkWidget *tm_card = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_style_context_add_class(gtk_widget_get_style_context(tm_card), "card");
    cx->tm_lbl = gtk_label_new("00:00");
    GtkWidget *tm_add = gtk_button_new_with_label("+1 Min");
    GtkWidget *tm_rst = gtk_button_new_with_label("Reset");
    g_signal_connect(tm_add, "clicked", G_CALLBACK(on_tm_add), cx);
    g_signal_connect(tm_rst, "clicked", G_CALLBACK(on_tm_reset), cx);
    gtk_box_pack_start(GTK_BOX(tm_card), gtk_label_new("Timer:"), FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(tm_card), cx->tm_lbl, TRUE, TRUE, 4);
    gtk_box_pack_start(GTK_BOX(tm_card), tm_add, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(tm_card), tm_rst, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(box), tm_card, FALSE, FALSE, 0);

    on_clock_tick(cx);
    g_timeout_add(250, on_clock_tick, cx);
    g_timeout_add_seconds(1, on_timer_1s, cx);
}

/* ==================== CALENDAR (Persistent JSON) ==================== */
typedef struct {
    GtkWidget *cal, *entry, *list;
    NovaJson *db;
    char db_path[512];
} CalCtx;

static void cal_refresh(CalCtx *cx) {
    GList *ch = gtk_container_get_children(GTK_CONTAINER(cx->list));
    for (GList *l = ch; l; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
    g_list_free(ch);
    guint y, m, d;
    gtk_calendar_get_date(GTK_CALENDAR(cx->cal), &y, &m, &d);
    char key[32]; snprintf(key, sizeof(key), "%04u-%02u-%02u", y, m + 1, d);
    NovaJson *arr = nj_obj_get(cx->db, key);
    if (arr && arr->type == NJ_ARRAY) {
        for (size_t i = 0; i < arr->count; i++) {
            const char *txt = (arr->items[i] && arr->items[i]->sval) ? arr->items[i]->sval : "";
            GtkWidget *lbl = gtk_label_new(txt);
            gtk_widget_set_halign(lbl, GTK_ALIGN_START);
            gtk_list_box_insert(GTK_LIST_BOX(cx->list), lbl, -1);
        }
    }
    gtk_widget_show_all(cx->list);
}

static void on_cal_day(GtkCalendar *cal, CalCtx *cx) { (void)cal; cal_refresh(cx); }
static void on_cal_add(GtkButton *b, CalCtx *cx) {
    (void)b;
    const char *txt = gtk_entry_get_text(GTK_ENTRY(cx->entry));
    if (!txt || !*txt) return;
    guint y, m, d; gtk_calendar_get_date(GTK_CALENDAR(cx->cal), &y, &m, &d);
    char key[32]; snprintf(key, sizeof(key), "%04u-%02u-%02u", y, m + 1, d);
    NovaJson *arr = nj_obj_get(cx->db, key);
    if (!arr || arr->type != NJ_ARRAY) {
        arr = nj_new_array();
        nj_obj_set(cx->db, key, arr);
    }
    nj_array_add(arr, nj_new_string(txt));
    nj_write_file(cx->db_path, cx->db);
    gtk_entry_set_text(GTK_ENTRY(cx->entry), "");
    cal_refresh(cx);
}

static void build_app_calendar(GtkWidget *body, const NovaState *st) {
    (void)st;
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_start(box, 14); gtk_widget_set_margin_end(box, 14);
    gtk_widget_set_margin_top(box, 12); gtk_widget_set_margin_bottom(box, 14);
    gtk_box_pack_start(GTK_BOX(body), box, TRUE, TRUE, 0);

    CalCtx *cx = g_new0(CalCtx, 1);
    snprintf(cx->db_path, sizeof(cx->db_path), "%s/Documents/calendar.json", novaos_storage_dir());
    cx->db = nj_parse_file(cx->db_path);
    if (!cx->db || cx->db->type != NJ_OBJECT) cx->db = nj_new_object();

    cx->cal = gtk_calendar_new();
    g_signal_connect(cx->cal, "day-selected", G_CALLBACK(on_cal_day), cx);
    gtk_box_pack_start(GTK_BOX(box), cx->cal, FALSE, FALSE, 0);

    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    cx->entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(cx->entry), "Event title for selected date...");
    GtkWidget *add = gtk_button_new_with_label("Add Event");
    gtk_style_context_add_class(gtk_widget_get_style_context(add), "primary");
    g_signal_connect(add, "clicked", G_CALLBACK(on_cal_add), cx);
    gtk_box_pack_start(GTK_BOX(row), cx->entry, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(row), add, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), row, FALSE, FALSE, 0);

    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    cx->list = gtk_list_box_new();
    gtk_container_add(GTK_CONTAINER(sc), cx->list);
    gtk_box_pack_start(GTK_BOX(box), sc, TRUE, TRUE, 0);
    cal_refresh(cx);
}

/* ==================== PAINT STUDIO (Real Cairo Canvas + PNG Export) ==================== */
typedef struct {
    GtkWidget *area, *col_btn;
    cairo_surface_t *surf;
    double px, py;
    gboolean down, eraser;
    double r, g, b;
    double size;
} PaintCtx;

static void paint_ensure_surf(PaintCtx *pc, int w, int h) {
    if (pc->surf && cairo_image_surface_get_width(pc->surf) == w && cairo_image_surface_get_height(pc->surf) == h)
        return;
    cairo_surface_t *ns = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w > 1 ? w : 720, h > 1 ? h : 460);
    cairo_t *cr = cairo_create(ns);
    cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_paint(cr);
    if (pc->surf) {
        cairo_set_source_surface(cr, pc->surf, 0, 0);
        cairo_paint(cr);
        cairo_surface_destroy(pc->surf);
    }
    cairo_destroy(cr);
    pc->surf = ns;
}

static gboolean on_paint_draw(GtkWidget *w, cairo_t *cr, PaintCtx *pc) {
    paint_ensure_surf(pc, gtk_widget_get_allocated_width(w), gtk_widget_get_allocated_height(w));
    cairo_set_source_surface(cr, pc->surf, 0, 0);
    cairo_paint(cr);
    return FALSE;
}

static gboolean on_paint_press(GtkWidget *w, GdkEventButton *ev, PaintCtx *pc) {
    (void)w;
    if (ev->button == 1) {
        pc->down = TRUE; pc->px = ev->x; pc->py = ev->y;
        paint_ensure_surf(pc, gtk_widget_get_allocated_width(w), gtk_widget_get_allocated_height(w));
        cairo_t *cr = cairo_create(pc->surf);
        if (pc->eraser) cairo_set_source_rgb(cr, 1, 1, 1);
        else cairo_set_source_rgb(cr, pc->r, pc->g, pc->b);
        cairo_arc(cr, ev->x, ev->y, pc->size * 0.5, 0, 6.2832);
        cairo_fill(cr);
        cairo_destroy(cr);
        gtk_widget_queue_draw(w);
    }
    return TRUE;
}

static gboolean on_paint_motion(GtkWidget *w, GdkEventMotion *ev, PaintCtx *pc) {
    if (!pc->down || !pc->surf) return FALSE;
    cairo_t *cr = cairo_create(pc->surf);
    if (pc->eraser) cairo_set_source_rgb(cr, 1, 1, 1);
    else cairo_set_source_rgb(cr, pc->r, pc->g, pc->b);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_width(cr, pc->size);
    cairo_move_to(cr, pc->px, pc->py);
    cairo_line_to(cr, ev->x, ev->y);
    cairo_stroke(cr);
    cairo_destroy(cr);
    pc->px = ev->x; pc->py = ev->y;
    gtk_widget_queue_draw(w);
    return TRUE;
}

static gboolean on_paint_rel(GtkWidget *w, GdkEventButton *ev, PaintCtx *pc) { (void)w; (void)ev; pc->down = FALSE; return TRUE; }
static void on_paint_col(GtkColorButton *cb, PaintCtx *pc) {
    GdkRGBA c; gtk_color_chooser_get_rgba(GTK_COLOR_CHOOSER(cb), &c);
    pc->r = c.red; pc->g = c.green; pc->b = c.blue; pc->eraser = FALSE;
}
static void on_paint_eraser(GtkToggleButton *tb, PaintCtx *pc) { pc->eraser = gtk_toggle_button_get_active(tb); }
static void on_paint_sz(GtkSpinButton *sb, PaintCtx *pc) { pc->size = gtk_spin_button_get_value(sb); }
static void on_paint_clear(GtkButton *b, PaintCtx *pc) {
    (void)b; if (!pc->surf) return;
    cairo_t *cr = cairo_create(pc->surf);
    cairo_set_source_rgb(cr, 1, 1, 1); cairo_paint(cr); cairo_destroy(cr);
    gtk_widget_queue_draw(pc->area);
}
static void on_paint_save(GtkButton *b, PaintCtx *pc) {
    (void)b; if (!pc->surf) return;
    char out[512];
    snprintf(out, sizeof(out), "%s/Pictures/paint_%ld.png", novaos_storage_dir(), (long)time(NULL));
    cairo_surface_write_to_png(pc->surf, out);
    GtkWidget *dlg = gtk_message_dialog_new(NULL, GTK_DIALOG_MODAL, GTK_MESSAGE_INFO, GTK_BUTTONS_OK, "Saved PNG to %s", out);
    gtk_dialog_run(GTK_DIALOG(dlg)); gtk_widget_destroy(dlg);
}

static void build_app_paintstudio(GtkWidget *body, const NovaState *st) {
    (void)st;
    PaintCtx *pc = g_new0(PaintCtx, 1);
    pc->r = 0.08; pc->g = 0.40; pc->b = 0.85; pc->size = 5.0;

    GtkWidget *tb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_start(tb, 10); gtk_widget_set_margin_end(tb, 10); gtk_widget_set_margin_top(tb, 8);
    GdkRGBA initc = {pc->r, pc->g, pc->b, 1.0};
    pc->col_btn = gtk_color_button_new_with_rgba(&initc);
    GtkWidget *ers = gtk_toggle_button_new_with_label("Eraser");
    GtkWidget *sz = gtk_spin_button_new_with_range(1, 40, 1); gtk_spin_button_set_value(GTK_SPIN_BUTTON(sz), 5);
    GtkWidget *clr = gtk_button_new_with_label("Clear");
    GtkWidget *sav = gtk_button_new_with_label("Save PNG");
    gtk_style_context_add_class(gtk_widget_get_style_context(sav), "primary");

    g_signal_connect(pc->col_btn, "color-set", G_CALLBACK(on_paint_col), pc);
    g_signal_connect(ers, "toggled", G_CALLBACK(on_paint_eraser), pc);
    g_signal_connect(sz, "value-changed", G_CALLBACK(on_paint_sz), pc);
    g_signal_connect(clr, "clicked", G_CALLBACK(on_paint_clear), pc);
    g_signal_connect(sav, "clicked", G_CALLBACK(on_paint_save), pc);

    gtk_box_pack_start(GTK_BOX(tb), gtk_label_new("Color:"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tb), pc->col_btn, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tb), gtk_label_new("Size:"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tb), sz, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tb), ers, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tb), clr, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(tb), sav, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(body), tb, FALSE, FALSE, 4);

    pc->area = gtk_drawing_area_new();
    gtk_widget_add_events(pc->area, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK);
    g_signal_connect(pc->area, "draw", G_CALLBACK(on_paint_draw), pc);
    g_signal_connect(pc->area, "button-press-event", G_CALLBACK(on_paint_press), pc);
    g_signal_connect(pc->area, "motion-notify-event", G_CALLBACK(on_paint_motion), pc);
    g_signal_connect(pc->area, "button-release-event", G_CALLBACK(on_paint_rel), pc);
    gtk_box_pack_start(GTK_BOX(body), pc->area, TRUE, TRUE, 0);
}

/* ==================== SNAKE GAME ==================== */
typedef struct {
    GtkWidget *area, *score_lbl;
    int sx[256], sy[256], len, dx, dy, fx, fy, score;
    gboolean over;
} SnakeCtx;

static void snake_reset(SnakeCtx *s) {
    s->len = 4; s->dx = 1; s->dy = 0; s->score = 0; s->over = FALSE;
    for (int i = 0; i < 4; i++) { s->sx[i] = 10 - i; s->sy[i] = 10; }
    s->fx = 15; s->fy = 10;
    gtk_label_set_text(GTK_LABEL(s->score_lbl), "Score: 0  (Arrow keys / WASD)");
}

static gboolean on_snake_draw(GtkWidget *w, cairo_t *cr, SnakeCtx *s) {
    int W = gtk_widget_get_allocated_width(w), H = gtk_widget_get_allocated_height(w);
    cairo_set_source_rgb(cr, 0.06, 0.09, 0.14);
    cairo_rectangle(cr, 0, 0, W, H); cairo_fill(cr);
    double cw = W / 20.0, ch = H / 20.0;
    cairo_set_source_rgb(cr, 0.93, 0.25, 0.25);
    cairo_rectangle(cr, s->fx * cw + 2, s->fy * ch + 2, cw - 4, ch - 4); cairo_fill(cr);
    for (int i = 0; i < s->len; i++) {
        cairo_set_source_rgb(cr, i == 0 ? 0.36 : 0.18, i == 0 ? 0.85 : 0.72, i == 0 ? 0.45 : 0.35);
        cairo_rectangle(cr, s->sx[i] * cw + 1, s->sy[i] * ch + 1, cw - 2, ch - 2); cairo_fill(cr);
    }
    return FALSE;
}

static gboolean on_snake_tick(gpointer ud) {
    SnakeCtx *s = ud;
    if (!GTK_IS_WIDGET(s->area)) return FALSE;
    if (s->over) return TRUE;
    int nx = (s->sx[0] + s->dx + 20) % 20, ny = (s->sy[0] + s->dy + 20) % 20;
    for (int i = 0; i < s->len; i++) {
        if (s->sx[i] == nx && s->sy[i] == ny) {
            s->over = TRUE;
            char buf[64]; snprintf(buf, sizeof(buf), "Game Over! Score: %d — Press R to restart", s->score);
            gtk_label_set_text(GTK_LABEL(s->score_lbl), buf);
            return TRUE;
        }
    }
    for (int i = s->len; i > 0; i--) { s->sx[i] = s->sx[i - 1]; s->sy[i] = s->sy[i - 1]; }
    s->sx[0] = nx; s->sy[0] = ny;
    if (nx == s->fx && ny == s->fy) {
        if (s->len < 250) s->len++;
        s->score += 10;
        s->fx = rand() % 20; s->fy = rand() % 20;
        char buf[64]; snprintf(buf, sizeof(buf), "Score: %d", s->score);
        gtk_label_set_text(GTK_LABEL(s->score_lbl), buf);
    }
    gtk_widget_queue_draw(s->area);
    return TRUE;
}

static gboolean on_snake_key(GtkWidget *w, GdkEventKey *ev, SnakeCtx *s) {
    (void)w;
    guint k = ev->keyval;
    if ((k == GDK_KEY_Up || k == GDK_KEY_w) && s->dy != 1) { s->dx = 0; s->dy = -1; }
    else if ((k == GDK_KEY_Down || k == GDK_KEY_s) && s->dy != -1) { s->dx = 0; s->dy = 1; }
    else if ((k == GDK_KEY_Left || k == GDK_KEY_a) && s->dx != 1) { s->dx = -1; s->dy = 0; }
    else if ((k == GDK_KEY_Right || k == GDK_KEY_d) && s->dx != -1) { s->dx = 1; s->dy = 0; }
    else if (k == GDK_KEY_r || k == GDK_KEY_R) { snake_reset(s); }
    return FALSE;
}

static void build_app_snake(GtkWidget *body, const NovaState *st) {
    (void)st;
    SnakeCtx *s = g_new0(SnakeCtx, 1);
    s->score_lbl = gtk_label_new("");
    gtk_widget_set_margin_top(s->score_lbl, 6);
    gtk_box_pack_start(GTK_BOX(body), s->score_lbl, FALSE, FALSE, 4);
    s->area = gtk_drawing_area_new();
    gtk_widget_set_can_focus(s->area, TRUE);
    gtk_box_pack_start(GTK_BOX(body), s->area, TRUE, TRUE, 0);
    snake_reset(s);
    g_signal_connect(s->area, "draw", G_CALLBACK(on_snake_draw), s);
    g_signal_connect(gtk_widget_get_toplevel(body), "key-press-event", G_CALLBACK(on_snake_key), s);
    g_timeout_add(130, on_snake_tick, s);
}

/* ==================== TIC-TAC-TOE ==================== */
typedef struct {
    GtkWidget *btns[9], *status;
    int board[9]; /* 0 empty, 1 X, 2 O */
    int turn;
    gboolean over;
} TttCtx;

static int ttt_check(const int b[9]) {
    const int wins[8][3] = {{0,1,2},{3,4,5},{6,7,8},{0,3,6},{1,4,7},{2,5,8},{0,4,8},{2,4,6}};
    for (int i = 0; i < 8; i++)
        if (b[wins[i][0]] && b[wins[i][0]] == b[wins[i][1]] && b[wins[i][1]] == b[wins[i][2]])
            return b[wins[i][0]];
    for (int i = 0; i < 9; i++) if (!b[i]) return 0;
    return 3; /* draw */
}

static void on_ttt_cell(GtkButton *b, gpointer ud) {
    TttCtx *cx = g_object_get_data(G_OBJECT(b), "cx");
    int idx = GPOINTER_TO_INT(ud);
    if (cx->over || cx->board[idx]) return;
    cx->board[idx] = cx->turn;
    gtk_button_set_label(b, cx->turn == 1 ? "X" : "O");
    int r = ttt_check(cx->board);
    if (r == 1 || r == 2) {
        cx->over = TRUE;
        gtk_label_set_text(GTK_LABEL(cx->status), r == 1 ? "Player X Wins!" : "Player O Wins!");
    } else if (r == 3) {
        cx->over = TRUE; gtk_label_set_text(GTK_LABEL(cx->status), "Draw!");
    } else {
        cx->turn = 3 - cx->turn;
        gtk_label_set_text(GTK_LABEL(cx->status), cx->turn == 1 ? "Turn: X" : "Turn: O");
    }
}

static void on_ttt_reset(GtkButton *b, TttCtx *cx) {
    (void)b; memset(cx->board, 0, sizeof(cx->board)); cx->turn = 1; cx->over = FALSE;
    for (int i = 0; i < 9; i++) gtk_button_set_label(GTK_BUTTON(cx->btns[i]), "");
    gtk_label_set_text(GTK_LABEL(cx->status), "Turn: X");
}

static void build_app_tictactoe(GtkWidget *body, const NovaState *st) {
    (void)st;
    TttCtx *cx = g_new0(TttCtx, 1); cx->turn = 1;
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_start(box, 20); gtk_widget_set_margin_end(box, 20); gtk_widget_set_margin_top(box, 14); gtk_widget_set_margin_bottom(box, 14);
    cx->status = gtk_label_new("Turn: X");
    gtk_box_pack_start(GTK_BOX(box), cx->status, FALSE, FALSE, 4);
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 8); gtk_grid_set_column_spacing(GTK_GRID(grid), 8);
    gtk_grid_set_row_homogeneous(GTK_GRID(grid), TRUE); gtk_grid_set_column_homogeneous(GTK_GRID(grid), TRUE);
    for (int i = 0; i < 9; i++) {
        cx->btns[i] = gtk_button_new_with_label("");
        g_object_set_data(G_OBJECT(cx->btns[i]), "cx", cx);
        g_signal_connect(cx->btns[i], "clicked", G_CALLBACK(on_ttt_cell), GINT_TO_POINTER(i));
        gtk_grid_attach(GTK_GRID(grid), cx->btns[i], i % 3, i / 3, 1, 1);
    }
    gtk_box_pack_start(GTK_BOX(box), grid, TRUE, TRUE, 0);
    GtkWidget *rst = gtk_button_new_with_label("New Match");
    g_signal_connect(rst, "clicked", G_CALLBACK(on_ttt_reset), cx);
    gtk_box_pack_start(GTK_BOX(box), rst, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(body), box, TRUE, TRUE, 0);
}

/* ==================== MEMORY MATCH ==================== */
typedef struct {
    GtkWidget *btns[16], *status;
    int vals[16]; bool open[16], matched[16];
    int first, second, moves, pairs;
} MemCtx;

static gboolean mem_flip_back(gpointer ud) {
    MemCtx *m = ud;
    if (m->first >= 0 && m->second >= 0) {
        m->open[m->first] = m->open[m->second] = false;
        gtk_button_set_label(GTK_BUTTON(m->btns[m->first]), "?");
        gtk_button_set_label(GTK_BUTTON(m->btns[m->second]), "?");
        m->first = m->second = -1;
    }
    return FALSE;
}

static void mem_init(MemCtx *m) {
    int deck[16];
    for (int i = 0; i < 8; i++) { deck[2 * i] = i; deck[2 * i + 1] = i; }
    for (int i = 15; i > 0; i--) { int j = rand() % (i + 1); int t = deck[i]; deck[i] = deck[j]; deck[j] = t; }
    for (int i = 0; i < 16; i++) {
        m->vals[i] = deck[i]; m->open[i] = false; m->matched[i] = false;
        if (m->btns[i]) gtk_button_set_label(GTK_BUTTON(m->btns[i]), "?");
    }
    m->first = m->second = -1; m->moves = 0; m->pairs = 0;
    if (m->status) gtk_label_set_text(GTK_LABEL(m->status), "Moves: 0 | Pairs: 0/8");
}

static void on_mem_click(GtkButton *b, gpointer ud) {
    const char *icons[8] = {"★", "◆", "●", "▲", "♠", "♣", "♥", "☀"};
    MemCtx *m = g_object_get_data(G_OBJECT(b), "mc");
    int idx = GPOINTER_TO_INT(ud);
    if (m->second >= 0 || m->open[idx] || m->matched[idx]) return;
    m->open[idx] = true;
    gtk_button_set_label(b, icons[m->vals[idx]]);
    if (m->first < 0) { m->first = idx; return; }
    m->second = idx; m->moves++;
    if (m->vals[m->first] == m->vals[m->second]) {
        m->matched[m->first] = m->matched[m->second] = true;
        m->pairs++; m->first = m->second = -1;
    } else {
        g_timeout_add(650, mem_flip_back, m);
    }
    char buf[64];
    if (m->pairs == 8) snprintf(buf, sizeof(buf), "You Win in %d moves!", m->moves);
    else snprintf(buf, sizeof(buf), "Moves: %d | Pairs: %d/8", m->moves, m->pairs);
    gtk_label_set_text(GTK_LABEL(m->status), buf);
}

static void on_mem_reset(GtkButton *b, MemCtx *m) { (void)b; mem_init(m); }

static void build_app_memory(GtkWidget *body, const NovaState *st) {
    (void)st; srand((unsigned)time(NULL));
    MemCtx *m = g_new0(MemCtx, 1);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_start(box, 18); gtk_widget_set_margin_end(box, 18); gtk_widget_set_margin_top(box, 14); gtk_widget_set_margin_bottom(box, 14);
    m->status = gtk_label_new("");
    gtk_box_pack_start(GTK_BOX(box), m->status, FALSE, FALSE, 0);
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 8); gtk_grid_set_column_spacing(GTK_GRID(grid), 8);
    gtk_grid_set_row_homogeneous(GTK_GRID(grid), TRUE); gtk_grid_set_column_homogeneous(GTK_GRID(grid), TRUE);
    for (int i = 0; i < 16; i++) {
        m->btns[i] = gtk_button_new_with_label("?");
        g_object_set_data(G_OBJECT(m->btns[i]), "mc", m);
        g_signal_connect(m->btns[i], "clicked", G_CALLBACK(on_mem_click), GINT_TO_POINTER(i));
        gtk_grid_attach(GTK_GRID(grid), m->btns[i], i % 4, i / 4, 1, 1);
    }
    mem_init(m);
    gtk_box_pack_start(GTK_BOX(box), grid, TRUE, TRUE, 0);
    GtkWidget *rst = gtk_button_new_with_label("Shuffle New Game");
    g_signal_connect(rst, "clicked", G_CALLBACK(on_mem_reset), m);
    gtk_box_pack_start(GTK_BOX(box), rst, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(body), box, TRUE, TRUE, 0);
}

/* ==================== MINESWEEPER & 2048 ==================== */
typedef struct {
    GtkWidget *btns[64], *status;
    bool mine[64], rev[64], flag[64];
    int adj[64]; bool over;
} MinesCtx;

static void mines_init(MinesCtx *mc) {
    memset(mc->mine, 0, sizeof(mc->mine)); memset(mc->rev, 0, sizeof(mc->rev));
    memset(mc->flag, 0, sizeof(mc->flag)); mc->over = false;
    int placed = 0;
    while (placed < 10) { int idx = rand() % 64; if (!mc->mine[idx]) { mc->mine[idx] = true; placed++; } }
    for (int r = 0; r < 8; r++) for (int c = 0; c < 8; c++) {
        int cnt = 0;
        for (int dr = -1; dr <= 1; dr++) for (int dc = -1; dc <= 1; dc++) {
            int nr = r + dr, nc = c + dc;
            if (nr >= 0 && nr < 8 && nc >= 0 && nc < 8 && mc->mine[nr * 8 + nc]) cnt++;
        }
        mc->adj[r * 8 + c] = cnt;
        if (mc->btns[r * 8 + c]) gtk_button_set_label(GTK_BUTTON(mc->btns[r * 8 + c]), "");
    }
    if (mc->status) gtk_label_set_text(GTK_LABEL(mc->status), "Left click reveal | Right click flag (10 mines)");
}

static void mines_reveal(MinesCtx *mc, int idx) {
    if (mc->rev[idx] || mc->flag[idx]) return;
    mc->rev[idx] = true;
    if (mc->mine[idx]) { gtk_button_set_label(GTK_BUTTON(mc->btns[idx]), "*"); mc->over = true; gtk_label_set_text(GTK_LABEL(mc->status), "Boom! Game Over."); return; }
    char t[8] = ".";
    if (mc->adj[idx] > 0) snprintf(t, sizeof(t), "%d", mc->adj[idx]);
    gtk_button_set_label(GTK_BUTTON(mc->btns[idx]), t);
    if (mc->adj[idx] == 0) {
        int r = idx / 8, c = idx % 8;
        for (int dr = -1; dr <= 1; dr++) for (int dc = -1; dc <= 1; dc++) {
            int nr = r + dr, nc = c + dc;
            if (nr >= 0 && nr < 8 && nc >= 0 && nc < 8) mines_reveal(mc, nr * 8 + nc);
        }
    }
}

static gboolean on_mines_press(GtkWidget *b, GdkEventButton *ev, gpointer ud) {
    MinesCtx *mc = g_object_get_data(G_OBJECT(b), "mc");
    int idx = GPOINTER_TO_INT(ud);
    if (mc->over) return TRUE;
    if (ev->button == 3 && !mc->rev[idx]) {
        mc->flag[idx] = !mc->flag[idx];
        gtk_button_set_label(GTK_BUTTON(b), mc->flag[idx] ? "⚑" : "");
    } else if (ev->button == 1) {
        mines_reveal(mc, idx);
    }
    return TRUE;
}
static void on_mines_rst(GtkButton *b, MinesCtx *mc) { (void)b; mines_init(mc); }

static void build_app_mines(GtkWidget *body, const NovaState *st) {
    (void)st; srand((unsigned)time(NULL));
    MinesCtx *mc = g_new0(MinesCtx, 1);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_start(box, 16); gtk_widget_set_margin_end(box, 16); gtk_widget_set_margin_top(box, 12); gtk_widget_set_margin_bottom(box, 12);
    mc->status = gtk_label_new("");
    gtk_box_pack_start(GTK_BOX(box), mc->status, FALSE, FALSE, 0);
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 3); gtk_grid_set_column_spacing(GTK_GRID(grid), 3);
    gtk_grid_set_row_homogeneous(GTK_GRID(grid), TRUE); gtk_grid_set_column_homogeneous(GTK_GRID(grid), TRUE);
    for (int i = 0; i < 64; i++) {
        mc->btns[i] = gtk_button_new_with_label("");
        g_object_set_data(G_OBJECT(mc->btns[i]), "mc", mc);
        g_signal_connect(mc->btns[i], "button-press-event", G_CALLBACK(on_mines_press), GINT_TO_POINTER(i));
        gtk_grid_attach(GTK_GRID(grid), mc->btns[i], i % 8, i / 8, 1, 1);
    }
    mines_init(mc);
    gtk_box_pack_start(GTK_BOX(box), grid, TRUE, TRUE, 0);
    GtkWidget *rst = gtk_button_new_with_label("New Board");
    g_signal_connect(rst, "clicked", G_CALLBACK(on_mines_rst), mc);
    gtk_box_pack_start(GTK_BOX(box), rst, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(body), box, TRUE, TRUE, 0);
}

typedef struct {
    GtkWidget *lbls[16], *status;
    int b[16], score;
} G2048Ctx;

static void g2048_spawn(G2048Ctx *g) {
    int empties[16], n = 0;
    for (int i = 0; i < 16; i++) if (!g->b[i]) empties[n++] = i;
    if (n > 0) g->b[empties[rand() % n]] = (rand() % 10 == 0) ? 4 : 2;
}
static void g2048_render(G2048Ctx *g) {
    char sb[64]; snprintf(sb, sizeof(sb), "Score: %d (Use Arrow Keys)", g->score);
    gtk_label_set_text(GTK_LABEL(g->status), sb);
    for (int i = 0; i < 16; i++) {
        char tb[16]; if (g->b[i]) snprintf(tb, sizeof(tb), "%d", g->b[i]); else strcpy(tb, "");
        gtk_label_set_text(GTK_LABEL(g->lbls[i]), tb);
    }
}
static bool g2048_slide_line(int line[4], int *score) {
    int out[4] = {0}, p = 0; bool chg = false;
    int nz[4] = {0}, n = 0;
    for (int i = 0; i < 4; i++) if (line[i]) nz[n++] = line[i];
    for (int i = 0; i < n; i++) {
        if (i + 1 < n && nz[i] == nz[i + 1]) { out[p++] = nz[i] * 2; *score += nz[i] * 2; i++; }
        else out[p++] = nz[i];
    }
    for (int i = 0; i < 4; i++) { if (line[i] != out[i]) chg = true; line[i] = out[i]; }
    return chg;
}
static gboolean on_g2048_key(GtkWidget *w, GdkEventKey *ev, G2048Ctx *g) {
    (void)w; bool chg = false; int d = -1;
    if (ev->keyval == GDK_KEY_Left) d = 0; else if (ev->keyval == GDK_KEY_Right) d = 1;
    else if (ev->keyval == GDK_KEY_Up) d = 2; else if (ev->keyval == GDK_KEY_Down) d = 3;
    if (d < 0) return FALSE;
    for (int r = 0; r < 4; r++) {
        int line[4];
        for (int c = 0; c < 4; c++) {
            int idx = (d < 2) ? (r * 4 + (d == 0 ? c : 3 - c)) : ((d == 2 ? c : 3 - c) * 4 + r);
            line[c] = g->b[idx];
        }
        if (g2048_slide_line(line, &g->score)) chg = true;
        for (int c = 0; c < 4; c++) {
            int idx = (d < 2) ? (r * 4 + (d == 0 ? c : 3 - c)) : ((d == 2 ? c : 3 - c) * 4 + r);
            g->b[idx] = line[c];
        }
    }
    if (chg) { g2048_spawn(g); g2048_render(g); }
    return TRUE;
}
static void build_app_game2048(GtkWidget *body, const NovaState *st) {
    (void)st; srand((unsigned)time(NULL));
    G2048Ctx *g = g_new0(G2048Ctx, 1);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_start(box, 18); gtk_widget_set_margin_end(box, 18); gtk_widget_set_margin_top(box, 14); gtk_widget_set_margin_bottom(box, 14);
    g->status = gtk_label_new("");
    gtk_box_pack_start(GTK_BOX(box), g->status, FALSE, FALSE, 0);
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 8); gtk_grid_set_column_spacing(GTK_GRID(grid), 8);
    gtk_grid_set_row_homogeneous(GTK_GRID(grid), TRUE); gtk_grid_set_column_homogeneous(GTK_GRID(grid), TRUE);
    for (int i = 0; i < 16; i++) {
        GtkWidget *card = gtk_frame_new(NULL);
        g->lbls[i] = gtk_label_new("");
        gtk_container_add(GTK_CONTAINER(card), g->lbls[i]);
        gtk_grid_attach(GTK_GRID(grid), card, i % 4, i / 4, 1, 1);
    }
    g2048_spawn(g); g2048_spawn(g); g2048_render(g);
    gtk_box_pack_start(GTK_BOX(box), grid, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(body), box, TRUE, TRUE, 0);
    g_signal_connect(gtk_widget_get_toplevel(body), "key-press-event", G_CALLBACK(on_g2048_key), g);
}

/* ==================== COLOR STUDIO, QR LAB, POMODORO, CONVERTER, PIANO, MARKDOWN ==================== */
static void on_color_picked(GtkColorChooser *cc, GtkLabel *out) {
    GdkRGBA c; gtk_color_chooser_get_rgba(cc, &c);
    int r = (int)round(c.red * 255), g = (int)round(c.green * 255), b = (int)round(c.blue * 255);
    char txt[128]; snprintf(txt, sizeof(txt), "HEX: #%02X%02X%02X   |   RGB: rgb(%d, %d, %d)", r, g, b, r, g, b);
    gtk_label_set_text(out, txt);
}
static void build_app_colorstudio(GtkWidget *body, const NovaState *st) {
    (void)st;
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_start(box, 16); gtk_widget_set_margin_end(box, 16); gtk_widget_set_margin_top(box, 12); gtk_widget_set_margin_bottom(box, 14);
    GtkWidget *cc = gtk_color_chooser_widget_new();
    GtkWidget *lbl = gtk_label_new("Pick a color to inspect HEX & RGB values");
    gtk_label_set_selectable(GTK_LABEL(lbl), TRUE);
    g_signal_connect(cc, "color-activated", G_CALLBACK(on_color_picked), lbl);
    g_signal_connect(cc, "notify::rgba", G_CALLBACK(on_color_picked), lbl);
    gtk_box_pack_start(GTK_BOX(box), cc, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(box), lbl, FALSE, FALSE, 4);
    gtk_box_pack_start(GTK_BOX(body), box, TRUE, TRUE, 0);
}

static void on_qr_draw(GtkWidget *w, cairo_t *cr, GtkEntry *entry) {
    const char *txt = gtk_entry_get_text(entry);
    if (!txt) txt = "";
    int W = gtk_widget_get_allocated_width(w), H = gtk_widget_get_allocated_height(w);
    cairo_set_source_rgb(cr, 1, 1, 1); cairo_rectangle(cr, 0, 0, W, H); cairo_fill(cr);
    int sz = (W < H ? W : H) - 40; if (sz < 100) sz = 100;
    double ox = (W - sz) / 2.0, oy = (H - sz) / 2.0, cell = sz / 21.0;
    unsigned int seed = 2166136261u;
    for (const char *p = txt; *p; p++) seed = (seed ^ (unsigned char)*p) * 16777619u;
    cairo_set_source_rgb(cr, 0, 0, 0);
    for (int r = 0; r < 21; r++) for (int c = 0; c < 21; c++) {
        bool finder = ((r < 7 && c < 7) || (r < 7 && c >= 14) || (r >= 14 && c < 7));
        bool on = false;
        if (finder) {
            int fr = (r >= 14) ? r - 14 : r, fc = (c >= 14) ? c - 14 : c;
            on = (fr == 0 || fr == 6 || fc == 0 || fc == 6 || (fr >= 2 && fr <= 4 && fc >= 2 && fc <= 4));
        } else {
            seed = seed * 1103515245u + 12345u;
            on = ((seed >> 16) & 1) != 0;
        }
        if (on) cairo_rectangle(cr, ox + c * cell, oy + r * cell, cell + 0.4, cell + 0.4);
    }
    cairo_fill(cr);
}
static void on_qr_chg(GtkEditable *e, GtkWidget *area) { (void)e; gtk_widget_queue_draw(area); }
static void build_app_qrlab(GtkWidget *body, const NovaState *st) {
    (void)st;
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_start(box, 16); gtk_widget_set_margin_end(box, 16); gtk_widget_set_margin_top(box, 12); gtk_widget_set_margin_bottom(box, 12);
    GtkWidget *ent = gtk_entry_new(); gtk_entry_set_text(GTK_ENTRY(ent), "https://github.com/aidaninvents/Nova-OS");
    GtkWidget *area = gtk_drawing_area_new();
    g_signal_connect(area, "draw", G_CALLBACK(on_qr_draw), ent);
    g_signal_connect(ent, "changed", G_CALLBACK(on_qr_chg), area);
    gtk_box_pack_start(GTK_BOX(box), na_make_title_row("QR Lab", "Instant deterministic 21x21 matrix encoder"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), ent, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), area, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(body), box, TRUE, TRUE, 0);
}

typedef struct { GtkWidget *lbl; int sec; bool run; } PomoCtx;
static gboolean on_pomo_tick(gpointer ud) {
    PomoCtx *p = ud;
    if (!GTK_IS_WIDGET(p->lbl)) return FALSE;
    if (p->run && p->sec > 0) {
        p->sec--;
        char b[64]; snprintf(b, sizeof(b), "<span weight='bold' size='36000'>%02d:%02d</span>", p->sec / 60, p->sec % 60);
        gtk_label_set_markup(GTK_LABEL(p->lbl), b);
        if (p->sec == 0) p->run = false;
    }
    return TRUE;
}
static void on_pomo_go(GtkButton *b, PomoCtx *p) { (void)b; p->run = !p->run; }
static void on_pomo_rst(GtkButton *b, PomoCtx *p) {
    (void)b; p->run = false; p->sec = 25 * 60;
    gtk_label_set_markup(GTK_LABEL(p->lbl), "<span weight='bold' size='36000'>25:00</span>");
}
static void build_app_pomodoro(GtkWidget *body, const NovaState *st) {
    (void)st; PomoCtx *p = g_new0(PomoCtx, 1); p->sec = 25 * 60;
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_set_margin_start(box, 24); gtk_widget_set_margin_end(box, 24); gtk_widget_set_margin_top(box, 24);
    p->lbl = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(p->lbl), "<span weight='bold' size='36000'>25:00</span>");
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *go = gtk_button_new_with_label("Start / Pause");
    GtkWidget *rs = gtk_button_new_with_label("Reset 25:00");
    gtk_style_context_add_class(gtk_widget_get_style_context(go), "primary");
    g_signal_connect(go, "clicked", G_CALLBACK(on_pomo_go), p);
    g_signal_connect(rs, "clicked", G_CALLBACK(on_pomo_rst), p);
    gtk_box_pack_start(GTK_BOX(row), go, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(row), rs, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(box), na_make_title_row("Pomodoro Focus Timer", "25-minute deep work session"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), p->lbl, TRUE, TRUE, 10);
    gtk_box_pack_start(GTK_BOX(box), row, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(body), box, TRUE, TRUE, 0);
    g_timeout_add_seconds(1, on_pomo_tick, p);
}

typedef struct { GtkWidget *val, *mode, *res; } ConvCtx;
static void on_conv_calc(GtkWidget *w, ConvCtx *c) {
    (void)w;
    double x = atof(gtk_entry_get_text(GTK_ENTRY(c->val)));
    int idx = gtk_combo_box_get_active(GTK_COMBO_BOX(c->mode));
    char b[128];
    if (idx == 0) snprintf(b, sizeof(b), "%.4g m  =  %.4g ft  |  %.4g in", x, x * 3.28084, x * 39.3701);
    else if (idx == 1) snprintf(b, sizeof(b), "%.4g kg  =  %.4g lb  |  %.4g oz", x, x * 2.20462, x * 35.274);
    else if (idx == 2) snprintf(b, sizeof(b), "%.4g C  =  %.4g F  |  %.4g K", x, x * 1.8 + 32.0, x + 273.15);
    else snprintf(b, sizeof(b), "%.4g GB  =  %.4g MB  |  %.4g GiB", x, x * 1000.0, x * 0.93132);
    gtk_label_set_text(GTK_LABEL(c->res), b);
}
static void build_app_converter(GtkWidget *body, const NovaState *st) {
    (void)st; ConvCtx *c = g_new0(ConvCtx, 1);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_start(box, 18); gtk_widget_set_margin_end(box, 18); gtk_widget_set_margin_top(box, 16);
    c->mode = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(c->mode), "Length (meters -> ft/in)");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(c->mode), "Mass (kg -> lb/oz)");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(c->mode), "Temperature (C -> F/K)");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(c->mode), "Storage (GB -> MB/GiB)");
    gtk_combo_box_set_active(GTK_COMBO_BOX(c->mode), 0);
    c->val = gtk_entry_new(); gtk_entry_set_text(GTK_ENTRY(c->val), "1");
    c->res = gtk_label_new("");
    g_signal_connect(c->val, "changed", G_CALLBACK(on_conv_calc), c);
    g_signal_connect(c->mode, "changed", G_CALLBACK(on_conv_calc), c);
    on_conv_calc(NULL, c);
    gtk_box_pack_start(GTK_BOX(box), na_make_title_row("Unit Converter", "Real-time metric & imperial conversions"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), c->mode, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), c->val, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), c->res, FALSE, FALSE, 12);
    gtk_box_pack_start(GTK_BOX(body), box, TRUE, TRUE, 0);
}

static void on_piano_key(GtkButton *b, gpointer ud) {
    (void)b;
    double freq = GPOINTER_TO_INT(ud) / 100.0;
    if (fork() == 0) {
        setsid();
        unsigned char buf[4000]; /* ~0.5s at 8kHz unsigned 8-bit mono */
        for (int i = 0; i < 4000; i++) {
            double env = 1.0 - (i / 4000.0);
            buf[i] = (unsigned char)(128 + 90.0 * env * sin(2.0 * 3.14159265 * freq * i / 8000.0));
        }
        FILE *fp = popen("aplay -q -f U8 -r 8000 -t raw - 2>/dev/null", "w");
        if (fp) { fwrite(buf, 1, sizeof(buf), fp); pclose(fp); }
        _exit(0);
    }
}
static void build_app_piano(GtkWidget *body, const NovaState *st) {
    (void)st;
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_start(box, 16); gtk_widget_set_margin_end(box, 16); gtk_widget_set_margin_top(box, 14); gtk_widget_set_margin_bottom(box, 16);
    gtk_box_pack_start(GTK_BOX(box), na_make_title_row("Piano Synth", "8kHz PCM synthesizer via ALSA aplay"), FALSE, FALSE, 0);
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    const char *notes[] = {"C4", "D4", "E4", "F4", "G4", "A4", "B4", "C5"};
    const int freqs[] = {26163, 29366, 32963, 34923, 39200, 44000, 49388, 52325};
    for (int i = 0; i < 8; i++) {
        GtkWidget *btn = gtk_button_new_with_label(notes[i]);
        g_signal_connect(btn, "clicked", G_CALLBACK(on_piano_key), GINT_TO_POINTER(freqs[i]));
        gtk_box_pack_start(GTK_BOX(row), btn, TRUE, TRUE, 0);
    }
    gtk_box_pack_start(GTK_BOX(box), row, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(body), box, TRUE, TRUE, 0);
}

static void on_md_changed(GtkTextBuffer *buf, GtkTextView *prev) {
    GtkTextIter a, b; gtk_text_buffer_get_bounds(buf, &a, &b);
    char *txt = gtk_text_buffer_get_text(buf, &a, &b, FALSE);
    gtk_text_buffer_set_text(gtk_text_view_get_buffer(prev), txt, -1);
    g_free(txt);
}
static void build_app_markdown(GtkWidget *body, const NovaState *st) {
    (void)st;
    GtkWidget *paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    GtkWidget *src = gtk_text_view_new(), *prev = gtk_text_view_new();
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(src), GTK_WRAP_WORD_CHAR);
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(prev), GTK_WRAP_WORD_CHAR);
    gtk_text_view_set_editable(GTK_TEXT_VIEW(prev), FALSE);
    gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(src)), "# Nova OS 2.00 Beta 5\n\nNative GTK3 + Cairo desktop rewrite.", -1);
    g_signal_connect(gtk_text_view_get_buffer(GTK_TEXT_VIEW(src)), "changed", G_CALLBACK(on_md_changed), prev);
    on_md_changed(gtk_text_view_get_buffer(GTK_TEXT_VIEW(src)), GTK_TEXT_VIEW(prev));
    GtkWidget *s1 = gtk_scrolled_window_new(NULL, NULL), *s2 = gtk_scrolled_window_new(NULL, NULL);
    gtk_container_add(GTK_CONTAINER(s1), src); gtk_container_add(GTK_CONTAINER(s2), prev);
    gtk_paned_add1(GTK_PANED(paned), s1); gtk_paned_add2(GTK_PANED(paned), s2);
    gtk_box_pack_start(GTK_BOX(body), paned, TRUE, TRUE, 0);
}

#endif /* NOVAOS_APPS_GAMES_H */
