#define _GNU_SOURCE
#include "novaos_core.h"
#include "novaos_json.h"

#include <ctype.h>
#include <curl/curl.h>
#include <fontconfig/fontconfig.h>
#include <math.h>
#include <pango/pangocairo.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *HOME_KEYS[] = {
    "NOVA2-HQ95M-B2H16-PL0A5-X3D7T",
    "NOVA2-K4M8N-Q7W2Z-V9C3B-T5R1Y",
    "NOVA2-P8J3L-W5N6X-D2M4F-G7H9Q",
    "NOVA2-A3S6D-F9G2H-J4K7L-M1P8Z",
    "NOVA2-R7T2Y-U5I8O-P3A6S-D9F4G",
    "NOVA2-C6V1B-N8M3X-Z4L7K-J2H5P",
    "NOVA2-W9E4R-T1Y6U-I3O8P-A2S7D",
    "NOVA2-M5N8B-V2C7X-Z9Q4W-E6R3T",
    "NOVA2-H7J4K-L9P2Q-W5E8R-T3Y6U",
    "NOVA2-F2G5H-J8K1L-M4N7B-V9C6X",
    "NOVA2-X4C9V-B3N7M-Q6W2E-R8T5Y",
    NULL
};

static const char *PRO_KEYS[] = {
    "NOVA2-ET98E-R4K89-SDR56-856KE",
    "NOVA2-PR47Q-W8X2M-K5N9B-V3C6Z",
    "NOVA2-ZX71C-V4B8N-M2K6J-H9G3F",
    "NOVA2-PL29M-K5N8B-V4C7X-Z1Q6W",
    "NOVA2-ER63T-Y8U2I-O5P9A-S4D7F",
    "NOVA2-GH84J-K2L6P-Q9W3E-R7T5Y",
    "NOVA2-VB52N-M7C9X-Z4L1K-J6H8P",
    "NOVA2-UI39O-P6A2S-D8F4G-H7J1K",
    "NOVA2-TY86R-E3W9Q-A5S2D-F7G4H",
    "NOVA2-MN45B-V8C2X-Z7L9K-J3H6P",
    "NOVA2-QW91E-R5T3Y-U7I2O-P8A4S",
    NULL
};

static const char *HOME_DEFAULT_IDS[] = {
    "wifi", "settings", "files", "appstore",
    NULL
};

static const char *PRO_DEFAULT_IDS[] = {
    "wifi", "settings", "files", "appstore",
    NULL
};

static const NovaAppDef g_all_apps[] = {
    {"files", "File Explorer", "", true, false},
    {"wifi", "WiFi/Ethernet", "", true, false},
    {"settings", "Settings", "", true, false},
    {"appstore", "App Store", "", true, false},
    {"clock", "Clock", "Clock.NOSP", false, false},
    {"calendar", "Calendar", "Calendar.NOSP", false, false},
    {"calculator", "Calculator", "Calculator.NOSP", false, false},
    {"notepad", "Notepad", "Notepad.NOSP", false, false},
    {"tasks", "Tasks", "Tasks.NOSP", false, false},
    {"codeide", "Code Studio", "CodeStudio.NOSP", false, true},
    {"chrome", "Chrome", "Chrome.NOSP", false, false},
    {"youtube", "YouTube", "YouTube.NOSP", false, false},
    {"exetonosp", "EXE to NOSP", "EXEtoNOSP.NOSP", false, true},
    {"terminal", "Terminal", "Terminal.NOSP", false, true},
    {"videoplayer", "Video Player", "VideoPlayer.NOSP", false, true},
    {"dvdplayer", "DVD Player", "DVDPlayer.NOSP", false, false},
    {"musicstudio", "Music Player", "MusicStudio.NOSP", false, true},
    {"paintstudio", "Paint Studio", "PaintStudio.NOSP", false, true},
    {"imageviewer", "Photos", "ImageViewer.NOSP", false, false},
    {"sysmonitor", "Task Manager", "SystemMonitor.NOSP", false, true},
    {"diskutil", "Disk Manager", "DiskManager.NOSP", false, true},
    {"nettools", "NetTools", "NetTools.NOSP", false, true},
    {"snake", "Snake", "Snake.NOSP", false, false},
    {"mines", "Minesweeper", "Minesweeper.NOSP", false, false},
    {"game2048", "2048", "Game2048.NOSP", false, false},
    {"weather", "Weather", "Weather.NOSP", false, false},
    {"piano", "Piano Synth", "Piano.NOSP", false, false},
    {"pomodoro", "Pomodoro", "Pomodoro.NOSP", false, false},
    {"converter", "Converter", "Converter.NOSP", false, false},
    {"tictactoe", "Tic-Tac-Toe", "TicTacToe.NOSP", false, false},
    {"devtools", "DevTools", "DevTools.NOSP", false, true},
    {"journal", "Journal", "Journal.NOSP", false, false},
    {"recorder", "Voice Recorder", "Recorder.NOSP", false, false},
    {"budget", "Home Budget", "Budget.NOSP", false, false},
    {"sticky", "Sticky Notes", "StickyNotes.NOSP", false, false},
    {"memory", "Memory Match", "MemoryMatch.NOSP", false, false},
    {"markdown", "Markdown", "Markdown.NOSP", false, false},
    {"colorstudio", "Color Studio", "ColorStudio.NOSP", false, false},
    {"qrlab", "QR Lab", "QRLab.NOSP", false, false},
};

const NovaAppDef *novaos_all_apps(int *count_out) {
    if (count_out) *count_out = (int)(sizeof(g_all_apps) / sizeof(g_all_apps[0]));
    return g_all_apps;
}

const char *novaos_root_dir(void) {
    static char root[512] = {0};
    if (root[0]) return root;
    const char *env = getenv("NOVAOS_ROOT");
    if (env && *env && g_file_test(env, G_FILE_TEST_IS_DIR)) {
        snprintf(root, sizeof(root), "%s", env);
        return root;
    }
    if (g_file_test("/opt/novaos2/assets", G_FILE_TEST_IS_DIR)) {
        snprintf(root, sizeof(root), "/opt/novaos2");
        return root;
    }
    snprintf(root, sizeof(root), "/mnt/c/Users/aidan/Downloads/NovaOS_fixed/NovaOS_fixed/novaos2");
    return root;
}

