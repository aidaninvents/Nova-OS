#ifndef NOVA_STATE_H
#define NOVA_STATE_H

#include "nova_types.h"
#include "nova_arch.h"

#ifndef NOVA_TARGET_103
#define NOVA_TARGET_103 0
#endif

#ifndef NOVA_BUILD_NUM
#define NOVA_BUILD_NUM 27800
#endif

#ifndef NOVA_BETA_NUM
#define NOVA_BETA_NUM 9
#endif

#ifndef NOVA_MINIMAL_DOT1
#define NOVA_MINIMAL_DOT1 0
#endif

#ifndef NOVA_BUILD_STR
#define NOVA_BUILD_STR ""
#endif

static inline bool is_103_ui(void) { return NOVA_TARGET_103 != 0; }

typedef struct {
    char id[32];
    char label[48];
    char nosp[48];
    bool core;
} NovaAppDef;

typedef struct {
    char     build[16];            /* "27500" or "1.03.5000.1" */
    char     version_label[64];
    char     security_patch[16];   /* "2026-12" */
    char     edition[16];          /* "Home" / "Pro" */
    bool     activated;
    char     activation_key[48];
    bool     oobe_done;
    char     language[16];         /* "en-US", "it-IT", "es-ES", "fr-FR", "de-DE" */
    char     keyboard_layout[16];  /* "us", "it", "es", "fr", "de" */
    char     keyboard_layout_2[16];
    bool     beta_enrolled;
    char     update_channel[8];    /* "MR" / "SR" */
    char     boot_spinner[32];     /* "newbootspin.fnt" / "oldbootspin.fnt" */
    char     theme[16];            /* "light" / "dark" */
    bool     aero;                 /* Nova Aero glossy translucent glass effects */
    uint8_t  aero_mode;            /* 0=Flat Off, 1=Aero Classic, 2=Aero Blur */
    uint8_t  theme_preset;         /* 0=Default, 1=Midnight, 2=Frutiger Aqua, 3=Emerald, 4=Sunset, 5=Violet, 6=Obsidian */
    uint32_t accent_color;         /* ARGB accent override */
    uint8_t  wallpaper_id;         /* 0=Scenic Default, 1=Aurora, 2=Nebula, 3=Aqua, 4=Sunset, 5=Emerald */
    bool     lock_on_boot;         /* Show Lock Screen on boot */
    bool     beta_opt_out;         /* User canceled beta testing -> stay on current OS .1/.2 track */
    bool     stay_current_os;      /* Prefer .1/.2 updates for current build over next Beta */
    bool     auto_check_updates;   /* Automatically check for updates on boot */
    char     last_upd_check[32];   /* Timestamp of last update check */
    uint32_t install_part_lba;     /* Target installed partition LBA */
    int      tz_offset_min;        /* Timezone offset in minutes from CMOS/UTC */
    int      time_manual_min;      /* Manual date/time adjustment in minutes */
    bool     time_24h;             /* true=24h, false=12h AM/PM */
    bool     time_show_sec;        /* show seconds in taskbar clock */
    bool     time_show_date;       /* show MM/DD date in taskbar clock */
    bool     appshop_revived;      /* override App Shop EOL lock via console -revive */
    bool     display_auto;
    int      disp_w, disp_h;
    char     username[32];
    char     pc_name[32];
    bool     has_pin;
    char     pin[16];
    bool     notif_sounds;
    uint8_t  auto_lock_min;        /* 0=Never, 1, 3, 5, 10 minutes idle auto-lock */
    bool     show_desktop_icons;   /* Show desktop shortcuts */
    char     last_update_pkg[48];
    char     wifi_ssid[48];
    bool     wifi_connected;
    char     active_wifi_drv[64];
    char     seen_notifs[256];
    char     installed_apps[48][32];
    int      installed_count;
} NovaState;

extern NovaState g_state;

void state_defaults(NovaState *st, const char *iso_lang);
bool state_load(NovaState *st);
bool state_save(const NovaState *st);
bool state_has_app(const NovaState *st, const char *app_id);
void state_add_app(NovaState *st, const char *app_id);
void state_remove_app(NovaState *st, const char *app_id);

const NovaAppDef *state_all_apps(int *count_out);
const char *state_tr(const NovaState *st, const char *key);
const char *state_app_name(const NovaState *st, const char *id, const char *fallback);
const char *state_preset_name(int preset_id);
uint32_t    state_preset_accent(int preset_id);
bool        state_preset_is_dark(int preset_id);
int  state_validate_key(const char *key); /* 0=invalid, 1=Home, 2=Pro */
int  state_days_to_eol(const char *build, const char *override_eol_date, char *eol_date_out, size_t dsz);
bool state_is_eeol_dead(const NovaState *st);
bool state_build_allows_custom_server(const char *build);
bool state_has_custom_server(char *url_out, size_t usz);
static inline bool is_minimal_dot1(void) {
    return (NOVA_MINIMAL_DOT1 != 0) && (state_days_to_eol(g_state.build, NULL, NULL, 0) <= 0);
}
void state_local_time(const NovaState *st, NovaRtcTime *out);
void state_format_time(const NovaState *st, const NovaRtcTime *t, bool include_date, char *out, size_t sz);
void state_tz_label(int tz_min, char *out, size_t sz);

#endif
