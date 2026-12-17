#ifndef NOVA_UI_H
#define NOVA_UI_H

#include "nova_types.h"
#include "nova_arch.h"
#include "nova_gfx.h"
#include "nova_state.h"

#define UI_MAX_WINS 16

typedef struct NovaWin NovaWin;
typedef void (*WinRenderFn)(NovaWin *w, int bx, int by, int bw, int bh);
typedef void (*WinEventFn)(NovaWin *w, const NovaEvent *ev, int bx, int by, int bw, int bh);
typedef void (*WinCloseFn)(NovaWin *w);

struct NovaWin {
    int  id;
    bool open;
    bool minimized;
    bool maximized;
    char app_id[32];
    char title[96];
    int  x, y, w, h;
    int  save_x, save_y, save_w, save_h;
    void *user_data;
    WinRenderFn on_render;
    WinEventFn  on_event;
    WinCloseFn  on_close;
    /* Dragging state */
    bool dragging;
    int  drag_ox, drag_oy;
    void *on_drop; /* WinDropFn */
};

typedef struct {
    int rx, ry, rw, rh;
} UiRect;

static inline bool pt_in_rect(int px, int py, int x, int y, int w, int h) {
    return px >= x && px < x + w && py >= y && py < y + h;
}

/* Text input box state */
typedef struct {
    char buf[512];
    int  len;
    bool focused;
    bool password;
    char placeholder[128];
} UiInput;

void ui_input_set(UiInput *in, const char *txt);
void ui_input_handle_key(UiInput *in, const NovaEvent *ev);
void ui_draw_input(const UiInput *in, int x, int y, int w, int h, bool dark);
bool ui_draw_button(int x, int y, int w, int h, const char *label, bool primary, bool dark, int mx, int my);

/* Window Manager & Desktop Shell */
void ui_init(NovaBootInfo *bi);
NovaWin *ui_create_window(const char *app_id, const char *title, int w, int h,
                          void *user_data, WinRenderFn render_fn, WinEventFn ev_fn, WinCloseFn close_fn);
void ui_close_window(NovaWin *w);
void ui_focus_window(NovaWin *w);
NovaWin *ui_find_window(const char *app_id);

#define UI_MAX_NOTIFS 16

typedef struct {
    char     id[48];
    char     title[64];
    char     msg[220];
    char     action[24];        /* "", "update", "wifi", "appstore" */
    char     action_label[32];  /* e.g. "Update Now?" */
    bool     is_eol;
    bool     read;
    uint64_t ts_ms;
} NovaNotif;

typedef struct {
    bool active;
    char name[96];
    char full_path[256];
    int  source_kind; /* 0=FAT32 C:\, 1=VBox Shared Folder S:\, 2=DVD, 3=USB, 4=Floppy */
    uint32_t sf_root;
    int  sx, sy;
} NovaDragFile;

void ui_begin_file_drag(const char *name, const char *full_path, int source_kind, uint32_t sf_root, int mx, int my);
const NovaDragFile *ui_get_drag_file(void);

typedef void (*WinDropFn)(NovaWin *w, const NovaDragFile *df, int mx, int my);

void ui_register_win_drop(NovaWin *w, WinDropFn drop_fn);
void ui_show_toast(const char *title, const char *msg, uint32_t duration_ms);
void ui_push_notification(const char *id, const char *title, const char *msg,
                          const char *action, const char *action_label, bool is_eol, bool popup_toast);
void ui_poll_server_notifications(bool show_toasts);
int  ui_unread_notif_count(void);
void ui_trigger_prtsc(void);
void ui_lock_screen(void);
void ui_launch_app(const char *app_id, const char *arg);
void ui_run_desktop(NovaBootInfo *bi);
void ui_handle_global_event(const NovaEvent *ev);

/* Entry points for Core 4 Apps */
void app_open_files(const char *start_path);
void app_open_wifi(void);
void app_open_settings(const char *tab);
void app_open_appstore(void);

/* Clipboard & UAC Elevation (2.00.2) */
void ui_clipboard_set_text(const char *txt);
const char *ui_clipboard_get_text(void);
void ui_clipboard_set_file(const char *name, const char *full_path, int src_mode, uint32_t sf_root, bool is_dir);
bool ui_clipboard_has_file(void);
bool ui_clipboard_get_file(char *name_out, size_t nsz, char *path_out, size_t psz, int *mode_out, uint32_t *sf_out, bool *dir_out);
bool ui_is_system_path(const char *path);
typedef void (*UiUacFn)(bool allowed, void *ud);
void ui_request_uac(const char *app_name, const char *detail, UiUacFn cb, void *ud);

/* Installer & Setup entry (returns true to continue to desktop, false if rebooted) */
bool run_setup_wizard(NovaBootInfo *bi);
bool run_setup_wizard_from_source(NovaBootInfo *bi, bool in_os_mode);

#endif