const char *novaos_storage_dir(void) {
    static char sdir[512] = {0};
    if (!sdir[0]) {
        snprintf(sdir, sizeof(sdir), "%s/storage", novaos_root_dir());
        const char *subs[] = {"", "Packages", "Updates", "Videos", "Downloads", "Documents", "Pictures", "Music", "Desktop"};
        for (int i = 0; i < 9; i++) {
            char p[600];
            if (*subs[i]) snprintf(p, sizeof(p), "%s/%s", sdir, subs[i]);
            else snprintf(p, sizeof(p), "%s", sdir);
            g_mkdir_with_parents(p, 0755);
        }
        char welcome[600];
        snprintf(welcome, sizeof(welcome), "%s/Documents/Welcome_to_NovaOS_2.00.txt", sdir);
        if (!g_file_test(welcome, G_FILE_TEST_EXISTS)) {
            g_file_set_contents(welcome,
                "Welcome to Nova OS 2.00 Beta 5 (Build 27400 - Pure Native C/GTK3 Edition)!\n"
                "- Built entirely as native Linux/GTK3/X11 applications.\n"
                "- Home (15 apps) + Pro (25 apps), Push Updates UT<To>F<From>, Screen Max Fit, and Real Drives C:/A:/B:.\n",
                -1, NULL);
        }
    }
    return sdir;
}

void novaos_asset_path(char *out, size_t sz, const char *rel) {
    snprintf(out, sz, "%s/assets/%s", novaos_root_dir(), rel);
}

bool novaos_is_live_iso(void) {
    return !g_file_test("/etc/novaos_installed.json", G_FILE_TEST_EXISTS);
}

void novaos_iso_defaults(char *lang_out, size_t lsz, char *disc_key_out, size_t ksz) {
    snprintf(lang_out, lsz, "en-US");
    snprintf(disc_key_out, ksz, "NOVA2-8F4K-92PX-7QVM-2026");
    gchar *buf = NULL;
    if (g_file_get_contents("/etc/novaos_iso_lang", &buf, NULL, NULL) && buf) {
        g_strstrip(buf);
        if (*buf) snprintf(lang_out, lsz, "%s", buf);
        g_free(buf);
    }
    buf = NULL;
    if (g_file_get_contents("/etc/novaos_disc_key", &buf, NULL, NULL) && buf) {
        g_strstrip(buf);
        if (*buf) snprintf(disc_key_out, ksz, "%s", buf);
        g_free(buf);
    }
}

void novaos_state_set_edition_apps(NovaState *st, const char *edition) {
    const char **lst = (strcmp(edition, "Home") == 0) ? HOME_DEFAULT_IDS : PRO_DEFAULT_IDS;
    st->installed_count = 0;
    for (int i = 0; lst[i] && st->installed_count < 48; i++) {
        snprintf(st->installed_apps[st->installed_count++], 32, "%s", lst[i]);
    }
}

void novaos_state_defaults(NovaState *st) {
    memset(st, 0, sizeof(*st));
    snprintf(st->build, sizeof(st->build), "%s", NOVAOS_VERSION_BUILD);
    snprintf(st->version_label, sizeof(st->version_label), "%s\n(Build %s)", NOVAOS_VERSION_NAME, NOVAOS_VERSION_BUILD);
    snprintf(st->edition, sizeof(st->edition), "Pro");
    st->activated = false;
    st->display_auto = true;
    snprintf(st->display_mode, sizeof(st->display_mode), "auto");
    snprintf(st->username, sizeof(st->username), "User");
    snprintf(st->language, sizeof(st->language), "en-US");
    snprintf(st->boot_spinner, sizeof(st->boot_spinner), "newbootspin.fnt");
    snprintf(st->theme, sizeof(st->theme), "light");
    snprintf(st->system_font, sizeof(st->system_font), "Segoe UI");
    snprintf(st->timezone, sizeof(st->timezone), "America/Chicago");
    st->beta_enrolled = false;
    snprintf(st->update_channel, sizeof(st->update_channel), "MR");

    char dl[32], dk[64];
    novaos_iso_defaults(dl, sizeof(dl), dk, sizeof(dk));
    snprintf(st->language, sizeof(st->language), "%s", dl);
    snprintf(st->keyboard_layout, sizeof(st->keyboard_layout), "%s", novaos_default_kb_for_lang(dl));
    st->keyboard_layout_2[0] = '\0';

    gchar *inst = NULL;
    if (g_file_get_contents("/etc/novaos_installed.json", &inst, NULL, NULL) && inst) {
        NovaJson *ij = nj_parse(inst);
        if (ij) {
            const char *ed = nj_obj_str(ij, "edition", "Pro");
            const char *lg = nj_obj_str(ij, "language", dl);
            const char *pk = nj_obj_str(ij, "product_key", "");
            const char *k1 = nj_obj_str(ij, "keyboard_layout", novaos_default_kb_for_lang(lg));
            const char *k2 = nj_obj_str(ij, "keyboard_layout_2", "");
            snprintf(st->edition, sizeof(st->edition), "%s", ed);
            snprintf(st->language, sizeof(st->language), "%s", lg);
            snprintf(st->keyboard_layout, sizeof(st->keyboard_layout), "%s", k1);
            snprintf(st->keyboard_layout_2, sizeof(st->keyboard_layout_2), "%s", k2);
            if (*pk) {
                st->activated = true;
                snprintf(st->activation_key, sizeof(st->activation_key), "%s", pk);
            }
            nj_free(ij);
        }
        g_free(inst);
    }
    novaos_state_set_edition_apps(st, st->edition);
}

