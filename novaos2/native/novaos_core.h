#ifndef NOVAOS_CORE_H
#define NOVAOS_CORE_H

#include <gtk/gtk.h>
#include <stdbool.h>
#include <stdint.h>
#include "novaos_i18n.h"

#ifdef __cplusplus
extern "C" {
#endif

#define NOVAOS_VERSION_BUILD "27400"
#define NOVAOS_VERSION_NAME  "Nova OS 2.00 Beta 5"
#define NOVAOS_GITHUB_API    "https://api.github.com/repos/aidaninvents/Nova-OS/releases?per_page=25"

typedef struct {
    char build[32];
    char version_label[128];
    char edition[16];           /* "Home" or "Pro" */
    bool activated;
    char activation_key[64];
    bool activation_bypassed;
    bool oobe_done;
    char username[64];
    bool has_pin;
    char pin_hash[128];
    char wallpaper[512];
    bool display_auto;
    char display_mode[64];
    char language[16];
    char boot_spinner[32];      /* "newbootspin.fnt" | "oldbootspin.fnt" */
    char theme[16];             /* "light" | "dark" */
    char system_font[64];
    char timezone[64];
    bool use_24h;
    bool show_seconds;
    char keyboard_layout[32];
    char keyboard_layout_2[32];
    bool beta_enrolled;
    char update_channel[16];    /* "MR" | "SR" */
    char last_update_package[64];
    char installed_apps[48][32];
    int installed_count;
} NovaState;

typedef struct {
    char mode[32];
    int width;
    int height;
    bool preferred;
} NovaDisplayMode;

typedef struct {
    char id[32];
    char label[48];
    char nosp[48];
    bool core;
    bool pro_only;
} NovaAppDef;

/* Paths */
const char *novaos_root_dir(void);
const char *novaos_storage_dir(void);
void novaos_asset_path(char *out, size_t sz, const char *rel);

/* System state (/opt/novaos2/system_state.json) */
void novaos_state_defaults(NovaState *st);
bool novaos_state_load(NovaState *st);
bool novaos_state_save(const NovaState *st);
bool novaos_state_has_app(const NovaState *st, const char *app_id);
void novaos_state_set_edition_apps(NovaState *st, const char *edition);
bool novaos_is_live_iso(void);
void novaos_iso_defaults(char *lang_out, size_t lsz, char *disc_key_out, size_t ksz);

/* Product keys */
bool novaos_validate_product_key(const char *key, const char *disc_key, char *edition_out, size_t esz);
void novaos_hash_pin(const char *pin, char *out, size_t osz);

/* App registry (Home 15 + Pro 10 + Store extras) */
const NovaAppDef *novaos_all_apps(int *count_out);
void novaos_launch_app(const char *app_id, const char *arg);
void novaos_notify_shell_reload(void);

/* Hardware & display */
void novaos_detect_cpu(char *out, size_t sz);
void novaos_detect_ram(char *out, size_t sz);
void novaos_detect_gpu(char *out, size_t sz);
int novaos_get_display_modes(char *out_name, size_t osz, char *cur_mode, size_t csz,
                             char *best_mode, size_t bsz, NovaDisplayMode *modes, int max_modes);
bool novaos_apply_display_mode(const char *mode, bool auto_fit, char *applied_out, size_t asz);

/* Networking & curl helpers */
typedef struct {
    char *data;
    size_t len;
    long http_code;
    char error[256];
} NovaHttpResp;

bool novaos_http_get(const char *url, NovaHttpResp *resp, int timeout_sec);
void novaos_http_free(NovaHttpResp *resp);
typedef void (*NovaProgressCb)(double dlnow, double dltotal, void *userdata);
bool novaos_http_download(const char *url, const char *dest_path, NovaProgressCb cb, void *userdata, char *err_out, size_t esz);

/* UI toolkit (Native GTK3 rounded window + SegoeBoot spinner + theme CSS) */
void novaos_ui_init_theme(const NovaState *st);
void novaos_ui_load_segoe_font(void);
GtkWidget *novaos_create_window(const char *title, int width, int height, const NovaState *st,
                                GtkWidget **body_box_out, GtkWidget **title_lbl_out);
void novaos_apply_rounded_shape(GtkWidget *win, int top_r, int bot_r);
GtkWidget *novaos_create_spinner(const NovaState *st, int font_px);
GdkPixbuf *novaos_load_app_icon(const char *app_id, int size_px);

/* Localization (EN / ES / IT / FR / DE / JA) */
typedef struct {
    const char *lang_title;
    const char *install_now;
    const char *try_live;
    const char *key_title;
    const char *key_sub;
    const char *no_key;
    const char *ed_title;
    const char *disk_title;
    const char *next;
    const char *back;
    const char *installing;
} NovaSetupStrings;

const NovaSetupStrings *novaos_setup_i18n(const char *lang);
const char *novaos_tr(const NovaState *st, const char *key);
const char *novaos_app_name(const NovaState *st, const char *app_id, const char *fallback);
void novaos_apply_keyboard(const char *k1, const char *k2);

#ifdef __cplusplus
}
#endif
#endif /* NOVAOS_CORE_H */
