#include "nova_state.h"
#include "nova_fat32.h"
#include "nova_arch.h"

NovaState g_state;

static const char *HOME_KEYS[] = {
    "NOVA2-HQ95M-B2H16-PL0A5-X3D7T", "NOVA2-K4M8N-Q7W2Z-V9C3B-T5R1Y",
    "NOVA2-P8J3L-W5N6X-D2M4F-G7H9Q", "NOVA2-A3S6D-F9G2H-J4K7L-M1P8Z",
    "NOVA2-R7T2Y-U5I8O-P3A6S-D9F4G", "NOVA2-C6V1B-N8M3X-Z4L7K-J2H5P",
    "NOVA2-W9E4R-T1Y6U-I3O8P-A2S7D", "NOVA2-M5N8B-V2C7X-Z9Q4W-E6R3T",
    "NOVA2-H7J4K-L9P2Q-W5E8R-T3Y6U", "NOVA2-F2G5H-J8K1L-M4N7B-V9C6X",
    "NOVA2-X4C9V-B3N7M-Q6W2E-R8T5Y", NULL
};
static const char *PRO_KEYS[] = {
    "NOVA2-ET98E-R4K89-SDR56-856KE", "NOVA2-PR47Q-W8X2M-K5N9B-V3C6Z",
    "NOVA2-ZX71C-V4B8N-M2K6J-H9G3F", "NOVA2-PL29M-K5N8B-V4C7X-Z1Q6W",
    "NOVA2-ER63T-Y8U2I-O5P9A-S4D7F", "NOVA2-GH84J-K2L6P-Q9W3E-R7T5Y",
    "NOVA2-VB52N-M7C9X-Z4L1K-J6H8P", "NOVA2-UI39O-P6A2S-D8F4G-H7J1K",
    "NOVA2-TY86R-E3W9Q-A5S2D-F7G4H", "NOVA2-MN45B-V8C2X-Z7L9K-J3H6P",
    "NOVA2-QW91E-R5T3Y-U7I2O-P8A4S", NULL
};

int state_validate_key(const char *key) {
    if (!key) return 0;
    for (int i = 0; HOME_KEYS[i]; i++) if (strcasecmp(key, HOME_KEYS[i]) == 0) return 1;
    for (int i = 0; PRO_KEYS[i]; i++)  if (strcasecmp(key, PRO_KEYS[i]) == 0)  return 2;
    return 0;
}

static const NovaAppDef g_apps[] = {
    {"files",       "File Explorer",  "", true},
    {"wifi",        "WiFi/Ethernet",  "", true},
    {"settings",    "Settings",       "", true},
    {"appstore",    "App Store",      "", true},
    {"chrome",      "Chrome",         "Chrome.NOSP", false},
    {"terminal",    "Terminal",       "Terminal.NOSP", false},
    {"exetonosp",   "EXE to NOSP",    "EXEtoNOSP.NOSP", false},
    {"calculator",  "Calculator",     "Calculator.NOSP", false},
    {"notepad",     "Notepad",        "Notepad.NOSP", false},
    {"sysmonitor",  "Task Manager",   "SystemMonitor.NOSP", false},
    {"diskutil",    "Disk Manager",   "DiskManager.NOSP", false},
    {"nettools",    "NetTools",       "NetTools.NOSP", false},
    {"clock",       "Clock",          "Clock.NOSP", false},
    {"paintstudio", "Paint Studio",   "PaintStudio.NOSP", false},
    {"imageviewer", "Photos",         "ImageViewer.NOSP", false},
    {"musicplayer", "Music Player",   "MusicPlayer.NOSP", false},
    {"calendar",    "Calendar",       "Calendar.NOSP", false},
    {"snake",       "Snake",          "Snake.NOSP", false},
    {"mines",       "Minesweeper",    "Minesweeper.NOSP", false},
    {"game2048",    "2048",           "Game2048.NOSP", false},
    {"tictactoe",   "Tic-Tac-Toe",    "TicTacToe.NOSP", false},
    {"sticky",      "Sticky Notes",   "StickyNotes.NOSP", false},
    {"converter",   "Converter",      "Converter.NOSP", false},
    {"colorstudio", "Color Studio",   "ColorStudio.NOSP", false},
    {"sudoku",      "Sudoku",         "Sudoku.NOSP", false},
    {"memory",      "Memory Match",   "MemoryMatch.NOSP", false},
    {"pomodoro",    "Focus Timer",    "FocusTimer.NOSP", false},
    {"sysbench",    "NovaBench",      "NovaBench.NOSP", false},
    {"piano",       "Nova Piano",     "NovaPiano.NOSP", false},
    {"mail",        "Nova Mail",      "Mail.NOSP", false},
    {"youtubetv",   "YouTube TV",     "YouTubeTV.NOSP", false},
    {"weather",     "Weather",        "Weather.NOSP", false},
    {"news",        "Nova News",      "News.NOSP", false},
    {"blocks",      "Nova Blocks",    "Blocks.NOSP", false},
    {"pong",        "Nova Pong",      "Pong.NOSP", false},
    {"radio",       "Nova Radio",     "Radio.NOSP", false},
    {"unitsplus",   "Unit Studio",    "UnitsPlus.NOSP", false},
    {"stopwatch",   "Stopwatch",      "Stopwatch.NOSP", false},
    {"docviewer",   "DocViewer",      "DocViewer.NOSP", false},
    {"reversi",     "Nova Reversi",   "Reversi.NOSP", false},
};