bool novaos_state_load(NovaState *st) {
    novaos_state_defaults(st);
    novaos_storage_dir();
    char p[512];
    snprintf(p, sizeof(p), "%s/system_state.json", novaos_root_dir());
    NovaJson *root = nj_parse_file(p);
    if (!root) {
        novaos_state_save(st);
        return true;
    }
    snprintf(st->build, sizeof(st->build), "%s", nj_obj_str(root, "build", st->build));
    snprintf(st->version_label, sizeof(st->version_label), "%s", nj_obj_str(root, "version_label", st->version_label));
    snprintf(st->edition, sizeof(st->edition), "%s", nj_obj_str(root, "edition", st->edition));
    st->activated = nj_obj_bool(root, "activated", st->activated);
    snprintf(st->activation_key, sizeof(st->activation_key), "%s", nj_obj_str(root, "activation_key", st->activation_key));
    st->activation_bypassed = nj_obj_bool(root, "activation_bypassed", st->activation_bypassed);
    st->oobe_done = nj_obj_bool(root, "oobe_done", st->oobe_done);
    snprintf(st->wallpaper, sizeof(st->wallpaper), "%s", nj_obj_str(root, "wallpaper", ""));
    st->display_auto = nj_obj_bool(root, "display_auto", true);
    snprintf(st->display_mode, sizeof(st->display_mode), "%s", nj_obj_str(root, "display_mode", "auto"));
    snprintf(st->language, sizeof(st->language), "%s", nj_obj_str(root, "language", st->language));
    snprintf(st->keyboard_layout, sizeof(st->keyboard_layout), "%s",
             nj_obj_str(root, "keyboard_layout", novaos_default_kb_for_lang(st->language)));
    snprintf(st->keyboard_layout_2, sizeof(st->keyboard_layout_2), "%s",
             nj_obj_str(root, "keyboard_layout_2", st->keyboard_layout_2));
    st->beta_enrolled = nj_obj_bool(root, "beta_enrolled", false);
    snprintf(st->update_channel, sizeof(st->update_channel), "%s",
             nj_obj_str(root, "update_channel", st->beta_enrolled ? "SR" : "MR"));
    snprintf(st->boot_spinner, sizeof(st->boot_spinner), "%s", nj_obj_str(root, "boot_spinner", "newbootspin.fnt"));
    snprintf(st->theme, sizeof(st->theme), "%s", nj_obj_str(root, "theme", "light"));
    snprintf(st->system_font, sizeof(st->system_font), "%s", nj_obj_str(root, "system_font", "Segoe UI"));
    snprintf(st->last_update_package, sizeof(st->last_update_package), "%s", nj_obj_str(root, "last_update_package", ""));

    NovaJson *acc = nj_obj_get(root, "account");
    if (acc && acc->type == NJ_OBJECT) {
        snprintf(st->username, sizeof(st->username), "%s", nj_obj_str(acc, "username", "User"));
        st->has_pin = nj_obj_bool(acc, "has_pin", false);
        snprintf(st->pin_hash, sizeof(st->pin_hash), "%s", nj_obj_str(acc, "pin_hash", ""));
    }
    NovaJson *dt = nj_obj_get(root, "datetime");
    if (dt && dt->type == NJ_OBJECT) {
        snprintf(st->timezone, sizeof(st->timezone), "%s", nj_obj_str(dt, "timezone", "America/Chicago"));
        st->use_24h = nj_obj_bool(dt, "use_24h", false);
        st->show_seconds = nj_obj_bool(dt, "show_seconds", false);
    }
    NovaJson *apps = nj_obj_get(root, "installed_apps");
    if (apps && apps->type == NJ_ARRAY && apps->count > 0) {
        st->installed_count = 0;
        for (size_t i = 0; i < apps->count && st->installed_count < 48; i++) {
            if (apps->items[i]->type == NJ_STRING && apps->items[i]->sval) {
                snprintf(st->installed_apps[st->installed_count++], 32, "%s", apps->items[i]->sval);
            }
        }
    }
    nj_free(root);
    return true;
}

bool novaos_state_save(const NovaState *st) {
    char p[512];
    snprintf(p, sizeof(p), "%s/system_state.json", novaos_root_dir());
    NovaJson *root = nj_parse_file(p);
    if (!root || root->type != NJ_OBJECT) {
        nj_free(root);
        root = nj_new_object();
    }
    nj_obj_set(root, "build", nj_new_string(st->build));
    nj_obj_set(root, "version_label", nj_new_string(st->version_label));
    nj_obj_set(root, "edition", nj_new_string(st->edition));
    nj_obj_set(root, "activated", nj_new_bool(st->activated));
    nj_obj_set(root, "activation_key", nj_new_string(st->activation_key));
    nj_obj_set(root, "activation_bypassed", nj_new_bool(st->activation_bypassed));
    nj_obj_set(root, "oobe_done", nj_new_bool(st->oobe_done));
    nj_obj_set(root, "wallpaper", nj_new_string(st->wallpaper));
    nj_obj_set(root, "display_auto", nj_new_bool(st->display_auto));
    nj_obj_set(root, "display_mode", nj_new_string(st->display_mode));
    nj_obj_set(root, "language", nj_new_string(st->language));
    nj_obj_set(root, "keyboard_layout", nj_new_string(st->keyboard_layout));
    nj_obj_set(root, "keyboard_layout_2", nj_new_string(st->keyboard_layout_2));
    nj_obj_set(root, "beta_enrolled", nj_new_bool(st->beta_enrolled));
    nj_obj_set(root, "update_channel", nj_new_string(st->update_channel));
    nj_obj_set(root, "boot_spinner", nj_new_string(st->boot_spinner));
    nj_obj_set(root, "theme", nj_new_string(st->theme));
    nj_obj_set(root, "system_font", nj_new_string(st->system_font));
    nj_obj_set(root, "last_update_package", nj_new_string(st->last_update_package));

    NovaJson *acc = nj_new_object();
    nj_obj_set(acc, "username", nj_new_string(st->username));
    nj_obj_set(acc, "has_pin", nj_new_bool(st->has_pin));
    nj_obj_set(acc, "pin_hash", nj_new_string(st->pin_hash));
    nj_obj_set(root, "account", acc);

    NovaJson *dt = nj_new_object();
    nj_obj_set(dt, "timezone", nj_new_string(st->timezone));
    nj_obj_set(dt, "use_24h", nj_new_bool(st->use_24h));
    nj_obj_set(dt, "show_seconds", nj_new_bool(st->show_seconds));
    nj_obj_set(root, "datetime", dt);

    NovaJson *arr = nj_new_array();
    for (int i = 0; i < st->installed_count; i++) {
        nj_array_add(arr, nj_new_string(st->installed_apps[i]));
    }
    nj_obj_set(root, "installed_apps", arr);

    bool ok = nj_write_file(p, root);
    nj_free(root);

    /* Sync /run/novaos_spin_mode cleanly for bootsplash/fbsplash */
    if (g_file_test("/run", G_FILE_TEST_IS_DIR)) {
        g_file_set_contents("/run/novaos_spin_mode",
            strstr(st->boot_spinner, "old") ? "old\n" : "new\n", -1, NULL);
    }
    return ok;
}

bool novaos_state_has_app(const NovaState *st, const char *app_id) {
    for (int i = 0; i < st->installed_count; i++) {
        if (strcmp(st->installed_apps[i], app_id) == 0) return true;
    }
    return false;
}

bool novaos_validate_product_key(const char *key, const char *disc_key, char *edition_out, size_t esz) {
    if (!key) return false;
    char norm[64] = {0};
    int j = 0;
    for (int i = 0; key[i] && j < 63; i++) {
        if (!isspace((unsigned char)key[i])) norm[j++] = (char)toupper((unsigned char)key[i]);
    }
    for (int i = 0; HOME_KEYS[i]; i++) {
        if (strcmp(norm, HOME_KEYS[i]) == 0) {
            snprintf(edition_out, esz, "Home");
            return true;
        }
    }
    for (int i = 0; PRO_KEYS[i]; i++) {
        if (strcmp(norm, PRO_KEYS[i]) == 0) {
            snprintf(edition_out, esz, "Pro");
            return true;
        }
    }
    if (disc_key && *disc_key && strcasecmp(norm, disc_key) == 0) {
        snprintf(edition_out, esz, "Pro");
        return true;
    }
    /* Match NOVA2-XXXX-XXXX-XXXX-XXXX or NOVA2-XXXXX-XXXXX-XXXXX-XXXXX */
    if (strncmp(norm, "NOVA2-", 6) == 0) {
        int seg = 0, clen = 0;
        bool valid = true;
        for (const char *p = norm + 6; *p; p++) {
            if (*p == '-') {
                if (clen != 4 && clen != 5) { valid = false; break; }
                seg++; clen = 0;
            } else if (isalnum((unsigned char)*p)) {
                clen++;
            } else {
                valid = false; break;
            }
        }
        if (valid && seg == 3 && (clen == 4 || clen == 5)) {
            snprintf(edition_out, esz, "Pro");
            return true;
        }
    }
    return false;
}

void novaos_hash_pin(const char *pin, char *out, size_t osz) {
    gchar *sha = g_compute_checksum_for_string(G_CHECKSUM_SHA256, pin ? pin : "", -1);
    snprintf(out, osz, "%s", sha ? sha : "");
    g_free(sha);
}

void novaos_notify_shell_reload(void) {
    system("pkill -USR1 novaos-shell 2>/dev/null || true");
}

void novaos_launch_app(const char *app_id, const char *arg) {
    if (!app_id || !*app_id) return;
    pid_t pid = fork();
    if (pid == 0) {
        setsid();
        char custom_bin[512];
        snprintf(custom_bin, sizeof(custom_bin), "%s/Apps/%s", novaos_storage_dir(), app_id);
        const char *bin = NULL;
        const char *flag = NULL;
        const char *val = arg;
        if (strcmp(app_id, "settings") == 0) {
            bin = "/usr/local/bin/novaos-settings";
            if (arg && *arg) { flag = "--tab"; }
        } else if (strcmp(app_id, "files") == 0) {
            bin = "/usr/local/bin/novaos-files";
            if (arg && *arg) { flag = "--path"; }
        } else if (strcmp(app_id, "wifi") == 0 || strcmp(app_id, "appstore") == 0) {
            bin = "/usr/local/bin/novaos-apps";
            flag = "--app";
            val = app_id;
        } else if (strcmp(app_id, "chrome") == 0 || strcmp(app_id, "youtube") == 0) {
            if (!val || !*val) {
                val = (strcmp(app_id, "youtube") == 0) ? "https://www.youtube.com" : "https://www.wikipedia.org";
            }
            if (g_file_test(custom_bin, G_FILE_TEST_IS_EXECUTABLE)) {
                bin = custom_bin;
            } else if (strcmp(app_id, "youtube") == 0) {
                static char chrome_bin[512];
                snprintf(chrome_bin, sizeof(chrome_bin), "%s/Apps/chrome", novaos_storage_dir());
                if (g_file_test(chrome_bin, G_FILE_TEST_IS_EXECUTABLE)) bin = chrome_bin;
            }
            if (!bin && g_file_test("/usr/local/bin/novaos-browser", G_FILE_TEST_IS_EXECUTABLE)) {
                bin = "/usr/local/bin/novaos-browser";
            }
            if (!bin) {
                bin = "/usr/local/bin/novaos-apps";
                flag = "--app";
                val = "appstore";
            }
        } else if (g_file_test(custom_bin, G_FILE_TEST_IS_EXECUTABLE)) {
            bin = custom_bin;
            flag = "--app";
            val = app_id;
        } else {
            bin = "/usr/local/bin/novaos-apps";
            flag = "--app";
            val = "appstore";
        }
        if (!g_file_test(bin, G_FILE_TEST_IS_EXECUTABLE)) {
            /* Fallback during host dev testing: sibling binary in native/ */
            static char alt[512];
            const char *base = strrchr(bin, '/');
            snprintf(alt, sizeof(alt), "%s/native/%s", novaos_root_dir(), base ? base + 1 : bin);
            if (g_file_test(alt, G_FILE_TEST_IS_EXECUTABLE)) bin = alt;
        }
        if (flag && val && *val) {
            if (strcmp(flag, "--app") == 0) {
                if (arg && *arg && strcmp(val, "appstore") != 0)
                    execl(bin, bin, flag, val, "--arg", arg, (char *)NULL);
                else
                    execl(bin, bin, flag, val, (char *)NULL);
            } else {
                execl(bin, bin, flag, val, (char *)NULL);
            }
        } else if (val && *val) {
            execl(bin, bin, val, (char *)NULL);
        } else {
            execl(bin, bin, (char *)NULL);
        }
        _exit(127);
    }
}

void novaos_detect_cpu(char *out, size_t sz) {
    snprintf(out, sz, "x86_64 Processor");
    FILE *f = fopen("/proc/cpuinfo", "r");
    if (!f) return;
    char line[256], model[128] = {0};
    int threads = 0;
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, "model name", 10) == 0 && !model[0]) {
            char *col = strchr(line, ':');
            if (col) {
                col++;
                while (*col == ' ' || *col == '\t') col++;
                g_strlcpy(model, col, sizeof(model));
                g_strstrip(model);
            }
        } else if (strncmp(line, "processor", 9) == 0) {
            threads++;
        }
    }
    fclose(f);
    if (model[0]) {
        snprintf(out, sz, "%s (%d Threads)", model, threads > 0 ? threads : 1);
    }
}

void novaos_detect_ram(char *out, size_t sz) {
    snprintf(out, sz, "4.0 GB");
    FILE *f = fopen("/proc/meminfo", "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        long kb = 0;
        if (sscanf(line, "MemTotal: %ld kB", &kb) == 1) {
            snprintf(out, sz, "%.1f GB", (double)kb / (1024.0 * 1024.0));
            break;
        }
    }
    fclose(f);
}