const NovaAppDef *state_all_apps(int *count_out) {
    if (count_out) *count_out = (int)(sizeof(g_apps) / sizeof(g_apps[0]));
    return g_apps;
}

void state_defaults(NovaState *st, const char *iso_lang) {
    memset(st, 0, sizeof(*st));
#if NOVA_MINIMAL_DOT1
    snprintf(st->build, sizeof(st->build), "%s", NOVA_BUILD_STR[0] ? NOVA_BUILD_STR : "1.00.0000.1");
    if (strstr(st->build, ".2") != NULL) {
        snprintf(st->version_label, sizeof(st->version_label), "NovaOS %s (Pre-EOL .2 Bugfix / Security)", st->build);
        snprintf(st->security_patch, sizeof(st->security_patch), "2026-12-EOL-P5");
    } else {
        snprintf(st->version_label, sizeof(st->version_label), "NovaOS %s (Final EOL Security Update)", st->build);
        snprintf(st->security_patch, sizeof(st->security_patch), "2026-12-EOL");
    }
    snprintf(st->boot_spinner, sizeof(st->boot_spinner), "oldbootspin.fnt");
#elif NOVA_TARGET_103
    const char *b103 = NOVA_BUILD_STR[0] ? NOVA_BUILD_STR : "1.03.5000.2";
    snprintf(st->build, sizeof(st->build), "%s", b103);
    snprintf(st->version_label, sizeof(st->version_label), "NovaOS %s", b103);
    snprintf(st->boot_spinner, sizeof(st->boot_spinner), "oldbootspin.fnt");
    snprintf(st->security_patch, sizeof(st->security_patch), "2026-12-P5");
#else
    if (NOVA_BUILD_STR[0]) {
        snprintf(st->build, sizeof(st->build), "%s", NOVA_BUILD_STR);
        if (NOVA_BETA_NUM >= 9) {
            snprintf(st->version_label, sizeof(st->version_label), "Nova OS 2.00 Final Beta (Build %s)", NOVA_BUILD_STR);
        } else {
            snprintf(st->version_label, sizeof(st->version_label), "Nova OS 2.00 Beta %d (Build %s)", NOVA_BETA_NUM, NOVA_BUILD_STR);
        }
    } else {
        snprintf(st->build, sizeof(st->build), "%d", NOVA_BUILD_NUM);
        if (NOVA_BETA_NUM >= 9) {
            snprintf(st->version_label, sizeof(st->version_label), "Nova OS 2.00 Final Beta (Build %d)", NOVA_BUILD_NUM);
        } else {
            snprintf(st->version_label, sizeof(st->version_label), "Nova OS 2.00 Beta %d (Build %d)", NOVA_BETA_NUM, NOVA_BUILD_NUM);
        }
    }
    snprintf(st->boot_spinner, sizeof(st->boot_spinner), "newbootspin.fnt");
    snprintf(st->security_patch, sizeof(st->security_patch), "2026-12-P10");
#endif
    st->last_update_pkg[0] = '\0';
    snprintf(st->edition, sizeof(st->edition), "Home");
    const char *lang = (iso_lang && *iso_lang) ? iso_lang : "en-US";
    snprintf(st->language, sizeof(st->language), "%s", lang);
    if (strncmp(lang, "it", 2) == 0) snprintf(st->keyboard_layout, 16, "it");
    else if (strncmp(lang, "es", 2) == 0) snprintf(st->keyboard_layout, 16, "es");
    else if (strncmp(lang, "fr", 2) == 0) snprintf(st->keyboard_layout, 16, "fr");
    else if (strncmp(lang, "de", 2) == 0) snprintf(st->keyboard_layout, 16, "de");
    else snprintf(st->keyboard_layout, 16, "us");
    snprintf(st->update_channel, sizeof(st->update_channel), "MR");
    snprintf(st->theme, sizeof(st->theme), "light");
    st->aero_mode = is_103_ui() ? 0 : 2; /* Default Aero Blur on 27600, Classic on 1.03 */
    st->aero = (st->aero_mode > 0);
    st->theme_preset = 0;
    st->accent_color = 0xFF0078D4U;
    st->wallpaper_id = 0;
    st->lock_on_boot = (!is_103_ui());
    st->beta_opt_out = false;
    st->stay_current_os = false;
    st->auto_check_updates = true;
    st->last_upd_check[0] = '\0';
    st->install_part_lba = 2048;
    st->tz_offset_min = 0;
    st->time_manual_min = 0;
    st->time_24h = true;
    st->time_show_sec = true;
    st->time_show_date = true;
    st->appshop_revived = false;
    st->display_auto = true;
    snprintf(st->username, sizeof(st->username), "User");
    snprintf(st->pc_name, sizeof(st->pc_name), "NOVA-PC");
    st->notif_sounds = true;
    st->auto_lock_min = 0;
    st->show_desktop_icons = true;
    /* Core + preinstalled native apps */
    snprintf(st->installed_apps[0], 32, "files");
    snprintf(st->installed_apps[1], 32, "wifi");
    snprintf(st->installed_apps[2], 32, "settings");
#if NOVA_MINIMAL_DOT1
    snprintf(st->installed_apps[3], 32, "terminal");
    st->installed_count = 4;
#else
    snprintf(st->installed_apps[3], 32, "appstore");
    snprintf(st->installed_apps[4], 32, "chrome");
    snprintf(st->installed_apps[5], 32, "terminal");
    snprintf(st->installed_apps[6], 32, "notepad");
    snprintf(st->installed_apps[7], 32, "calculator");
    snprintf(st->installed_apps[8], 32, "paintstudio");
    snprintf(st->installed_apps[9], 32, "mines");
    snprintf(st->installed_apps[10], 32, "sticky");
    snprintf(st->installed_apps[11], 32, "musicplayer");
    snprintf(st->installed_apps[12], 32, "sudoku");
    snprintf(st->installed_apps[13], 32, "memory");
    snprintf(st->installed_apps[14], 32, "pomodoro");
    snprintf(st->installed_apps[15], 32, "sysbench");
    snprintf(st->installed_apps[16], 32, "piano");
    snprintf(st->installed_apps[17], 32, "mail");
    snprintf(st->installed_apps[18], 32, "youtubetv");
    snprintf(st->installed_apps[19], 32, "weather");
    snprintf(st->installed_apps[20], 32, "news");
    snprintf(st->installed_apps[21], 32, "blocks");
    snprintf(st->installed_apps[22], 32, "pong");
    snprintf(st->installed_apps[23], 32, "radio");
    snprintf(st->installed_apps[24], 32, "unitsplus");
    snprintf(st->installed_apps[25], 32, "stopwatch");
    snprintf(st->installed_apps[26], 32, "docviewer");
    snprintf(st->installed_apps[27], 32, "reversi");
    st->installed_count = 28;
#endif
}