void novaos_detect_gpu(char *out, size_t sz) {
    snprintf(out, sz, "Standard X11 Display Adapter");
    /* 1. Native sysfs PCI VGA scan (works with zero external packages) */
    GDir *d = g_dir_open("/sys/bus/pci/devices", 0, NULL);
    if (d) {
        const char *ent;
        while ((ent = g_dir_read_name(d)) != NULL) {
            char cp[256], vp[256];
            snprintf(cp, sizeof(cp), "/sys/bus/pci/devices/%s/class", ent);
            gchar *cls = NULL;
            if (g_file_get_contents(cp, &cls, NULL, NULL) && cls) {
                bool is_vga = (strncmp(cls, "0x03", 4) == 0);
                g_free(cls);
                if (!is_vga) continue;
                snprintf(vp, sizeof(vp), "/sys/bus/pci/devices/%s/vendor", ent);
                gchar *vend = NULL;
                if (g_file_get_contents(vp, &vend, NULL, NULL) && vend) {
                    if (strstr(vend, "80ee")) { snprintf(out, sz, "VirtualBox Graphics Adapter (VBoxVGA)"); g_free(vend); g_dir_close(d); return; }
                    if (strstr(vend, "1234")) { snprintf(out, sz, "QEMU Standard VGA (Bochs DRM)"); g_free(vend); g_dir_close(d); return; }
                    if (strstr(vend, "15ad")) { snprintf(out, sz, "VMware SVGA II Graphics"); g_free(vend); g_dir_close(d); return; }
                    if (strstr(vend, "8086")) { snprintf(out, sz, "Intel Integrated Graphics"); g_free(vend); g_dir_close(d); return; }
                    if (strstr(vend, "10de")) { snprintf(out, sz, "NVIDIA Graphics Adapter"); g_free(vend); g_dir_close(d); return; }
                    if (strstr(vend, "1002")) { snprintf(out, sz, "AMD Radeon Graphics"); g_free(vend); g_dir_close(d); return; }
                    g_free(vend);
                }
            }
        }
        g_dir_close(d);
    }
    /* 2. Fallback to lspci if present */
    FILE *p = popen("lspci 2>/dev/null", "r");
    if (!p) return;
    char line[512];
    while (fgets(line, sizeof(line), p)) {
        if (strcasestr(line, "vga") || strcasestr(line, "3d") || strcasestr(line, "display")) {
            char *col = strstr(line, ": ");
            if (col) {
                col += 2;
                char *c2 = strstr(col, ": ");
                if (c2) col = c2 + 2;
                g_strstrip(col);
                snprintf(out, sz, "%s", col);
                break;
            }
        }
    }
    pclose(p);
}

int novaos_get_display_modes(char *out_name, size_t osz, char *cur_mode, size_t csz,
                             char *best_mode, size_t bsz, NovaDisplayMode *modes, int max_modes) {
    snprintf(out_name, osz, "VGA-1");
    snprintf(cur_mode, csz, "1920x1080");
    snprintf(best_mode, bsz, "1920x1080");
    FILE *p = popen("xrandr --query 2>/dev/null", "r");
    if (!p) return 0;

    char line[512];
    bool in_conn = false;
    int count = 0;
    long best_pref_area = -1, best_fit_area = -1, best_any_area = -1;
    char pref_m[32] = {0}, fit_m[32] = {0}, any_m[32] = {0};

    while (fgets(line, sizeof(line), p)) {
        if (line[0] != ' ' && line[0] != '\t') {
            if (strstr(line, " connected")) {
                in_conn = true;
                char oname[64] = {0};
                if (sscanf(line, "%63s", oname) == 1) snprintf(out_name, osz, "%s", oname);
            } else {
                if (in_conn && count > 0) break;
                in_conn = false;
            }
            continue;
        }
        if (!in_conn) continue;
        char m[32] = {0};
        int w = 0, h = 0;
        if (sscanf(line, " %31s", m) == 1 && sscanf(m, "%dx%d", &w, &h) == 2 && w >= 640 && h >= 480) {
            bool is_cur = (strchr(line, '*') != NULL);
            bool is_pref = (strchr(line, '+') != NULL);
            if (is_cur) snprintf(cur_mode, csz, "%s", m);
            bool dup = false;
            for (int i = 0; i < count; i++) {
                if (strcmp(modes[i].mode, m) == 0) { dup = true; break; }
            }
            if (!dup && count < max_modes) {
                snprintf(modes[count].mode, sizeof(modes[count].mode), "%s", m);
                modes[count].width = w;
                modes[count].height = h;
                modes[count].preferred = is_pref;
                count++;
            }
            long area = (long)w * (long)h;
            if (is_pref && w >= 1600 && h >= 720 && area > best_pref_area) {
                best_pref_area = area;
                snprintf(pref_m, sizeof(pref_m), "%s", m);
            }
            if (w <= 1920 && h <= 1200 && area > best_fit_area) {
                best_fit_area = area;
                snprintf(fit_m, sizeof(fit_m), "%s", m);
            }
            if (area > best_any_area) {
                best_any_area = area;
                snprintf(any_m, sizeof(any_m), "%s", m);
            }
        }
    }
    pclose(p);
    if (pref_m[0]) snprintf(best_mode, bsz, "%s", pref_m);
    else if (fit_m[0]) snprintf(best_mode, bsz, "%s", fit_m);
    else if (any_m[0]) snprintf(best_mode, bsz, "%s", any_m);
    return count;
}

bool novaos_apply_display_mode(const char *mode, bool auto_fit, char *applied_out, size_t asz) {
    char out_name[64], cur[32], best[32];
    NovaDisplayMode modes[64];
    int n = novaos_get_display_modes(out_name, sizeof(out_name), cur, sizeof(cur), best, sizeof(best), modes, 64);
    const char *tgt = (auto_fit || !mode || !*mode) ? best : mode;
    if (n <= 0) {
        if (applied_out) snprintf(applied_out, asz, "%s", tgt);
        return false;
    }
    char cmd[256];
    snprintf(cmd, sizeof(cmd), "xrandr --output %s --mode %s 2>/dev/null", out_name, tgt);
    int rc = system(cmd);
    if (applied_out) snprintf(applied_out, asz, "%s", tgt);
    return rc == 0;
}

/* libcurl HTTP helpers */
typedef struct { char *buf; size_t len; size_t cap; } CurlMem;

static size_t write_mem_cb(void *ptr, size_t size, size_t nmemb, void *userdata) {
    CurlMem *m = (CurlMem *)userdata;
    size_t add = size * nmemb;
    if (m->len + add + 1 >= m->cap) {
        size_t nc = (m->cap ? m->cap * 2 : 4096);
        while (nc <= m->len + add + 1) nc *= 2;
        char *tmp = realloc(m->buf, nc);
        if (!tmp) return 0;
        m->buf = tmp;
        m->cap = nc;
    }
    memcpy(m->buf + m->len, ptr, add);
    m->len += add;
    m->buf[m->len] = '\0';
    return add;
}

bool novaos_http_get(const char *url, NovaHttpResp *resp, int timeout_sec) {
    memset(resp, 0, sizeof(*resp));
    CURL *c = curl_easy_init();
    if (!c) { snprintf(resp->error, sizeof(resp->error), "curl init failed"); return false; }
    CurlMem m = { malloc(4096), 0, 4096 };
    if (m.buf) m.buf[0] = '\0';
    struct curl_slist *hdrs = curl_slist_append(NULL, "Accept: application/vnd.github+json");
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, hdrs);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "NovaOS-Updater/27400");
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, (long)(timeout_sec > 0 ? timeout_sec : 10));
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, write_mem_cb);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &m);
    curl_easy_setopt(c, CURLOPT_IPRESOLVE, CURL_IPRESOLVE_V4);
    CURLcode res = curl_easy_perform(c);
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &resp->http_code);
    if (res != CURLE_OK) {
        snprintf(resp->error, sizeof(resp->error), "%s", curl_easy_strerror(res));
        free(m.buf);
        curl_slist_free_all(hdrs);
        curl_easy_cleanup(c);
        return false;
    }
    resp->data = m.buf;
    resp->len = m.len;
    curl_slist_free_all(hdrs);
    curl_easy_cleanup(c);
    return resp->http_code >= 200 && resp->http_code < 400;
}

void novaos_http_free(NovaHttpResp *resp) {
    if (resp && resp->data) {
        free(resp->data);
        resp->data = NULL;
        resp->len = 0;
    }
}

typedef struct { NovaProgressCb cb; void *ud; } CurlProg;
static int xfer_cb(void *p, curl_off_t dltotal, curl_off_t dlnow, curl_off_t ultotal, curl_off_t ulnow) {
    (void)ultotal; (void)ulnow;
    CurlProg *cp = (CurlProg *)p;
    if (cp && cp->cb) cp->cb((double)dlnow, (double)dltotal, cp->ud);
    return 0;
}

bool novaos_http_download(const char *url, const char *dest_path, NovaProgressCb cb, void *userdata, char *err_out, size_t esz) {
    FILE *fp = fopen(dest_path, "wb");
    if (!fp) { snprintf(err_out, esz, "Cannot write %s", dest_path); return false; }
    CURL *c = curl_easy_init();
    if (!c) { fclose(fp); snprintf(err_out, esz, "curl init failed"); return false; }
    CurlProg cp = { cb, userdata };
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "NovaOS-Updater/27400");
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 60L);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, fp);
    curl_easy_setopt(c, CURLOPT_IPRESOLVE, CURL_IPRESOLVE_V4);
    if (cb) {
        curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, xfer_cb);
        curl_easy_setopt(c, CURLOPT_XFERINFODATA, &cp);
    }
    CURLcode res = curl_easy_perform(c);
    long code = 0;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
    curl_easy_cleanup(c);
    fclose(fp);
    if (res != CURLE_OK || code < 200 || code >= 400) {
        snprintf(err_out, esz, "%s (HTTP %ld)", curl_easy_strerror(res), code);
        unlink(dest_path);
        return false;
    }
    return true;
}

/* Native GTK3 UI Theme + Rounded Shape + Segoe Boot Spinner */
static GtkCssProvider *g_theme_prov = NULL;

void novaos_ui_load_segoe_font(void) {
    static bool loaded = false;
    if (loaded) return;
    loaded = true;
    char p[512];
    novaos_asset_path(p, sizeof(p), "segoe_slboot.ttf");
    if (g_file_test(p, G_FILE_TEST_EXISTS)) {
        FcConfigAppFontAddFile(NULL, (const FcChar8 *)p);
    } else if (g_file_test("/usr/share/fonts/truetype/novaos/segoe_slboot.ttf", G_FILE_TEST_EXISTS)) {
        FcConfigAppFontAddFile(NULL, (const FcChar8 *)"/usr/share/fonts/truetype/novaos/segoe_slboot.ttf");
    }
}

void novaos_ui_init_theme(const NovaState *st) {
    novaos_ui_load_segoe_font();
    bool dark = (st && strcmp(st->theme, "dark") == 0);
    const char *win_bg = dark ? "#0B1220" : "#FFFFFF";
    const char *win_fg = dark ? "#F1F5F9" : "#0F172A";
    const char *tb_bg  = dark ? "#16447D" : "#5CB3FF";
    const char *tb_fg  = dark ? "#FFFFFF" : "#000000";
    const char *tb_div = dark ? "#2A6EC9" : "#2D93EC";
    const char *sb_bg  = dark ? "#111D33" : "#F3F4F6";
    const char *card_bg = dark ? "rgba(30,41,59,0.75)" : "#F1F5F9";
    const char *font_fam = (st && st->system_font[0]) ? st->system_font : "Segoe UI";

    char css[4096];
    snprintf(css, sizeof(css),
        "* { font-family: '%s', 'Noto Sans', sans-serif; }\n"
        ".nova-win { background: %s; color: %s; border-radius: 20px 20px 14px 14px; border: 1px solid rgba(15,23,42,0.22); }\n"
        ".nova-win.maximized { border-radius: 0; border: none; }\n"
        ".nova-tb { background: %s; color: %s; min-height: 46px; border-radius: 20px 20px 0 0; }\n"
        ".nova-win.maximized .nova-tb { border-radius: 0; }\n"
        ".nova-tb-title { font-size: 15px; font-weight: bold; color: %s; }\n"
        ".nova-ctrl-btn { min-width: 46px; min-height: 46px; border: none; border-left: 2px solid %s; background: transparent; color: %s; font-size: 18px; border-radius: 0; padding: 0 4px; box-shadow: none; }\n"
        ".nova-ctrl-btn:hover { background: rgba(255,255,255,0.28); }\n"
        ".nova-ctrl-close { border-top-right-radius: 20px; }\n"
        ".nova-win.maximized .nova-ctrl-close { border-top-right-radius: 0; }\n"
        ".nova-ctrl-close:hover { background: #EF4444; color: #FFFFFF; }\n"
        ".nova-sidebar { background: %s; border-right: 1px solid rgba(148,163,184,0.35); }\n"
        ".nova-sidebar-btn { border: none; background: transparent; color: %s; font-size: 17px; font-weight: bold; padding: 12px 16px; border-radius: 0; }\n"
        ".nova-sidebar-btn.active { background: rgba(59,130,246,0.22); }\n"
        ".nova-card { background: %s; border-radius: 12px; padding: 14px; border: 1px solid rgba(148,163,184,0.3); }\n"
        ".nova-btn-primary { background: #2563EB; color: #FFFFFF; border-radius: 8px; padding: 8px 16px; font-weight: bold; border: none; }\n"
        ".nova-btn-primary:hover { background: #1D4ED8; }\n"
        ".nova-btn-secondary { background: transparent; color: %s; border: 1px solid #94A3B8; border-radius: 8px; padding: 8px 14px; }\n"
        ".nova-toast { background: %s; color: %s; border: 2px solid #2563EB; border-radius: 14px; }\n",
        font_fam, win_bg, win_fg, tb_bg, tb_fg, tb_fg, tb_div, tb_fg,
        sb_bg, win_fg, card_bg, win_fg, win_bg, win_fg
    );
    if (!g_theme_prov) {
        g_theme_prov = gtk_css_provider_new();
        gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),
            GTK_STYLE_PROVIDER(g_theme_prov), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    }
    gtk_css_provider_load_from_data(g_theme_prov, css, -1, NULL);
}