bool state_has_app(const NovaState *st, const char *app_id) {
    for (int i = 0; i < st->installed_count; i++) {
        if (strcmp(st->installed_apps[i], app_id) == 0) return true;
    }
    return false;
}

void state_add_app(NovaState *st, const char *app_id) {
    if (!app_id || state_has_app(st, app_id) || st->installed_count >= 48) return;
    snprintf(st->installed_apps[st->installed_count++], 32, "%s", app_id);
}

void state_remove_app(NovaState *st, const char *app_id) {
    for (int i = 0; i < st->installed_count; i++) {
        if (strcmp(st->installed_apps[i], app_id) == 0) {
            for (int j = i; j < st->installed_count - 1; j++) {
                snprintf(st->installed_apps[j], 32, "%s", st->installed_apps[j + 1]);
            }
            st->installed_count--;
            return;
        }
    }
}

bool state_save(const NovaState *st) {
    if (!fat32_is_mounted()) return false;
    vfs_mkdir_p("C:\\SYSTEM");
    char *buf = malloc(4096);
    if (!buf) return false;
    int pos = snprintf(buf, 4096,
        "build=%s\nsec_patch=%s\nedition=%s\nactivated=%d\nkey=%s\noobe=%d\n"
        "lang=%s\nkb1=%s\nkb2=%s\nbeta=%d\nchan=%s\n"
        "spin=%s\ntheme=%s\naero=%d\naero_mode=%u\npreset=%u\naccent=%u\nwp_id=%u\nlock_boot=%d\n"
        "beta_opt_out=%d\nstay_cur=%d\nauto_upd=%d\nlast_chk=%s\npart_lba=%u\ntz_min=%d\ntime_adj=%d\nt24=%d\ntsec=%d\ntdate=%d\n"
        "shop_rev=%d\nauto=%d\ndw=%d\ndh=%d\nuser=%s\npc_name=%s\npin=%s\nnsound=%d\nalock=%u\ndicons=%d\nlast_upd=%s\n"
        "wifi_ssid=%s\nwifi_conn=%d\nwifi_drv=%s\nseen_notifs=%s\napps=",
        st->build, st->security_patch, st->edition, st->activated ? 1 : 0, st->activation_key, st->oobe_done ? 1 : 0,
        st->language, st->keyboard_layout, st->keyboard_layout_2, st->beta_enrolled ? 1 : 0, st->update_channel,
        st->boot_spinner, st->theme, st->aero ? 1 : 0, (unsigned)st->aero_mode, (unsigned)st->theme_preset,
        (unsigned)st->accent_color, (unsigned)st->wallpaper_id, st->lock_on_boot ? 1 : 0,
        st->beta_opt_out ? 1 : 0, st->stay_current_os ? 1 : 0, st->auto_check_updates ? 1 : 0, st->last_upd_check, (unsigned)st->install_part_lba,
        st->tz_offset_min, st->time_manual_min, st->time_24h ? 1 : 0, st->time_show_sec ? 1 : 0, st->time_show_date ? 1 : 0,
        st->appshop_revived ? 1 : 0,
        st->display_auto ? 1 : 0, st->disp_w, st->disp_h,
        st->username, st->pc_name[0] ? st->pc_name : "NOVA-PC", st->has_pin ? st->pin : "",
        st->notif_sounds ? 1 : 0, (unsigned)st->auto_lock_min, st->show_desktop_icons ? 1 : 0, st->last_update_pkg,
        st->wifi_ssid, st->wifi_connected ? 1 : 0, st->active_wifi_drv, st->seen_notifs);
    for (int i = 0; i < st->installed_count; i++) {
        pos += snprintf(buf + pos, (size_t)(4096 - pos), "%s%s", i ? "," : "", st->installed_apps[i]);
    }
    pos += snprintf(buf + pos, (size_t)(4096 - pos), "\n");
    bool ok = vfs_write_file("C:\\SYSTEM\\STATE.INI", buf, (size_t)pos);
    free(buf);
    return ok;
}

static uint32_t strtoul_simple(const char *s);