static void build_rounded_rect_path(cairo_t *cr, double w, double h, double tr, double br) {
    cairo_new_sub_path(cr);
    cairo_arc(cr, w - tr, tr, tr, -G_PI / 2.0, 0);
    cairo_arc(cr, w - br, h - br, br, 0, G_PI / 2.0);
    cairo_arc(cr, br, h - br, br, G_PI / 2.0, G_PI);
    cairo_arc(cr, tr, tr, tr, G_PI, 3.0 * G_PI / 2.0);
    cairo_close_path(cr);
}

void novaos_apply_rounded_shape(GtkWidget *win, int top_r, int bot_r) {
    GdkWindow *gw = gtk_widget_get_window(win);
    if (!gw) return;
    int w = gtk_widget_get_allocated_width(win);
    int h = gtk_widget_get_allocated_height(win);
    if (w <= 0 || h <= 0) return;
    if (top_r <= 0 && bot_r <= 0) {
        gdk_window_shape_combine_region(gw, NULL, 0, 0);
        return;
    }
    cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_A1, w, h);
    cairo_t *cr = cairo_create(surf);
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_rgba(cr, 1, 1, 1, 1);
    build_rounded_rect_path(cr, w, h, (double)top_r, (double)bot_r);
    cairo_fill(cr);
    cairo_destroy(cr);
    cairo_region_t *reg = gdk_cairo_region_create_from_surface(surf);
    gdk_window_shape_combine_region(gw, reg, 0, 0);
    cairo_region_destroy(reg);
    cairo_surface_destroy(surf);
}

typedef struct {
    GtkWidget *win;
    bool maximized;
    int top_r;
    int bot_r;
} NovaWinData;

static void on_win_size_alloc(GtkWidget *w, GdkRectangle *alloc, gpointer data) {
    (void)alloc;
    NovaWinData *wd = (NovaWinData *)data;
    if (wd->maximized) novaos_apply_rounded_shape(w, 0, 0);
    else novaos_apply_rounded_shape(w, wd->top_r, wd->bot_r);
}

static gboolean on_tb_press(GtkWidget *w, GdkEventButton *ev, gpointer data) {
    (void)w;
    NovaWinData *wd = (NovaWinData *)data;
    if (ev->type == GDK_2BUTTON_PRESS && ev->button == 1) {
        GtkStyleContext *sc = gtk_widget_get_style_context(wd->win);
        if (wd->maximized) {
            wd->maximized = false;
            gtk_style_context_remove_class(sc, "maximized");
            gtk_window_unmaximize(GTK_WINDOW(wd->win));
        } else {
            wd->maximized = true;
            gtk_style_context_add_class(sc, "maximized");
            gtk_window_maximize(GTK_WINDOW(wd->win));
        }
        return TRUE;
    }
    if (ev->button == 1 && !wd->maximized) {
        gtk_window_begin_move_drag(GTK_WINDOW(wd->win), (gint)ev->button,
                                   (gint)ev->x_root, (gint)ev->y_root, ev->time);
        return TRUE;
    }
    return FALSE;
}

static void on_min_click(GtkButton *b, gpointer data) {
    (void)b;
    NovaWinData *wd = (NovaWinData *)data;
    gtk_window_iconify(GTK_WINDOW(wd->win));
}

static void on_max_click(GtkButton *b, gpointer data) {
    (void)b;
    NovaWinData *wd = (NovaWinData *)data;
    GtkStyleContext *sc = gtk_widget_get_style_context(wd->win);
    if (wd->maximized) {
        wd->maximized = false;
        gtk_style_context_remove_class(sc, "maximized");
        gtk_window_unmaximize(GTK_WINDOW(wd->win));
    } else {
        wd->maximized = true;
        gtk_style_context_add_class(sc, "maximized");
        gtk_window_maximize(GTK_WINDOW(wd->win));
    }
}

static void on_cls_click(GtkButton *b, gpointer data) {
    (void)b;
    NovaWinData *wd = (NovaWinData *)data;
    gtk_window_close(GTK_WINDOW(wd->win));
}

GtkWidget *novaos_create_window(const char *title, int width, int height, const NovaState *st,
                                GtkWidget **body_box_out, GtkWidget **title_lbl_out) {
    novaos_ui_init_theme(st);
    GtkWidget *win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(win), title ? title : "Nova OS");
    gtk_window_set_decorated(GTK_WINDOW(win), FALSE);
    GdkScreen *scr = gtk_widget_get_screen(win);
    if (scr) {
        int sw = gdk_screen_get_width(scr);
        int sh = gdk_screen_get_height(scr);
        if (width > sw - 20) width = sw - 20;
        if (height > sh - 60) height = sh - 60;
    }
    gtk_window_set_default_size(GTK_WINDOW(win), width, height);
    gtk_window_set_position(GTK_WINDOW(win), GTK_WIN_POS_CENTER);
    gtk_style_context_add_class(gtk_widget_get_style_context(win), "nova-win");

    GdkVisual *vis = scr ? gdk_screen_get_rgba_visual(scr) : NULL;
    if (vis) gtk_widget_set_visual(win, vis);

    NovaWinData *wd = g_new0(NovaWinData, 1);
    wd->win = win;
    wd->top_r = 20;
    wd->bot_r = 14;
    g_object_set_data_full(G_OBJECT(win), "nova-wd", wd, g_free);
    g_signal_connect(win, "size-allocate", G_CALLBACK(on_win_size_alloc), wd);

    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(win), vbox);

    GtkWidget *tb = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(tb), "nova-tb");

    GtkWidget *ev = gtk_event_box_new();
    gtk_widget_add_events(ev, GDK_BUTTON_PRESS_MASK);
    g_signal_connect(ev, "button-press-event", G_CALLBACK(on_tb_press), wd);
    GtkWidget *lbl = gtk_label_new(title ? title : "Nova OS");
    gtk_style_context_add_class(gtk_widget_get_style_context(lbl), "nova-tb-title");
    gtk_widget_set_halign(lbl, GTK_ALIGN_CENTER);
    gtk_container_add(GTK_CONTAINER(ev), lbl);
    gtk_box_pack_start(GTK_BOX(tb), ev, TRUE, TRUE, 8);

    GtkWidget *b_min = gtk_button_new_with_label("—");
    GtkWidget *b_max = gtk_button_new_with_label("❐");
    GtkWidget *b_cls = gtk_button_new_with_label("✕");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_min), "nova-ctrl-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_max), "nova-ctrl-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_cls), "nova-ctrl-btn");
    gtk_style_context_add_class(gtk_widget_get_style_context(b_cls), "nova-ctrl-close");
    g_signal_connect(b_min, "clicked", G_CALLBACK(on_min_click), wd);
    g_signal_connect(b_max, "clicked", G_CALLBACK(on_max_click), wd);
    g_signal_connect(b_cls, "clicked", G_CALLBACK(on_cls_click), wd);
    gtk_box_pack_end(GTK_BOX(tb), b_cls, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(tb), b_max, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(tb), b_min, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(vbox), tb, FALSE, FALSE, 0);

    GtkWidget *body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_pack_start(GTK_BOX(vbox), body, TRUE, TRUE, 0);
    if (body_box_out) *body_box_out = body;
    if (title_lbl_out) *title_lbl_out = lbl;
    return win;
}

typedef struct {
    guint frame;
    gunichar first;
    guint count;
    int font_px;
    PangoFontDescription *desc;
    guint timer_id;
} SpinnerData;

static void free_spin_data(gpointer p) {
    SpinnerData *sd = (SpinnerData *)p;
    if (sd->timer_id) g_source_remove(sd->timer_id);
    if (sd->desc) pango_font_description_free(sd->desc);
    g_free(sd);
}

static gboolean on_spin_draw(GtkWidget *w, cairo_t *cr, gpointer data) {
    SpinnerData *sd = (SpinnerData *)data;
    GtkAllocation a;
    gtk_widget_get_allocation(w, &a);
    gchar utf8[8] = {0};
    gint ulen = g_unichar_to_utf8(sd->first + (sd->frame % sd->count), utf8);
    utf8[ulen] = '\0';
    PangoLayout *lay = pango_cairo_create_layout(cr);
    pango_layout_set_font_description(lay, sd->desc);
    pango_layout_set_text(lay, utf8, ulen);
    int pw = 0, ph = 0;
    pango_layout_get_pixel_size(lay, &pw, &ph);
    GdkRGBA col = {1, 1, 1, 1};
    gtk_style_context_get_color(gtk_widget_get_style_context(w), GTK_STATE_FLAG_NORMAL, &col);
    gdk_cairo_set_source_rgba(cr, &col);
    cairo_move_to(cr, (a.width - pw) / 2.0, (a.height - ph) / 2.0);
    pango_cairo_show_layout(cr, lay);
    g_object_unref(lay);
    return FALSE;
}

static gboolean on_spin_tick(gpointer w) {
    if (!GTK_IS_WIDGET(w)) return FALSE;
    SpinnerData *sd = (SpinnerData *)g_object_get_data(G_OBJECT(w), "spin-data");
    if (!sd) return FALSE;
    if (gtk_widget_is_visible(GTK_WIDGET(w))) {
        sd->frame = (sd->frame + 1) % sd->count;
        gtk_widget_queue_draw(GTK_WIDGET(w));
    }
    return TRUE;
}

GtkWidget *novaos_create_spinner(const NovaState *st, int font_px) {
    novaos_ui_load_segoe_font();
    SpinnerData *sd = g_new0(SpinnerData, 1);
    bool use_old = (st && strstr(st->boot_spinner, "old") != NULL);
    sd->first = use_old ? 0xE052 : 0xE100;
    sd->count = use_old ? 122 : 119;
    sd->font_px = font_px > 0 ? font_px : 26;
    char fstr[64];
    snprintf(fstr, sizeof(fstr), "Segoe Boot Semilight %dpx", sd->font_px);
    sd->desc = pango_font_description_from_string(fstr);

    GtkWidget *da = gtk_drawing_area_new();
    int box = sd->font_px * 2;
    gtk_widget_set_size_request(da, box, box);
    g_object_set_data_full(G_OBJECT(da), "spin-data", sd, free_spin_data);
    g_signal_connect(da, "draw", G_CALLBACK(on_spin_draw), sd);
    sd->timer_id = g_timeout_add(45, on_spin_tick, da);
    return da;
}

GdkPixbuf *novaos_load_app_icon(const char *app_id, int size_px) {
    char p[512];
    char rel[128];
    snprintf(rel, sizeof(rel), "icons/%s.svg", app_id ? app_id : "settings");
    novaos_asset_path(p, sizeof(p), rel);
    if (g_file_test(p, G_FILE_TEST_EXISTS)) {
        return gdk_pixbuf_new_from_file_at_size(p, size_px, size_px, NULL);
    }
    novaos_asset_path(p, sizeof(p), "nova_n_transparent.png");
    return gdk_pixbuf_new_from_file_at_size(p, size_px, size_px, NULL);
}

static const NovaSetupStrings SETUP_EN = {
    "Language to install:", "Install Now", "Try Live Desktop",
    "Activate Nova OS", "Enter the product key from your disc sleeve, or continue with Quick Install.",
    "I don't have a product key", "Select the edition of Nova OS you want to install",
    "Where do you want to install Nova OS?", "Next", "Back", "Installing Nova OS"
};
static const NovaSetupStrings SETUP_ES = {
    "Idioma que va a instalar:", "Instalar ahora", "Probar escritorio en vivo",
    "Activar Nova OS", "Escribe la clave de producto del disco o continúa con Instalación rápida.",
    "No tengo clave de producto", "Selecciona la edición de Nova OS que quieres instalar",
    "¿Dónde quieres instalar Nova OS?", "Siguiente", "Atrás", "Instalando Nova OS"
};
static const NovaSetupStrings SETUP_IT = {
    "Lingua da installare:", "Installa ora", "Prova desktop Live",
    "Attiva Nova OS", "Inserisci il Product Key oppure continua con l'Installazione rapida.",
    "Non ho un codice Product Key", "Seleziona l'edizione di Nova OS da installare",
    "Dove vuoi installare Nova OS?", "Avanti", "Indietro", "Installazione di Nova OS"
};

const NovaSetupStrings *novaos_setup_i18n(const char *lang) {
    if (lang && strncmp(lang, "es", 2) == 0) return &SETUP_ES;
    if (lang && strncmp(lang, "it", 2) == 0) return &SETUP_IT;
    return &SETUP_EN;
}

const char *novaos_tr(const NovaState *st, const char *key) {
    return novaos_i18n_tr(st ? st->language : "en-US", key);
}

const char *novaos_app_name(const NovaState *st, const char *app_id, const char *fallback) {
    return novaos_i18n_app_label(st ? st->language : "en-US", app_id, fallback);
}

void novaos_apply_keyboard(const char *k1, const char *k2) {
    const char *p1 = (k1 && *k1) ? k1 : "us";
    char cmd[320];
    if (k2 && *k2 && strcmp(k2, "none") != 0 && strcmp(k2, p1) != 0) {
        snprintf(cmd, sizeof(cmd),
                 "setxkbmap -layout %s,%s -option \"\" -option grp:alt_shift_toggle >/tmp/novaos_kb.log 2>&1",
                 p1, k2);
    } else {
        snprintf(cmd, sizeof(cmd),
                 "setxkbmap -layout %s -option \"\" >/tmp/novaos_kb.log 2>&1",
                 p1);
    }
    char *argv[] = {"/bin/sh", "-c", cmd, NULL};
    g_spawn_async(NULL, argv, NULL, G_SPAWN_DEFAULT, NULL, NULL, NULL, NULL);
}