bool state_load(NovaState *st) {
    uint8_t *raw = NULL; size_t sz = 0;
    if (!vfs_read_file("C:\\SYSTEM\\STATE.INI", &raw, &sz)) return false;
    state_defaults(st, "en-US");
    bool saw_aero_mode = false;
    char *s = (char *)raw;
    while (*s) {
        char *eol = strchr(s, '\n');
        if (eol) *eol = '\0';
        char *eq = strchr(s, '=');
        if (eq) {
            *eq = '\0';
            const char *k = s, *v = eq + 1;
            if (strcmp(k, "sec_patch") == 0) snprintf(st->security_patch, 16, "%s", v);
            else if (strcmp(k, "edition") == 0) snprintf(st->edition, 16, "%s", v);
            else if (strcmp(k, "activated") == 0) st->activated = (atoi(v) != 0);
            else if (strcmp(k, "key") == 0) snprintf(st->activation_key, 48, "%s", v);
            else if (strcmp(k, "oobe") == 0) st->oobe_done = (atoi(v) != 0);
            else if (strcmp(k, "lang") == 0) snprintf(st->language, 16, "%s", v);
            else if (strcmp(k, "kb1") == 0) snprintf(st->keyboard_layout, 16, "%s", v);
            else if (strcmp(k, "kb2") == 0) snprintf(st->keyboard_layout_2, 16, "%s", v);
            else if (strcmp(k, "beta") == 0) st->beta_enrolled = (atoi(v) != 0);
            else if (strcmp(k, "chan") == 0) snprintf(st->update_channel, 8, "%s", v);
            else if (strcmp(k, "spin") == 0) {
#if NOVA_TARGET_103
                snprintf(st->boot_spinner, 32, "oldbootspin.fnt");
#else
                snprintf(st->boot_spinner, 32, "%s", v);
#endif
            }
            else if (strcmp(k, "theme") == 0) snprintf(st->theme, 16, "%s", v);
            else if (strcmp(k, "aero") == 0) {
                st->aero = (atoi(v) != 0);
                if (!saw_aero_mode && is_103_ui()) {
                    st->aero_mode = st->aero ? 1 : 0;
                } else if (st->aero && st->aero_mode == 0) {
                    st->aero_mode = 1;
                }
            }
            else if (strcmp(k, "aero_mode") == 0) {
                saw_aero_mode = true;
                int m = atoi(v);
                st->aero_mode = (uint8_t)(m < 0 ? 0 : (m > 2 ? 2 : m));
                st->aero = (st->aero_mode > 0);
            }
            else if (strcmp(k, "preset") == 0) st->theme_preset = (uint8_t)(atoi(v) & 7);
            else if (strcmp(k, "accent") == 0) st->accent_color = (uint32_t)strtoul_simple(v);
            else if (strcmp(k, "wp_id") == 0) st->wallpaper_id = (uint8_t)(atoi(v) % 10);
            else if (strcmp(k, "lock_boot") == 0) st->lock_on_boot = (atoi(v) != 0);
            else if (strcmp(k, "beta_opt_out") == 0) st->beta_opt_out = (atoi(v) != 0);
            else if (strcmp(k, "stay_cur") == 0) st->stay_current_os = (atoi(v) != 0);
            else if (strcmp(k, "auto_upd") == 0) st->auto_check_updates = (atoi(v) != 0);
            else if (strcmp(k, "last_chk") == 0) snprintf(st->last_upd_check, 32, "%s", v);
            else if (strcmp(k, "part_lba") == 0) st->install_part_lba = (uint32_t)atoi(v);
            else if (strcmp(k, "tz_min") == 0) st->tz_offset_min = atoi(v);
            else if (strcmp(k, "time_adj") == 0) st->time_manual_min = atoi(v);
            else if (strcmp(k, "t24") == 0) st->time_24h = (atoi(v) != 0);
            else if (strcmp(k, "tsec") == 0) st->time_show_sec = (atoi(v) != 0);
            else if (strcmp(k, "tdate") == 0) st->time_show_date = (atoi(v) != 0);
            else if (strcmp(k, "shop_rev") == 0) st->appshop_revived = (atoi(v) != 0);
            else if (strcmp(k, "auto") == 0) st->display_auto = (atoi(v) != 0);
            else if (strcmp(k, "dw") == 0) st->disp_w = atoi(v);
            else if (strcmp(k, "dh") == 0) st->disp_h = atoi(v);
            else if (strcmp(k, "user") == 0) snprintf(st->username, 32, "%s", v);
            else if (strcmp(k, "pc_name") == 0 && *v) snprintf(st->pc_name, 32, "%s", v);
            else if (strcmp(k, "pin") == 0 && *v) { st->has_pin = true; snprintf(st->pin, 16, "%s", v); }
            else if (strcmp(k, "nsound") == 0) st->notif_sounds = (atoi(v) != 0);
            else if (strcmp(k, "alock") == 0) st->auto_lock_min = (uint8_t)atoi(v);
            else if (strcmp(k, "dicons") == 0) st->show_desktop_icons = (atoi(v) != 0);
            else if (strcmp(k, "last_upd") == 0) snprintf(st->last_update_pkg, 48, "%s", v);
            else if (strcmp(k, "wifi_ssid") == 0) snprintf(st->wifi_ssid, 48, "%s", v);
            else if (strcmp(k, "wifi_conn") == 0) st->wifi_connected = (atoi(v) != 0);
            else if (strcmp(k, "wifi_drv") == 0) snprintf(st->active_wifi_drv, 64, "%s", v);
            else if (strcmp(k, "seen_notifs") == 0) snprintf(st->seen_notifs, 256, "%s", v);
            else if (strcmp(k, "apps") == 0) {
                st->installed_count = 0;
                char tmp[1024]; snprintf(tmp, sizeof(tmp), "%s", v);
                char *p = tmp;
                while (*p && st->installed_count < 48) {
                    char *cm = strchr(p, ',');
                    if (cm) *cm = '\0';
                    if (*p) snprintf(st->installed_apps[st->installed_count++], 32, "%s", p);
                    if (!cm) break;
                    p = cm + 1;
                }
            }
        }
        if (!eol) break;
        s = eol + 1;
    }
    free(raw);
    input_set_layouts(st->keyboard_layout, st->keyboard_layout_2);
    return true;
}

typedef struct { const char *k, *en, *it, *es, *fr, *de; } TrEntry;
static const TrEntry g_tr[] = {
    {"setup_title", "Nova OS 2.00 Setup", "Installazione di Nova OS 2.00", "Configuración de Nova OS 2.00", "Installation Nova OS 2.00", "Nova OS 2.00 Setup"},
    {"lang_hdr", "Language to install:", "Lingua da installare:", "Idioma que va a instalar:", "Langue à installer :", "Zu installierende Sprache:"},
    {"lang_sub", "Time & currency format: Match selected language", "Formato ora e valuta: corrisponde alla lingua selezionata", "Formato de hora y moneda: coincidir con el idioma", "Format d'heure et de devise", "Zeit- und Währungsformat"},
    {"try_live", "Try Live Desktop", "Prova desktop Live", "Probar escritorio en vivo", "Essayer en Live", "Live-Desktop testen"},
    {"install_now", "Install Now", "Installa ora", "Instalar ahora", "Installer maintenant", "Jetzt installieren"},
    {"back", "Back", "Indietro", "Atrás", "Retour", "Zurück"},
    {"next", "Next", "Avanti", "Siguiente", "Suivant", "Weiter"},
    {"kb_title", "Select your keyboard layout", "Scegli il layout della tastiera", "Selecciona distribución de teclado", "Disposition du clavier", "Tastaturlayout wählen"},
    {"kb_primary", "Primary keyboard layout:", "Layout tastiera principale:", "Distribución principal:", "Disposition principale :", "Primäres Layout:"},
    {"kb_second", "Second layout (Alt+Shift toggle):", "Secondo layout (Alt+Maiusc):", "Segunda distribución (Alt+Mayús):", "Seconde disposition :", "Zweites Layout:"},
    {"key_title", "Activate Nova OS", "Attiva Nova OS", "Activar Nova OS", "Activer Nova OS", "Nova OS aktivieren"},
    {"no_key", "I don't have a product key", "Non ho un codice Product Key", "No tengo clave de producto", "Je n'ai pas de clé", "Kein Produktschlüssel"},
    {"ed_title", "Choose your Nova OS edition", "Scegli l'edizione di Nova OS", "Elige tu edición de Nova OS", "Choisissez l'édition", "Edition wählen"},
    {"acct_title", "Set up your account", "Configura il tuo account", "Configura tu cuenta", "Configurer le compte", "Konto einrichten"},
    {"no_thanks", "No thanks", "No grazie", "No gracias", "Non merci", "Nein danke"},
    {"disk_title", "Select target hard drive (FAT32 install)", "Seleziona il disco di destinazione (FAT32)", "Selecciona el disco de destino (FAT32)", "Disque cible (FAT32)", "Ziellaufwerk wählen (FAT32)"},
    {"inst_done", "Installation complete! Ready for No-CD boot.", "Installazione completata! Pronto per l'avvio.", "¡Instalación completa! Listo sin CD.", "Installation terminée !", "Installation abgeschlossen!"},
    {"restart", "Restart Now", "Riavvia ora", "Reiniciar ahora", "Redémarrer", "Jetzt neu starten"},
    {"cont_desk", "Continue to Desktop", "Continua al desktop", "Continuar al escritorio", "Aller au bureau", "Zum Desktop"},
    {"start_hdr", "Nova OS Start Menu", "Menu Start di Nova OS", "Menú Inicio de Nova OS", "Menu Démarrer Nova OS", "Nova OS Startmenü"},
    {"tab_about", "About", "Informazioni", "Acerca de", "À propos", "Über"},
    {"tab_screen", "Screen", "Schermo", "Pantalla", "Écran", "Anzeige"},
    {"tab_pers", "Personalization", "Personalizzazione", "Personalización", "Personnalisation", "Personalisierung"},
    {"tab_sec", "Accounts & PIN", "Account e PIN", "Cuentas y PIN", "Comptes & PIN", "Konten & PIN"},
    {"tab_time", "Time & Date", "Data e ora", "Fecha y hora", "Date et heure", "Datum & Zeit"},
    {"tab_act", "Activation", "Attivazione", "Activación", "Activation", "Aktivierung"},
    {"tab_upd", "Update", "Aggiornamento", "Actualización", "Mise à jour", "Update"},
    {"tab_adv", "Advanced", "Avanzate", "Avanzado", "Avancé", "Erweitert"},
    {"beta_btn", "Apply for Beta Testing", "Richiedi Beta Testing", "Solicitar Beta Testing", "Rejoindre Bêta", "Für Beta anmelden"},
    {"beta_ok", "You've applied for Beta Testing! New MR/SR updates will arrive automatically.", "Hai richiesto Beta Testing! Riceverai i nuovi aggiornamenti MR/SR.", "¡Solicitaste Beta Testing! Recibirás las actualizaciones MR/SR.", "Inscrit au programme Bêta !", "Für Beta-Programm angemeldet!"},
    {"check_upd", "Check for Updates", "Controlla aggiornamenti", "Buscar actualizaciones", "Rechercher des mises à jour", "Nach Updates suchen"},
    {"store_install", "Install", "Installa", "Instalar", "Installer", "Installieren"},
    {"store_uninst", "Uninstall", "Disinstalla", "Desinstalar", "Désinstaller", "Deinstallieren"},
    {"store_open", "Open", "Apri", "Abrir", "Ouvrir", "Öffnen"},
};

const char *state_tr(const NovaState *st, const char *key) {
    const char *l = (st && st->language[0]) ? st->language : "en";
    for (size_t i = 0; i < sizeof(g_tr)/sizeof(g_tr[0]); i++) {
        if (strcmp(g_tr[i].k, key) == 0) {
            if (strncmp(l, "it", 2) == 0) return g_tr[i].it;
            if (strncmp(l, "es", 2) == 0) return g_tr[i].es;
            if (strncmp(l, "fr", 2) == 0) return g_tr[i].fr;
            if (strncmp(l, "de", 2) == 0) return g_tr[i].de;
            return g_tr[i].en;
        }
    }
    return key;
}

static const struct { const char *name; uint32_t accent; bool dark; } g_presets[7] = {
    {"Sky Blue (Default)",   0xFF0078D4U, false},
    {"Midnight Slate",       0xFF38BDF8U, true},
    {"Frutiger Aqua",        0xFF0EA5E9U, false},
    {"Emerald Glass",        0xFF10B981U, true},
    {"Sunset Coral",         0xFFF97316U, false},
    {"Royal Violet",         0xFF8B5CF6U, true},
    {"AMOLED Obsidian",      0xFFE11D48U, true},
};

const char *state_preset_name(int preset_id) {
    if (preset_id < 0 || preset_id >= 7) preset_id = 0;
    return g_presets[preset_id].name;
}
uint32_t state_preset_accent(int preset_id) {
    if (preset_id < 0 || preset_id >= 7) preset_id = 0;
    return g_presets[preset_id].accent;
}
bool state_preset_is_dark(int preset_id) {
    if (preset_id < 0 || preset_id >= 7) preset_id = 0;
    return g_presets[preset_id].dark;
}

static uint32_t strtoul_simple(const char *s) {
    uint32_t v = 0;
    while (s && *s >= '0' && *s <= '9') { v = v * 10U + (uint32_t)(*s - '0'); s++; }
    return v;
}

const char *state_app_name(const NovaState *st, const char *id, const char *fallback) {
    const char *l = (st && st->language[0]) ? st->language : "en";
    if (strncmp(l, "it", 2) == 0) {
        if (strcmp(id, "files") == 0) return "Esplora file";
        if (strcmp(id, "settings") == 0) return "Impostazioni";
        if (strcmp(id, "calculator") == 0) return "Calcolatrice";
        if (strcmp(id, "notepad") == 0) return "Blocco note";
        if (strcmp(id, "terminal") == 0) return "Terminale";
        if (strcmp(id, "clock") == 0) return "Orologio";
        if (strcmp(id, "sysmonitor") == 0) return "Gestore attività";
        if (strcmp(id, "diskutil") == 0) return "Gestore dischi";
    } else if (strncmp(l, "es", 2) == 0) {
        if (strcmp(id, "files") == 0) return "Archivos";
        if (strcmp(id, "settings") == 0) return "Configuración";
        if (strcmp(id, "calculator") == 0) return "Calculadora";
        if (strcmp(id, "notepad") == 0) return "Bloc de notas";
        if (strcmp(id, "clock") == 0) return "Reloj";
    }
    return fallback ? fallback : id;
}

static int civil_days(int y, int m, int d) {
    y -= (m <= 2);
    int era = (y >= 0 ? y : y - 399) / 400;
    int yoe = y - era * 400;
    int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

static void civil_from_days(int z, int *y_out, int *m_out, int *d_out) {
    z += 719468;
    int era = (z >= 0 ? z : z - 146096) / 146097;
    int doe = z - era * 146097;
    int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int y = yoe + era * 400;
    int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    int mp = (5 * doy + 2) / 153;
    int d = doy - (153 * mp + 2) / 5 + 1;
    int m = mp + (mp < 10 ? 3 : -9);
    y += (m <= 2);
    if (y_out) *y_out = y;
    if (m_out) *m_out = m;
    if (d_out) *d_out = d;
}

void state_local_time(const NovaState *st, NovaRtcTime *out) {
    if (!out) return;
    NovaRtcTime rtc;
    rtc_read(&rtc);
    int cy = (rtc.year >= 2000 && rtc.year < 2099) ? rtc.year : 2026;
    int cm = (rtc.month >= 1 && rtc.month <= 12) ? rtc.month : 12;
    int cd = (rtc.day >= 1 && rtc.day <= 31) ? rtc.day : 5;
    int days = civil_days(cy, cm, cd);
    int mins = rtc.hour * 60 + rtc.minute + (st ? (st->tz_offset_min + st->time_manual_min) : 0);
    while (mins < 0) { mins += 1440; days--; }
    while (mins >= 1440) { mins -= 1440; days++; }
    int ly = cy, lm = cm, ld = cd;
    civil_from_days(days, &ly, &lm, &ld);
    out->year = (uint16_t)ly;
    out->month = (uint8_t)lm;
    out->day = (uint8_t)ld;
    out->hour = (uint8_t)(mins / 60);
    out->minute = (uint8_t)(mins % 60);
    out->second = rtc.second;
}

void state_format_time(const NovaState *st, const NovaRtcTime *t, bool include_date, char *out, size_t sz) {
    if (!t || !out || sz == 0) return;
    bool use_24 = st ? st->time_24h : true;
    bool show_sec = st ? st->time_show_sec : true;
    char tpart[24];
    if (use_24) {
        if (show_sec) snprintf(tpart, sizeof(tpart), "%02d:%02d:%02d", t->hour, t->minute, t->second);
        else          snprintf(tpart, sizeof(tpart), "%02d:%02d", t->hour, t->minute);
    } else {
        int h12 = t->hour % 12;
        if (h12 == 0) h12 = 12;
        const char *ampm = (t->hour >= 12) ? "PM" : "AM";
        if (show_sec) snprintf(tpart, sizeof(tpart), "%02d:%02d:%02d %s", h12, t->minute, t->second, ampm);
        else          snprintf(tpart, sizeof(tpart), "%02d:%02d %s", h12, t->minute, ampm);
    }
    if (include_date && (!st || st->time_show_date)) {
        snprintf(out, sz, "%02d/%02d %s", t->month, t->day, tpart);
    } else {
        snprintf(out, sz, "%s", tpart);
    }
}

void state_tz_label(int tz_min, char *out, size_t sz) {
    if (!out || sz == 0) return;
    int abs_m = tz_min < 0 ? -tz_min : tz_min;
    int hh = abs_m / 60, mm = abs_m % 60;
    const char *sign = tz_min < 0 ? "-" : "+";
    const char *name = "";
    if (tz_min == -480) name = " (PST)";
    else if (tz_min == -420) name = " (MST)";
    else if (tz_min == -360) name = " (CST)";
    else if (tz_min == -300) name = " (EST)";
    else if (tz_min == 0) name = " (Host/UTC)";
    else if (tz_min == 60) name = " (CET)";
    else if (tz_min == 120) name = " (EET)";
    else if (tz_min == 330) name = " (IST)";
    else if (tz_min == 480) name = " (CST-Asia)";
    else if (tz_min == 540) name = " (JST)";
    snprintf(out, sz, "UTC%s%02d:%02d%s", sign, hh, mm, name);
}

int state_days_to_eol(const char *build, const char *override_eol_date, char *eol_date_out, size_t dsz) {
    int ey = 2027, em = 12, ed = 5;
    if (override_eol_date && strlen(override_eol_date) >= 10 &&
        override_eol_date[4] == '-' && override_eol_date[7] == '-') {
        ey = atoi(override_eol_date);
        em = atoi(override_eol_date + 5);
        ed = atoi(override_eol_date + 8);
    } else if (build && *build) {
        if (strcmp(build, "1.03.5000.2") == 0 || strcmp(build, "1.03.5000.1") == 0) { ey = 2027; em = 12; ed = 5;  }
        else if (strcmp(build, "1.02.5000.1") == 0)                                { ey = 2027; em = 12; ed = 20; }
        else if (strcmp(build, "1.03.5000") == 0)                                  { ey = 2027; em = 11; ed = 21; }
        else if (strcmp(build, "1.02.5000") == 0)                                  { ey = 2027; em = 11; ed = 20; }
        else if (strstr(build, ".0000.3") || strstr(build, "00.3"))                { ey = 2027; em = 2;  ed = 18; }
        else if (strstr(build, ".0000.2") || strstr(build, "00.2"))                { ey = 2027; em = 1;  ed = 31; }
        else if (strstr(build, ".0000.1") || strstr(build, "00.1"))                { ey = 2027; em = 1;  ed = 31; }
        else if (strncmp(build, "28100", 5) == 0)                          { ey = 2027; em = 1;  ed = 21; }
        else if (strncmp(build, "28010", 5) == 0)                          { ey = 2027; em = 1;  ed = 18; }
        else if (strncmp(build, "28000", 5) == 0)                          { ey = 2027; em = 6;  ed = 30; }
        else if (strncmp(build, "27900", 5) == 0)                          { ey = 2027; em = 4;  ed = 30; }
        else if (strcmp(build, "27800") == 0 || strcmp(build, "27800.1") == 0 ||
                 strcmp(build, "27800.2") == 0)                             { ey = 2027; em = 3;  ed = 31; }
        else if (strcmp(build, "27700") == 0 || strcmp(build, "27700.1") == 0 ||
                 strcmp(build, "27700.2") == 0)                             { ey = 2027; em = 2;  ed = 28; }
        else if (strcmp(build, "27600") == 0 || strcmp(build, "27600.1") == 0 ||
                 strcmp(build, "27600.2") == 0)                             { ey = 2027; em = 1;  ed = 31; }
        else if (strcmp(build, "27500") == 0)                                      { ey = 2026; em = 12; ed = 30; }
        else if (strcmp(build, "27400") == 0)                                      { ey = 2026; em = 12; ed = 25; }
        else if (strcmp(build, "27300") == 0)                                      { ey = 2026; em = 12; ed = 22; }
        else if (strcmp(build, "27200") == 0 || strcmp(build, "27100") == 0 ||
                 strcmp(build, "27000") == 0 || strncmp(build, "1.03.", 5) == 0)   { ey = 2026; em = 12; ed = strcmp(build, "1.03.0000") == 0 ? 20 : 21; }
        else if (strcmp(build, "1.02.3000") == 0 || strcmp(build, "1.02.4000") == 0){ ey = 2026; em = 12; ed = 15; }
        else if (strcmp(build, "1.02.1000") == 0 || strcmp(build, "1.02.2000") == 0){ ey = 2026; em = 12; ed = 14; }
        else if (strncmp(build, "1.01", 4) == 0 || strcmp(build, "1.02.0000") == 0){ ey = 2026; em = 12; ed = 10; }
        else if (strncmp(build, "1.00", 4) == 0 || strcmp(build, "0.8.5648") == 0 || strcmp(build, "0.9.5167") == 0) { ey = 2026; em = 12; ed = 7; }
        else if (strncmp(build, "0.", 2) == 0)                                     { ey = 2026; em = 11; ed = 15; }
    }
    if (eol_date_out && dsz > 0) snprintf(eol_date_out, dsz, "%04d-%02d-%02d", ey, em, ed);

    NovaRtcTime rtc;
    state_local_time(&g_state, &rtc);
    int cy = (rtc.year >= 2026 && rtc.year < 2099) ? rtc.year : 2026;
    int cm = (rtc.month >= 1 && rtc.month <= 12) ? rtc.month : 12;
    int cd = (rtc.day >= 1 && rtc.day <= 31) ? rtc.day : 5;
    return civil_days(ey, em, ed) - civil_days(cy, cm, cd);
}

bool state_build_allows_custom_server(const char *b) {
    if (!b || !*b) return false;
    static const char *const allowed[] = {
        "1.00", "1.00.0000", "1.00.0000.1", "1.00.0000.2",
        "1.01", "1.01.0000", "1.01.0000.1", "1.01.0000.2",
        "1.02.0000", "1.02.0000.1", "1.02.0000.2",
        "1.02.1000", "1.02.2000", "1.02.3000", "1.02.4000", "1.02.5000",
        "1.02.1000.1", "1.02.2000.1", "1.02.3000.1", "1.02.4000.1", "1.02.5000.1"
    };
    for (size_t i = 0; i < sizeof(allowed) / sizeof(allowed[0]); i++) {
        if (strcmp(b, allowed[i]) == 0) return true;
    }
    return false;
}

bool state_has_custom_server(char *url_out, size_t usz) {
    if (!state_build_allows_custom_server(g_state.build)) return false;
    uint8_t *d = NULL; size_t sz = 0;
    if (!vfs_read_file("C:\\SYSTEM\\CUSTOM_SERVER.INI", &d, &sz) || !d || sz == 0) {
        if (d) free(d);
        return false;
    }
    size_t cp = sz < usz - 1 ? sz : usz - 1;
    if (url_out && usz > 0) {
        memcpy(url_out, d, cp);
        url_out[cp] = '\0';
        while (cp > 0 && (url_out[cp - 1] == '\r' || url_out[cp - 1] == '\n' || url_out[cp - 1] == ' ')) {
            url_out[--cp] = '\0';
        }
    }
    free(d);
    return cp > 0;
}

bool state_is_eeol_dead(const NovaState *st) {
    if (!st || !st->build[0]) return false;
    char srv[128];
    if (state_build_allows_custom_server(st->build) && state_has_custom_server(srv, sizeof(srv))) {
        return false; /* Kept alive by custom NovaServer.exe */
    }
    int ey = 2027, em = 12, ed = 31;
    const char *b = st->build;
    if (strncmp(b, "28100", 5) == 0) { ey = 2027; em = 2; ed = 21; }
    else if (strncmp(b, "28010", 5) == 0) { ey = 2027; em = 2; ed = 18; }
    else if (strncmp(b, "28000", 5) == 0) { ey = 2027; em = 6; ed = 30; }
    else if (strncmp(b, "27900", 5) == 0) { ey = 2027; em = 4; ed = 30; }
    else if (strncmp(b, "27800", 5) == 0) { ey = 2027; em = 3; ed = 31; }
    else if (strncmp(b, "27700", 5) == 0) { ey = 2027; em = 2; ed = 28; }
    else if (strcmp(b, "1.03.5000.2") == 0 || strcmp(b, "1.03.5000.1") == 0) { ey = 2028; em = 1; ed = 5; }
    else if (strcmp(b, "1.03.5000") == 0) { ey = 2027; em = 12; ed = 21; }
    else if (strncmp(b, "1.02.5000", 9) == 0) { ey = 2027; em = 12; ed = 20; }
    else if (strstr(b, ".0000.3") || strstr(b, "00.3") || strstr(b, "00.2")) { ey = 2027; em = 2; ed = 18; }
    else if (strncmp(b, "0.1.", 4) == 0 || strncmp(b, "0.2.", 4) == 0 ||
             strncmp(b, "0.3.", 4) == 0 || strncmp(b, "0.4.", 4) == 0) { ey = 2026; em = 11; ed = 30; }
    else if (strncmp(b, "0.5.", 4) == 0 || strncmp(b, "0.6.", 4) == 0 ||
             strncmp(b, "0.7.", 4) == 0) { ey = 2026; em = 12; ed = 31; }
    else { ey = 2027; em = 1; ed = 31; }
    NovaRtcTime rtc; state_local_time(st, &rtc);
    int cy = (rtc.year >= 2026 && rtc.year < 2099) ? rtc.year : 2026;
    int cm = (rtc.month >= 1 && rtc.month <= 12) ? rtc.month : 12;
    int cd = (rtc.day >= 1 && rtc.day <= 31) ? rtc.day : 13;
    return (civil_days(ey, em, ed) - civil_days(cy, cm, cd)) <= 0;
}
