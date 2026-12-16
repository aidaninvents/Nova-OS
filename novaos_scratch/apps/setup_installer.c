#include "nova_ui.h"
#include "nova_disk.h"
#include "nova_fat32.h"
#include "nova_media.h"
#include "nova_nosp.h"
#include "nova_iso.h"

/* Multiboot2 BootPack module structure written at ISO /boot/bootpack.bin:
 *   magic[8] = "NVBP275\0"
 *   uint32_t mbr_sz, stage2_sz, efi_sz, kernel_sz
 *   followed sequentially by raw bytes of mbr.bin, stage2.bin, bootx64.efi, novaos.elf
 */
typedef struct __attribute__((packed)) {
    char     magic[8];
    uint32_t mbr_sz;
    uint32_t stage2_sz;
    uint32_t efi_sz;
    uint32_t kernel_sz;
} BootPackHdr;

typedef struct {
    char     name[64];
    uint8_t *data;
    size_t   len;
} StagedNospApp;

static const char *LANG_NAMES[5] = {
    "English (United States)", "Italiano (Italia)", "Español (España)",
    "Français (France)", "Deutsch (Deutschland)"
};
static const char *LANG_CODES[5] = { "en-US", "it-IT", "es-ES", "fr-FR", "de-DE" };
static const char *KB_NAMES[6] = {
    "None (Single layout)", "US - English (QWERTY)", "IT - Italiano (QWERTY)",
    "ES - Español (QWERTY)", "FR - Français (AZERTY)", "DE - Deutsch (QWERTZ)"
};
static const char *KB_CODES[6] = { "", "us", "it", "es", "fr", "de" };

static bool setup_load_bootpack(const NovaBootInfo *bi, bool in_os_mode,
                                  uint8_t **buf_out, uint64_t *sz_out, bool *need_free) {
    *buf_out = NULL;
    *sz_out = 0;
    *need_free = false;
    if (in_os_mode && iso_is_mounted()) {
        uint8_t *bp = NULL; size_t bps = 0;
        if (iso_mount_read_file("/boot/bootpack.bin", &bp, &bps) && bp && bps >= sizeof(BootPackHdr)) {
            *buf_out = bp; *sz_out = bps; *need_free = true;
            return true;
        }
        free(bp);
    }
    if (in_os_mode) {
        uint8_t *bp = NULL; size_t bps = 0;
        if (media_read_file(MEDIA_DVD, "\\boot\\bootpack.bin", &bp, &bps) && bp && bps >= sizeof(BootPackHdr)) {
            *buf_out = bp; *sz_out = bps; *need_free = true;
            return true;
        }
        free(bp);
    }
    if (bi && bi->initrd_addr && bi->initrd_size >= sizeof(BootPackHdr)) {
        *buf_out = (uint8_t *)(uintptr_t)bi->initrd_addr;
        *sz_out = bi->initrd_size;
        *need_free = false;
        return true;
    }
    if (iso_is_mounted()) {
        uint8_t *bp = NULL; size_t bps = 0;
        if (iso_mount_read_file("/boot/bootpack.bin", &bp, &bps) && bp && bps >= sizeof(BootPackHdr)) {
            *buf_out = bp; *sz_out = bps; *need_free = true;
            return true;
        }
        free(bp);
    }
    {
        uint8_t *bp = NULL; size_t bps = 0;
        if (media_read_file(MEDIA_DVD, "\\boot\\bootpack.bin", &bp, &bps) && bp && bps >= sizeof(BootPackHdr)) {
            *buf_out = bp; *sz_out = bps; *need_free = true;
            return true;
        }
        free(bp);
    }
    return false;
}

static int setup_preload_apps(bool in_os_mode, StagedNospApp *out, int max_n) {
    int cnt = 0;
    NovaMediaFile afs[32];
    bool use_iso = (in_os_mode && iso_is_mounted());
    int acnt = use_iso ? iso_mount_list_dir("/apps", afs, 32)
                       : media_list_dir(MEDIA_DVD, "\\apps", afs, 32);
    for (int i = 0; i < acnt && cnt < max_n; i++) {
        if (afs[i].is_dir) continue;
        uint8_t *np = NULL; size_t nl = 0;
        bool ok = use_iso ? iso_mount_read_file(afs[i].path, &np, &nl)
                          : media_read_file(MEDIA_DVD, afs[i].path, &np, &nl);
        if (ok && np && nl > sizeof(Nosp275Hdr)) {
            snprintf(out[cnt].name, sizeof(out[cnt].name), "%s", afs[i].name);
            out[cnt].data = np;
            out[cnt].len = nl;
            cnt++;
        } else {
            free(np);
        }
    }
    /* Check /setup.nosp if not present under /apps */
    bool has_setup = false;
    for (int i = 0; i < cnt; i++) {
        if (strcasecmp(out[i].name, "Setup.NOSP") == 0) { has_setup = true; break; }
    }
    if (!has_setup && cnt < max_n) {
        uint8_t *sp = NULL; size_t sl = 0;
        bool ok = use_iso ? iso_mount_read_file("/setup.nosp", &sp, &sl)
                          : media_read_file(MEDIA_DVD, "\\setup.nosp", &sp, &sl);
        if (ok && sp && sl > sizeof(Nosp275Hdr)) {
            snprintf(out[cnt].name, sizeof(out[cnt].name), "Setup.NOSP");
            out[cnt].data = sp;
            out[cnt].len = sl;
            cnt++;
        } else {
            free(sp);
        }
    }
    /* Fallback \patches\Chrome.NOSP */
    if (!use_iso && cnt < max_n) {
        bool has_ch = false;
        for (int i = 0; i < cnt; i++) {
            if (strcasecmp(out[i].name, "Chrome.NOSP") == 0) { has_ch = true; break; }
        }
        if (!has_ch) {
            uint8_t *cp = NULL; size_t cl = 0;
            if (media_read_file(MEDIA_DVD, "\\patches\\Chrome.NOSP", &cp, &cl) && cp && cl > sizeof(Nosp275Hdr)) {
                snprintf(out[cnt].name, sizeof(out[cnt].name), "Chrome.NOSP");
                out[cnt].data = cp;
                out[cnt].len = cl;
                cnt++;
            } else {
                free(cp);
            }
        }
    }
    /* Pre-load offline 1000-driver bundle (500 Ethernet + 500 Wi-Fi) so install/upgrade works 100% offline */
    if (cnt < max_n) {
        uint8_t *dp = NULL; size_t dl = 0;
        bool ok = use_iso ? iso_mount_read_file("/drivers/NovaDrivers1000.pak", &dp, &dl)
                          : media_read_file(MEDIA_DVD, "\\drivers\\NovaDrivers1000.pak", &dp, &dl);
        if (ok && dp && dl > 16) {
            snprintf(out[cnt].name, sizeof(out[cnt].name), "NovaDrivers1000.pak");
            out[cnt].data = dp;
            out[cnt].len = dl;
            cnt++;
        } else {
            free(dp);
        }
    }
    return cnt;
}

static void setup_commit_apps(StagedNospApp *apps, int cnt) {
    vfs_mkdir_p("C:\\Packages");
    vfs_mkdir_p("C:\\Drivers");
    vfs_mkdir_p("C:\\Apps");
    for (int i = 0; i < cnt; i++) {
        if (strcasecmp(apps[i].name, "NovaDrivers1000.pak") == 0) {
            vfs_write_file("C:\\Drivers\\NovaDrivers1000.pak", apps[i].data, apps[i].len);
            free(apps[i].data);
            apps[i].data = NULL;
            continue;
        }
        char pdst[160], aid[32] = {0}, err[96] = {0};
        snprintf(pdst, sizeof(pdst), "C:\\Packages\\%s", apps[i].name);
        vfs_write_file(pdst, apps[i].data, apps[i].len);
        if (strcasecmp(apps[i].name, "Chrome.NOSP") == 0 ||
            strcasecmp(apps[i].name, "Terminal.NOSP") == 0 ||
            strcasecmp(apps[i].name, "Setup.NOSP") == 0) {
            if (nosp_unpack_to_apps(apps[i].data, apps[i].len, aid, sizeof(aid), err, sizeof(err))) {
                state_add_app(&g_state, aid);
            }
        }
        free(apps[i].data);
        apps[i].data = NULL;
    }
}

static void setup_write_bootpack_files(int target_disk, const uint8_t *pack, uint64_t pack_sz) {
    if (pack && pack_sz >= sizeof(BootPackHdr) && memcmp(pack, "NVBP275", 7) == 0) {
        const BootPackHdr *h = (const BootPackHdr *)pack;
        const uint8_t *p = pack + sizeof(BootPackHdr);
        const uint8_t *mbr = p; p += h->mbr_sz;
        const uint8_t *st2 = p; p += h->stage2_sz;
        const uint8_t *efi = p; p += h->efi_sz;
        const uint8_t *krn = p;

        serial_printf("[INSTALL] BootPack mbr=%u st2=%u efi=%u krn=%u\n",
                      h->mbr_sz, h->stage2_sz, h->efi_sz, h->kernel_sz);
        if (h->mbr_sz == 512 && h->stage2_sz > 0) {
            bool rb = fat32_write_raw_boot(target_disk, mbr, st2, h->stage2_sz);
            serial_printf("[INSTALL] raw_boot ok=%d\n", rb);
        }
        gfx_draw_boot_splash(is_103_ui(), 55, "Writing /BOOT/NOVAOS.ELF onto FAT32 partition...", NULL);
        gfx_present();
        if (h->kernel_sz > 0) {
            bool wk = vfs_write_file("C:\\BOOT\\NOVAOS.ELF", krn, h->kernel_sz);
            serial_printf("[INSTALL] NOVAOS.ELF write ok=%d\n", wk);
        }
        if (h->efi_sz > 0) {
            bool we = vfs_write_file("C:\\EFI\\BOOT\\BOOTX64.EFI", efi, h->efi_sz);
            serial_printf("[INSTALL] BOOTX64.EFI write ok=%d\n", we);
        }
    }
}

static void setup_set_build_identity(NovaState *st) {
#if NOVA_TARGET_103
    snprintf(st->build, sizeof(st->build), "%s", NOVA_BUILD_STR[0] ? NOVA_BUILD_STR : "1.03.5000.2");
    snprintf(st->version_label, sizeof(st->version_label), "NovaOS %s (Bugfix LTS)", st->build);
    snprintf(st->update_channel, sizeof(st->update_channel), "LTS");
    st->beta_enrolled = false;
#else
    snprintf(st->build, sizeof(st->build), "%d", NOVA_BUILD_NUM);
    if (NOVA_BETA_NUM >= 9) {
        snprintf(st->version_label, sizeof(st->version_label), "Nova OS 2.00 Final Beta (Build %d)", NOVA_BUILD_NUM);
    } else {
        snprintf(st->version_label, sizeof(st->version_label), "Nova OS 2.00 Beta %d (Build %d)", NOVA_BETA_NUM, NOVA_BUILD_NUM);
    }
    snprintf(st->update_channel, sizeof(st->update_channel), "SR");
    st->beta_enrolled = true;
#endif
}

static void copy_pack_to_fat32_part(const NovaBootInfo *bi, int target_disk,
                                     int part_slot, uint64_t part_lba, uint64_t part_secs,
                                     bool *done_flag, int *pct_out, char *msg_out, bool in_os_mode) {
    (void)done_flag;
    /* Pre-load BootPack + NOSP packages into RAM before formatting/remounting */
    uint8_t *pack = NULL; uint64_t pack_sz = 0; bool free_pack = false;
    setup_load_bootpack(bi, in_os_mode, &pack, &pack_sz, &free_pack);
    StagedNospApp apps[32];
    memset(apps, 0, sizeof(apps));
    int app_cnt = setup_preload_apps(in_os_mode, apps, 32);

    *pct_out = 10;
    snprintf(msg_out, 128, "Formatting %s (Partition %d @ LBA %llu) with FAT32...",
             disk_get(target_disk)->dev_name, part_slot + 1, (unsigned long long)part_lba);
    gfx_draw_boot_splash(is_103_ui(), 10, msg_out, g_state.version_label);
    gfx_present();

    const char *vol = is_103_ui() ? "NOVAOS_103" : "NOVAOS_276";
    if (!fat32_format_partition(target_disk, part_slot, part_lba, part_secs, true, vol)) {
        snprintf(msg_out, 128, "Disk format failed on %s!", disk_get(target_disk)->dev_name);
        if (free_pack) free(pack);
        for (int i = 0; i < app_cnt; i++) free(apps[i].data);
        return;
    }

    *pct_out = 35;
    gfx_draw_boot_splash(is_103_ui(), 25, "Mounting newly formatted FAT32 partition...", "Creating system directories...");
    gfx_present();

    if (!fat32_mount_part(target_disk, part_lba)) {
        snprintf(msg_out, 128, "Failed to mount formatted FAT32 partition!");
        if (free_pack) free(pack);
        for (int i = 0; i < app_cnt; i++) free(apps[i].data);
        return;
    }

    vfs_mkdir_p("C:\\BOOT");
    vfs_mkdir_p("C:\\EFI\\BOOT");
    vfs_mkdir_p("C:\\SYSTEM");
    vfs_mkdir_p("C:\\Desktop");
    vfs_mkdir_p("C:\\Documents");
    vfs_mkdir_p("C:\\Downloads");
    vfs_mkdir_p("C:\\Pictures");
    vfs_mkdir_p("C:\\Packages");
    vfs_mkdir_p("C:\\Drivers");
    vfs_mkdir_p("C:\\Shared");
    vfs_mkdir_p("C:\\Apps");

    *pct_out = 55;
    gfx_draw_boot_splash(is_103_ui(), 40, "Writing Nova OS bare-metal kernel & UEFI/BIOS loaders...", NULL);
    gfx_present();
    setup_write_bootpack_files(target_disk, pack, pack_sz);
    if (free_pack) free(pack);

    *pct_out = 80;
    gfx_draw_boot_splash(is_103_ui(), 75, "Staging .NOSP applications & system configuration...", NULL);
    gfx_present();

    g_state.oobe_done = true;
    g_state.install_part_lba = part_lba;
    setup_set_build_identity(&g_state);

    setup_commit_apps(apps, app_cnt);
    state_save(&g_state);

    char inst_marker[160];
    snprintf(inst_marker, sizeof(inst_marker), "installed=1\nbuild=%s\nfs=FAT32\npart_lba=%llu\n",
             g_state.build, (unsigned long long)part_lba);
    vfs_write_file("C:\\SYSTEM\\INST.DAT", inst_marker, strlen(inst_marker));
    const char *readme =
#ifdef __i386__
        "Nova OS Bare-Metal x86 (32-bit) OS\n"
#else
        "Nova OS Bare-Metal x86_64 OS\n"
#endif
        "Filesystem: Genuine FAT32 LFN\n"
        "Double-click any .NOSP file or .ISO image in File Explorer.\n"
        "Press PrtSc anytime to save a screenshot to C:\\Pictures\\.\n";
    vfs_write_file("C:\\Documents\\Welcome.txt", readme, strlen(readme));
    disk_flush(target_disk);

    *pct_out = 100;
    if (done_flag) *done_flag = true;
    serial_printf("[INSTALL] Completed FAT32 + BootPack install on disk %d LBA=%llu\n",
                  target_disk, (unsigned long long)part_lba);
}

static bool upgrade_existing_install(const NovaBootInfo *bi, int target_disk, uint64_t part_lba,
                                     bool in_os_mode, int *pct_out, char *msg_out) {
    /* Pre-load BootPack + NOSP packages into RAM before changing partition mount */
    uint8_t *pack = NULL; uint64_t pack_sz = 0; bool free_pack = false;
    setup_load_bootpack(bi, in_os_mode, &pack, &pack_sz, &free_pack);
    StagedNospApp apps[32];
    memset(apps, 0, sizeof(apps));
    int app_cnt = setup_preload_apps(in_os_mode, apps, 32);

    *pct_out = 15;
    snprintf(msg_out, 128, "Upgrading existing Nova OS on Drive %d (preserving files & settings)...", target_disk);
    gfx_draw_boot_splash(is_103_ui(), 15, msg_out, "Nova OS Upgrade");
    gfx_present();

    if (!fat32_mount_part(target_disk, part_lba)) {
        snprintf(msg_out, 128, "Failed to mount existing Nova OS partition!");
        if (free_pack) free(pack);
        for (int i = 0; i < app_cnt; i++) free(apps[i].data);
        return false;
    }

    /* Preserve user preferences from old STATE.INI while upgrading OS build identity */
    NovaState preserved;
    state_defaults(&preserved, "en-US");
    state_load(&preserved);
    bool pre_276 = (atoi(preserved.build) < 27600);
    bool pre_278 = (atoi(preserved.build) < 27800);
    memcpy(&g_state, &preserved, sizeof(NovaState));
    g_state.oobe_done = true;
    g_state.install_part_lba = part_lba;
    if (!is_103_ui() && pre_276) {
        g_state.aero = true;
        g_state.aero_mode = 2;
        g_state.lock_on_boot = true;
    }
    if (!is_103_ui() && pre_278) {
        if (!g_state.pc_name[0]) snprintf(g_state.pc_name, sizeof(g_state.pc_name), "NOVA-PC");
        g_state.notif_sounds = true;
        g_state.show_desktop_icons = true;
        static const char * const NEW_278[22] = {"notepad", "calculator", "paintstudio", "mines", "sticky", "musicplayer", "sudoku", "memory", "pomodoro", "sysbench", "piano", "mail", "youtubetv", "weather", "news", "blocks", "pong", "radio", "unitsplus", "stopwatch", "docviewer", "reversi"};
        for (int ni = 0; ni < 22; ni++) state_add_app(&g_state, NEW_278[ni]);
    }
    setup_set_build_identity(&g_state);

    vfs_mkdir_p("C:\\BOOT");
    vfs_mkdir_p("C:\\EFI\\BOOT");
    vfs_mkdir_p("C:\\SYSTEM");
    vfs_mkdir_p("C:\\Packages");
    vfs_mkdir_p("C:\\Apps");

    *pct_out = 55;
    gfx_draw_boot_splash(is_103_ui(), 50, "Upgrading kernel (/BOOT/NOVAOS.ELF) & bootloader...", g_state.version_label);
    gfx_present();
    setup_write_bootpack_files(target_disk, pack, pack_sz);
    if (free_pack) free(pack);

    *pct_out = 82;
    gfx_draw_boot_splash(is_103_ui(), 80, "Updating built-in .NOSP apps (Chrome, Terminal, Setup)...", g_state.version_label);
    gfx_present();
    setup_commit_apps(apps, app_cnt);

    state_save(&g_state);
    char inst_marker[160];
    snprintf(inst_marker, sizeof(inst_marker), "installed=1\nbuild=%s\nfs=FAT32\npart_lba=%llu\nupgraded=1\n",
             g_state.build, (unsigned long long)part_lba);
    vfs_write_file("C:\\SYSTEM\\INST.DAT", inst_marker, strlen(inst_marker));
    disk_flush(target_disk);

    *pct_out = 100;
    serial_printf("[UPGRADE] Completed in-place upgrade to %s on disk %d LBA=%llu\n",
                  g_state.build, target_disk, (unsigned long long)part_lba);
    return true;
}

static bool setup_detect_existing_os(int *disk_out, int *slot_out, uint64_t *lba_out,
                                     uint64_t *secs_out, char *ver_out, size_t vsz,
                                     char *bld_out, size_t bsz) {
    int orig_disk = fat32_mounted_disk();
    uint64_t orig_lba = fat32_part_lba();
    bool was_mounted = fat32_is_mounted();

    bool found = false;
    int dc = disk_count();
    for (int d = 0; d < dc && !found; d++) {
        NovaPartInfo parts[8];
        int pc = fat32_scan_partitions(d, parts, 8);
        for (int p = 0; p < pc; p++) {
            if (parts[p].has_fat32 && parts[p].has_novaos) {
                *disk_out = d;
                *slot_out = parts[p].slot;
                *lba_out = parts[p].lba_start;
                *secs_out = parts[p].sectors;
                snprintf(bld_out, bsz, "%s", parts[p].novaos_ver[0] ? parts[p].novaos_ver : "Existing");
                snprintf(ver_out, vsz, "Nova OS (%s)", bld_out);
                if (fat32_mount_part(d, parts[p].lba_start)) {
                    uint8_t *st = NULL; size_t stl = 0;
                    if (vfs_read_file("C:\\SYSTEM\\STATE.INI", &st, &stl) && st) {
                        char *txt = malloc(stl + 1);
                        if (txt) {
                            memcpy(txt, st, stl); txt[stl] = '\0';
                            char *vl = strstr(txt, "version_label=");
                            if (vl) {
                                vl += 14;
                                char *e = strchr(vl, '\n');
                                size_t n = e ? (size_t)(e - vl) : strlen(vl);
                                if (n > 0 && vl[n - 1] == '\r') n--;
                                if (n >= vsz) n = vsz - 1;
                                memcpy(ver_out, vl, n); ver_out[n] = '\0';
                            }
                            char *bl = strstr(txt, "build=");
                            if (bl) {
                                bl += 6;
                                char *e = strchr(bl, '\n');
                                size_t n = e ? (size_t)(e - bl) : strlen(bl);
                                if (n > 0 && bl[n - 1] == '\r') n--;
                                if (n >= bsz) n = bsz - 1;
                                memcpy(bld_out, bl, n); bld_out[n] = '\0';
                            }
                            free(txt);
                        }
                        free(st);
                    }
                }
                found = true;
                break;
            }
        }
    }
    if (was_mounted) fat32_mount_part(orig_disk, orig_lba);
    return found;
}

static void refresh_disk_parts(int disk_idx, NovaPartInfo *parts, int *part_cnt, int *sel_part) {
    *part_cnt = 0;
    *sel_part = 0;
    if (disk_idx < 0 || disk_idx >= disk_count()) return;
    int orig_disk = fat32_mounted_disk();
    uint64_t orig_lba = fat32_part_lba();
    bool was_mounted = fat32_is_mounted();
    *part_cnt = fat32_scan_partitions(disk_idx, parts, 8);
    if (was_mounted) fat32_mount_part(orig_disk, orig_lba);
}

bool run_setup_wizard_from_source(NovaBootInfo *bi, bool in_os_mode) {
    int orig_disk = fat32_mounted_disk();
    uint64_t orig_lba = fat32_part_lba();
    bool was_mounted = fat32_is_mounted();

    int exist_disk = 0, exist_slot = 0;
    uint64_t exist_lba = 2048, exist_secs = 0;
    char exist_ver[64] = {0}, exist_build[32] = {0};
    bool exist_found = setup_detect_existing_os(&exist_disk, &exist_slot, &exist_lba, &exist_secs,
                                                exist_ver, sizeof(exist_ver), exist_build, sizeof(exist_build));

    int step = exist_found ? -1 : 0; /* -1=Upgrade/Fresh prompt, 0=Lang..5=Disk/Part, 6=Done */
    int lang_idx = 0;
    for (int i = 0; i < 5; i++) {
        if (strncmp(g_state.language, LANG_CODES[i], 2) == 0) lang_idx = i;
    }
    int kb1_idx = 1; /* US */
    if (strncmp(g_state.language, "it", 2) == 0) kb1_idx = 2;
    else if (strncmp(g_state.language, "es", 2) == 0) kb1_idx = 3;
    else if (strncmp(g_state.language, "fr", 2) == 0) kb1_idx = 4;
    else if (strncmp(g_state.language, "de", 2) == 0) kb1_idx = 5;
    int kb2_idx = 0;

    UiInput key_in = {0}, user_in = {0}, pin_in = {0}, pc_in = {0};
    snprintf(key_in.placeholder, sizeof(key_in.placeholder), "NOVA2-XXXXX-XXXXX-XXXXX-XXXXX");
    ui_input_set(&user_in, g_state.username[0] ? g_state.username : "User");
    ui_input_set(&pc_in, g_state.pc_name[0] ? g_state.pc_name : "NOVA-PC");
    pin_in.password = true;
    snprintf(pin_in.placeholder, sizeof(pin_in.placeholder), "Login Passcode / PIN (optional)");
    int setup_look = 0; /* 0=Sky Blur, 1=Midnight Dark, 2=Red Nova, 3=Classic Light */
    static const int SETUP_TZ_MINS[6] = { 0, -300, -360, -480, 60, 540 };
    static const char * const SETUP_TZ_LBL[6] = { "TZ: UTC", "TZ: US East (-5)", "TZ: US Cent (-6)", "TZ: US Pac (-8)", "TZ: EU CET (+1)", "TZ: Tokyo (+9)" };
    int setup_tz_idx = 0;

    char key_err[96] = {0};
    char part_msg[128] = {0};
    int sel_ed = 0; /* 0=Home, 1=Pro */
    int sel_disk = exist_found ? exist_disk : 0;
    NovaPartInfo parts[8];
    int part_cnt = 0, sel_part = 0;
    refresh_disk_parts(sel_disk, parts, &part_cnt, &sel_part);

    int spin_frame = 0;
    uint64_t last_frame = timer_ms();

    while (true) {
        NovaEvent ev;
        while (input_poll(&ev)) {
            ui_handle_global_event(&ev);
            if (ev.type == EV_KEY_DOWN) {
                if (step == 2) ui_input_handle_key(&key_in, &ev);
                else if (step == 4) { ui_input_handle_key(&user_in, &ev); ui_input_handle_key(&pc_in, &ev); ui_input_handle_key(&pin_in, &ev); }
            }
            if (ev.type == EV_MOUSE_DOWN && ev.btn == 1) {
                int sw = gfx_w(), sh = gfx_h();
                int cx0 = (sw - 780) / 2, cy0 = (sh - 500) / 2;
                if (cx0 < 10) cx0 = 10; if (cy0 < 10) cy0 = 10;

                if (step == -1) {
                    /* Upgrade vs Fresh Install */
                    if (pt_in_rect(ev.mx, ev.my, cx0 + 48, cy0 + 188, 684, 76)) {
                        int pct = 0; char msg[128] = {0};
                        upgrade_existing_install(bi, exist_disk, exist_lba, in_os_mode, &pct, msg);
                        step = 6;
                    } else if (pt_in_rect(ev.mx, ev.my, cx0 + 48, cy0 + 278, 684, 76)) {
                        step = 0;
                    } else if (pt_in_rect(ev.mx, ev.my, cx0 + 44, cy0 + 432, 230, 38)) {
                        if (in_os_mode && was_mounted) {
                            fat32_mount_part(orig_disk, orig_lba);
                            return false;
                        }
                        if (fat32_mount_part(exist_disk, exist_lba)) {
                            state_defaults(&g_state, "en-US");
                            state_load(&g_state);
                        }
                        return true;
                    }
                } else if (step == 0) {
                    for (int i = 0; i < 5; i++) {
                        if (pt_in_rect(ev.mx, ev.my, cx0 + 48, cy0 + 135 + i * 36, 680, 32)) {
                            lang_idx = i;
                            snprintf(g_state.language, 16, "%s", LANG_CODES[i]);
                            kb1_idx = i + 1;
                            input_set_layouts(KB_CODES[kb1_idx], KB_CODES[kb2_idx]);
                        }
                    }
                    if (pt_in_rect(ev.mx, ev.my, cx0 + 44, cy0 + 432, 180, 38)) {
                        if (in_os_mode) {
                            if (was_mounted) fat32_mount_part(orig_disk, orig_lba);
                            return false;
                        }
                        if (exist_found) {
                            /* Switch to clean 32 MiB Live RamDisk so HDD is untouched */
                            void *rm = malloc(32ULL * 1024ULL * 1024ULL);
                            if (rm) {
                                ramdisk_init(rm, 32ULL * 1024ULL * 1024ULL);
                                fat32_format_disk(-1, 64, "NOVALIVE");
                                fat32_mount(-1);
                                vfs_mkdir_p("C:\\SYSTEM"); vfs_mkdir_p("C:\\Desktop");
                                vfs_mkdir_p("C:\\Documents"); vfs_mkdir_p("C:\\Downloads");
                                vfs_mkdir_p("C:\\Pictures"); vfs_mkdir_p("C:\\Packages");
                                vfs_mkdir_p("C:\\Apps");
                            }
                        }
                        g_state.oobe_done = true;
                        return true;
                    }
                    if (pt_in_rect(ev.mx, ev.my, cx0 + 576, cy0 + 432, 160, 38)) step = 1;
                } else if (step == 1) {
                    for (int i = 1; i <= 5; i++) {
                        if (pt_in_rect(ev.mx, ev.my, cx0 + 48, cy0 + 125 + (i - 1) * 32, 310, 28)) kb1_idx = i;
                    }
                    for (int i = 0; i < 6; i++) {
                        if (pt_in_rect(ev.mx, ev.my, cx0 + 400, cy0 + 125 + i * 32, 330, 28)) kb2_idx = i;
                    }
                    snprintf(g_state.keyboard_layout, 16, "%s", KB_CODES[kb1_idx]);
                    snprintf(g_state.keyboard_layout_2, 16, "%s", KB_CODES[kb2_idx]);
                    input_set_layouts(g_state.keyboard_layout, g_state.keyboard_layout_2);
                    if (pt_in_rect(ev.mx, ev.my, cx0 + 44, cy0 + 432, 120, 38)) step = 0;
                    if (pt_in_rect(ev.mx, ev.my, cx0 + 616, cy0 + 432, 120, 38)) {
                        key_in.focused = true;
                        step = 2;
                    }
                } else if (step == 2) {
                    key_in.focused = pt_in_rect(ev.mx, ev.my, cx0 + 48, cy0 + 180, 680, 38);
                    if (pt_in_rect(ev.mx, ev.my, cx0 + 44, cy0 + 432, 120, 38)) step = 1;
                    if (pt_in_rect(ev.mx, ev.my, cx0 + 178, cy0 + 432, 230, 38)) {
                        g_state.activated = false;
                        key_err[0] = '\0';
                        step = 3;
                    }
                    if (pt_in_rect(ev.mx, ev.my, cx0 + 616, cy0 + 432, 120, 38)) {
                        int kv = state_validate_key(key_in.buf);
                        if (kv > 0) {
                            g_state.activated = true;
                            snprintf(g_state.activation_key, 48, "%s", key_in.buf);
                            snprintf(g_state.edition, 16, "%s", (kv == 2) ? "Pro" : "Home");
                            sel_ed = (kv == 2) ? 1 : 0;
                            key_err[0] = '\0';
                            step = 4;
                        } else {
                            snprintf(key_err, sizeof(key_err), "Invalid product key. Click \"I don't have a product key\" to continue.");
                        }
                    }
                } else if (step == 3) {
                    if (pt_in_rect(ev.mx, ev.my, cx0 + 48, cy0 + 145, 680, 62)) sel_ed = 0;
                    if (pt_in_rect(ev.mx, ev.my, cx0 + 48, cy0 + 225, 680, 62)) sel_ed = 1;
                    snprintf(g_state.edition, 16, "%s", sel_ed ? "Pro" : "Home");
                    if (pt_in_rect(ev.mx, ev.my, cx0 + 44, cy0 + 432, 120, 38)) step = 2;
                    if (pt_in_rect(ev.mx, ev.my, cx0 + 616, cy0 + 432, 120, 38)) {
                        user_in.focused = true; pc_in.focused = false; pin_in.focused = false;
                        step = 4;
                    }
                } else if (step == 4) {
                    if (pt_in_rect(ev.mx, ev.my, cx0 + 48, cy0 + 122, 332, 36)) { user_in.focused = true; pc_in.focused = false; pin_in.focused = false; }
                    else if (pt_in_rect(ev.mx, ev.my, cx0 + 396, cy0 + 122, 332, 36)) { user_in.focused = false; pc_in.focused = true; pin_in.focused = false; }
                    else if (pt_in_rect(ev.mx, ev.my, cx0 + 48, cy0 + 188, 470, 36)) { user_in.focused = false; pc_in.focused = false; pin_in.focused = true; }
                    else if (pt_in_rect(ev.mx, ev.my, cx0 + 526, cy0 + 188, 86, 36)) { pin_in.password = !pin_in.password; }
                    else if (pt_in_rect(ev.mx, ev.my, cx0 + 620, cy0 + 188, 108, 36)) { g_state.lock_on_boot = !g_state.lock_on_boot; }
                    for (int lk = 0; lk < 4; lk++) {
                        if (pt_in_rect(ev.mx, ev.my, cx0 + 48 + lk * 172, cy0 + 258, 164, 34)) {
                            setup_look = lk;
                            if (lk == 0) { snprintf(g_state.theme, 16, "light"); g_state.theme_preset = 0; g_state.aero_mode = 2; g_state.aero = true; g_state.wallpaper_id = 6; g_state.accent_color = 0xFF0078D4U; }
                            else if (lk == 1) { snprintf(g_state.theme, 16, "dark"); g_state.theme_preset = 1; g_state.aero_mode = 2; g_state.aero = true; g_state.wallpaper_id = 7; g_state.accent_color = 0xFF38BDF8U; }
                            else if (lk == 2) { snprintf(g_state.theme, 16, "dark"); g_state.theme_preset = 6; g_state.aero_mode = 2; g_state.aero = true; g_state.wallpaper_id = 8; g_state.accent_color = 0xFFE11D48U; }
                            else { snprintf(g_state.theme, 16, "light"); g_state.theme_preset = 0; g_state.aero_mode = 1; g_state.aero = true; g_state.wallpaper_id = 0; g_state.accent_color = 0xFF0078D4U; }
                        }
                    }
                    if (pt_in_rect(ev.mx, ev.my, cx0 + 48, cy0 + 320, 210, 34)) {
                        setup_tz_idx = (setup_tz_idx + 1) % 6;
                        g_state.tz_offset_min = SETUP_TZ_MINS[setup_tz_idx];
                    } else if (pt_in_rect(ev.mx, ev.my, cx0 + 268, cy0 + 320, 224, 34)) {
                        g_state.auto_check_updates = !g_state.auto_check_updates;
                    } else if (pt_in_rect(ev.mx, ev.my, cx0 + 502, cy0 + 320, 226, 34)) {
                        g_state.notif_sounds = !g_state.notif_sounds;
                    }
                    if (pt_in_rect(ev.mx, ev.my, cx0 + 44, cy0 + 432, 120, 38)) step = 3;
                    if (pt_in_rect(ev.mx, ev.my, cx0 + 178, cy0 + 432, 220, 38)) {
                        snprintf(g_state.username, 32, "%s", user_in.len ? user_in.buf : "User");
                        snprintf(g_state.pc_name, 32, "%s", pc_in.len ? pc_in.buf : "NOVA-PC");
                        g_state.has_pin = false;
                        g_state.pin[0] = '\0';
                        refresh_disk_parts(sel_disk, parts, &part_cnt, &sel_part);
                        step = 5;
                    }
                    if (pt_in_rect(ev.mx, ev.my, cx0 + 616, cy0 + 432, 120, 38)) {
                        snprintf(g_state.username, 32, "%s", user_in.len ? user_in.buf : "User");
                        snprintf(g_state.pc_name, 32, "%s", pc_in.len ? pc_in.buf : "NOVA-PC");
                        if (pin_in.len > 0) { g_state.has_pin = true; snprintf(g_state.pin, 16, "%s", pin_in.buf); g_state.lock_on_boot = true; }
                        refresh_disk_parts(sel_disk, parts, &part_cnt, &sel_part);
                        step = 5;
                    }
                } else if (step == 5) {
                    int dc = disk_count();
                    for (int i = 0; i < dc && i < 3; i++) {
                        if (pt_in_rect(ev.mx, ev.my, cx0 + 48 + i * 230, cy0 + 106, 220, 34)) {
                            sel_disk = i;
                            refresh_disk_parts(sel_disk, parts, &part_cnt, &sel_part);
                            part_msg[0] = '\0';
                        }
                    }
                    for (int p = 0; p < part_cnt && p < 4; p++) {
                        if (pt_in_rect(ev.mx, ev.my, cx0 + 48, cy0 + 172 + p * 44, 684, 38)) {
                            sel_part = p;
                        }
                    }
                    if (dc > 0 && pt_in_rect(ev.mx, ev.my, cx0 + 48, cy0 + 360, 175, 32)) {
                        if (fat32_create_split_partitions(sel_disk, 1)) {
                            refresh_disk_parts(sel_disk, parts, &part_cnt, &sel_part);
                            snprintf(part_msg, sizeof(part_msg), "Created 1 Full-Disk FAT32 MBR Partition.");
                        }
                    }
                    if (dc > 0 && pt_in_rect(ev.mx, ev.my, cx0 + 232, cy0 + 360, 185, 32)) {
                        if (fat32_create_split_partitions(sel_disk, 2)) {
                            refresh_disk_parts(sel_disk, parts, &part_cnt, &sel_part);
                            snprintf(part_msg, sizeof(part_msg), "Split Drive %d into 2 MBR Partitions (System + Data).", sel_disk);
                        }
                    }
                    if (dc > 0 && part_cnt > 0 && pt_in_rect(ev.mx, ev.my, cx0 + 426, cy0 + 360, 155, 32)) {
                        const NovaPartInfo *sp = &parts[sel_part];
                        if (fat32_format_partition(sel_disk, sp->slot, sp->lba_start, sp->sectors, true, "NOVAOS_276")) {
                            if (was_mounted && in_os_mode) fat32_mount_part(orig_disk, orig_lba);
                            int keep = sel_part;
                            refresh_disk_parts(sel_disk, parts, &part_cnt, &sel_part);
                            if (keep < part_cnt) sel_part = keep;
                            snprintf(part_msg, sizeof(part_msg), "Formatted Partition %d cleanly with FAT32.", sp->slot + 1);
                        }
                    }
                    if (pt_in_rect(ev.mx, ev.my, cx0 + 44, cy0 + 432, 120, 38)) step = 4;
                    if (dc > 0 && pt_in_rect(ev.mx, ev.my, cx0 + 576, cy0 + 432, 160, 38)) {
                        bool done = false; int pct = 0; char msg[128] = {0};
                        int slot = 0; uint64_t lba = 2048, secs = 0;
                        if (part_cnt > 0 && sel_part < part_cnt) {
                            slot = parts[sel_part].slot;
                            lba  = parts[sel_part].lba_start;
                            secs = parts[sel_part].sectors;
                        } else {
                            const NovaDiskDev *td = disk_get(sel_disk);
                            if (td && td->sectors > lba + 8192ULL) secs = td->sectors - lba;
                        }
                        if (secs > 0xFFFFFFFFULL) secs = 0xFFFFFFFFULL;
                        copy_pack_to_fat32_part(bi, sel_disk, slot, lba, secs, &done, &pct, msg, in_os_mode);
                        if (done) step = 6;
                        else snprintf(part_msg, sizeof(part_msg), "%s", msg[0] ? msg : "Install failed: no valid partition.");
                    }
                } else if (step == 6) {
                    int sw2 = gfx_w(), sh2 = gfx_h();
                    if (pt_in_rect(ev.mx, ev.my, sw2 / 2 - 175, sh2 / 2 + 155, 160, 38)) machine_reboot();
                    if (pt_in_rect(ev.mx, ev.my, sw2 / 2 + 15, sh2 / 2 + 155, 175, 38)) return true;
                }
            }
        }

        uint64_t now = timer_ms();
        if (now - last_frame >= 33) {
            last_frame = now;
            spin_frame++;
            int sw = gfx_w(), sh = gfx_h();
            int mx = 0, my = 0, mb = 0;
            input_get_mouse(&mx, &my, &mb);

            if (step == 6) {
                gfx_draw_boot_splash(is_103_ui(), spin_frame, state_tr(&g_state, "inst_done"), "100%");
                ui_draw_button(sw / 2 - 175, sh / 2 + 155, 160, 38, state_tr(&g_state, "restart"), false, false, mx, my);
                ui_draw_button(sw / 2 + 15, sh / 2 + 155, 175, 38, state_tr(&g_state, "cont_desk"), true, false, mx, my);
                gfx_draw_cursor(mx, my);
                gfx_present();
                sleep_ms(5);
                continue;
            }

            gfx_clear(0xFF0E4D92U);
            int cx0 = (sw - 780) / 2, cy0 = (sh - 500) / 2;
            if (cx0 < 10) cx0 = 10; if (cy0 < 10) cy0 = 10;
            gfx_draw_shadow(cx0, cy0, 780, 500, 16);
            gfx_fill_round_rect(cx0, cy0, 780, 500, 16, 0xFFFFFFFFU);
            gfx_fill_round_rect_ex(cx0, cy0, 780, 46, 16, 0, is_103_ui() ? 0xFF5BB2F9U : 0xFFF8FAFCU);
            gfx_fill_rect(cx0, cy0 + 45, 780, 1, is_103_ui() ? 0xFF2D93ECU : 0xFFE2E8F0U);
            char hdr_l[64], hdr_r[64];
            if (is_103_ui()) {
                snprintf(hdr_l, sizeof(hdr_l), "NovaOS %s Setup", NOVA_BUILD_STR[0] ? NOVA_BUILD_STR : "1.03.5000.2");
                snprintf(hdr_r, sizeof(hdr_r), "%s • Bugfix LTS", NOVA_BUILD_STR[0] ? NOVA_BUILD_STR : "1.03.5000.2");
            } else {
                snprintf(hdr_l, sizeof(hdr_l), "Nova OS 2.00 Beta %d Setup", NOVA_BETA_NUM);
                snprintf(hdr_r, sizeof(hdr_r), "Build %d • Bare-Metal 2026-12", NOVA_BUILD_NUM);
            }
            gfx_draw_text(FONT_14_BLD, cx0 + 20, cy0 + 14, 0xFF0F172AU, hdr_l);
            gfx_draw_text(FONT_12_REG, cx0 + 530, cy0 + 16, is_103_ui() ? 0xFF0F172AU : 0xFF64748BU, hdr_r);

            if (step == -1) {
                gfx_draw_text(FONT_22_BLD, cx0 + 48, cy0 + 72, 0xFF005A9EU, "Existing Nova OS Install Detected");
                gfx_draw_text(FONT_14_BLD, cx0 + 48, cy0 + 114, 0xFF0F172AU,
                              "We have detected that you already have a Nova OS install on this hard drive.");
                char det[192], upg_t[96];
                snprintf(det, sizeof(det),
                         "Detected: %s (Build %s) on Drive %d, Partition %d. Would you like to Upgrade or Fresh Install?",
                         exist_ver, exist_build, exist_disk, exist_slot + 1);
                gfx_draw_text(FONT_12_REG, cx0 + 48, cy0 + 142, 0xFF475569U, det);

                gfx_fill_round_rect(cx0 + 48, cy0 + 188, 684, 76, 10,
                                    pt_in_rect(mx, my, cx0 + 48, cy0 + 188, 684, 76) ? 0xFFDCEEFFU : 0xFFE8F3FFU);
                gfx_stroke_round_rect(cx0 + 48, cy0 + 188, 684, 76, 10, 0xFF0078D4U);
                snprintf(upg_t, sizeof(upg_t), "Upgrade to Build %d (Keep Files, Apps & Settings)", NOVA_BUILD_NUM);
                gfx_draw_text(FONT_14_BLD, cx0 + 68, cy0 + 202, 0xFF005A9EU, upg_t);
                gfx_draw_text(FONT_12_REG, cx0 + 68, cy0 + 228, 0xFF334155U,
                              "Updates kernel, bootloader & .NOSP apps cleanly while preserving Documents, Downloads & config.");

                gfx_fill_round_rect(cx0 + 48, cy0 + 278, 684, 76, 10,
                                    pt_in_rect(mx, my, cx0 + 48, cy0 + 278, 684, 76) ? 0xFFE2E8F0U : 0xFFF1F5F9U);
                gfx_stroke_round_rect(cx0 + 48, cy0 + 278, 684, 76, 10, 0xFFCBD5E1U);
                gfx_draw_text(FONT_14_BLD, cx0 + 68, cy0 + 292, 0xFF0F172AU,
                              "Fresh Install (Custom Partitions / Clean Format)");
                gfx_draw_text(FONT_12_REG, cx0 + 68, cy0 + 318, 0xFF475569U,
                              "Walk through Setup, split or pick a disk partition, and perform a clean FAT32 install.");

                ui_draw_button(cx0 + 44, cy0 + 432, 230, 38,
                               in_os_mode ? "Cancel Setup" : "Continue to Existing OS", false, false, mx, my);
            } else if (step == 0) {
                gfx_draw_text(FONT_22_BLD, cx0 + 48, cy0 + 70, 0xFF005A9EU, state_tr(&g_state, "lang_hdr"));
                gfx_draw_text(FONT_12_REG, cx0 + 48, cy0 + 102, 0xFF64748BU, state_tr(&g_state, "lang_sub"));
                for (int i = 0; i < 5; i++) {
                    bool sel = (i == lang_idx);
                    gfx_fill_round_rect(cx0 + 48, cy0 + 135 + i * 36, 680, 32, 8, sel ? 0xFF0078D4U : 0xFFF1F5F9U);
                    gfx_draw_text(FONT_14_REG, cx0 + 64, cy0 + 142 + i * 36, sel ? 0xFFFFFFFFU : 0xFF0F172AU, LANG_NAMES[i]);
                }
                ui_draw_button(cx0 + 44, cy0 + 432, 180, 38,
                               in_os_mode ? "Cancel Setup" : state_tr(&g_state, "try_live"), false, false, mx, my);
                ui_draw_button(cx0 + 576, cy0 + 432, 160, 38, state_tr(&g_state, "install_now"), true, false, mx, my);
            } else if (step == 1) {
                gfx_draw_text(FONT_22_BLD, cx0 + 48, cy0 + 68, 0xFF005A9EU, state_tr(&g_state, "kb_title"));
                gfx_draw_text(FONT_14_BLD, cx0 + 48, cy0 + 102, 0xFF0F172AU, state_tr(&g_state, "kb_primary"));
                for (int i = 1; i <= 5; i++) {
                    bool sel = (i == kb1_idx);
                    gfx_fill_round_rect(cx0 + 48, cy0 + 125 + (i - 1) * 32, 310, 28, 6, sel ? 0xFF0078D4U : 0xFFF1F5F9U);
                    gfx_draw_text(FONT_12_REG, cx0 + 58, cy0 + 132 + (i - 1) * 32, sel ? 0xFFFFFFFFU : 0xFF0F172AU, KB_NAMES[i]);
                }
                gfx_draw_text(FONT_14_BLD, cx0 + 400, cy0 + 102, 0xFF0F172AU, state_tr(&g_state, "kb_second"));
                for (int i = 0; i < 6; i++) {
                    bool sel = (i == kb2_idx);
                    gfx_fill_round_rect(cx0 + 400, cy0 + 125 + i * 32, 330, 28, 6, sel ? 0xFF0078D4U : 0xFFF1F5F9U);
                    gfx_draw_text(FONT_12_REG, cx0 + 410, cy0 + 132 + i * 32, sel ? 0xFFFFFFFFU : 0xFF0F172AU, KB_NAMES[i]);
                }
                ui_draw_button(cx0 + 44, cy0 + 432, 120, 38, state_tr(&g_state, "back"), false, false, mx, my);
                ui_draw_button(cx0 + 616, cy0 + 432, 120, 38, state_tr(&g_state, "next"), true, false, mx, my);
            } else if (step == 2) {
                gfx_draw_text(FONT_22_BLD, cx0 + 48, cy0 + 70, 0xFF005A9EU, state_tr(&g_state, "key_title"));
                gfx_draw_text(FONT_14_REG, cx0 + 48, cy0 + 115, 0xFF475569U, "Enter your 25-character Home/Pro product key, or click Quick Install below.");
                ui_draw_input(&key_in, cx0 + 48, cy0 + 180, 680, 38, false);
                if (key_err[0]) gfx_draw_text(FONT_12_REG, cx0 + 48, cy0 + 230, 0xFFDC2626U, key_err);
                ui_draw_button(cx0 + 44, cy0 + 432, 120, 38, state_tr(&g_state, "back"), false, false, mx, my);
                ui_draw_button(cx0 + 178, cy0 + 432, 230, 38, state_tr(&g_state, "no_key"), false, false, mx, my);
                ui_draw_button(cx0 + 616, cy0 + 432, 120, 38, state_tr(&g_state, "next"), true, false, mx, my);
            } else if (step == 3) {
                gfx_draw_text(FONT_22_BLD, cx0 + 48, cy0 + 70, 0xFF005A9EU, state_tr(&g_state, "ed_title"));
                gfx_fill_round_rect(cx0 + 48, cy0 + 145, 680, 62, 10, sel_ed == 0 ? 0xFFE0EEFFU : 0xFFF1F5F9U);
                gfx_stroke_round_rect(cx0 + 48, cy0 + 145, 680, 62, 10, sel_ed == 0 ? 0xFF0078D4U : 0xFFCBD5E1U);
                gfx_draw_text(FONT_14_BLD, cx0 + 68, cy0 + 157, 0xFF0F172AU, "Nova OS 2 Home (Core 4 Base Edition)");
                gfx_draw_text(FONT_12_REG, cx0 + 68, cy0 + 181, 0xFF64748BU, "Bare-metal FAT32 system • App Store .NOSP downloads");

                gfx_fill_round_rect(cx0 + 48, cy0 + 225, 680, 62, 10, sel_ed == 1 ? 0xFFE0EEFFU : 0xFFF1F5F9U);
                gfx_stroke_round_rect(cx0 + 48, cy0 + 225, 680, 62, 10, sel_ed == 1 ? 0xFF0078D4U : 0xFFCBD5E1U);
                gfx_draw_text(FONT_14_BLD, cx0 + 68, cy0 + 237, 0xFF0F172AU, "Nova OS 2 Pro (Core 4 Pro + EXEtoNOSP Ready)");
                gfx_draw_text(FONT_12_REG, cx0 + 68, cy0 + 261, 0xFF64748BU, "Full hardware control • PE32/PE32+ & ELF64 App Store ready");
                ui_draw_button(cx0 + 44, cy0 + 432, 120, 38, state_tr(&g_state, "back"), false, false, mx, my);
                ui_draw_button(cx0 + 616, cy0 + 432, 120, 38, state_tr(&g_state, "next"), true, false, mx, my);
            } else if (step == 4) {
                gfx_draw_text(FONT_22_BLD, cx0 + 48, cy0 + 62, 0xFF005A9EU, "Account, Passcode & PC Personalization");
                gfx_draw_text(FONT_12_REG, cx0 + 48, cy0 + 102, 0xFF475569U, "Account Username:");
                gfx_draw_text(FONT_12_REG, cx0 + 396, cy0 + 102, 0xFF475569U, "Computer Name:");
                ui_draw_input(&user_in, cx0 + 48, cy0 + 122, 332, 36, false);
                ui_draw_input(&pc_in, cx0 + 396, cy0 + 122, 332, 36, false);

                gfx_draw_text(FONT_12_REG, cx0 + 48, cy0 + 168, 0xFF475569U, "Login Screen Passcode / PIN (leave empty or click Skip PIN):");
                ui_draw_input(&pin_in, cx0 + 48, cy0 + 188, 470, 36, false);
                ui_draw_button(cx0 + 526, cy0 + 188, 86, 36, pin_in.password ? "Show" : "Hide", false, false, mx, my);
                ui_draw_button(cx0 + 620, cy0 + 188, 108, 36, g_state.lock_on_boot ? "BootLock:ON" : "BootLock:OFF", g_state.lock_on_boot, false, mx, my);

                gfx_draw_text(FONT_12_REG, cx0 + 48, cy0 + 236, 0xFF475569U, "Desktop Appearance Preset:");
                static const char * const LOOK_LBL[4] = { "Sky Blur (Logo)", "Midnight Dark", "Red Nova (Dark)", "Classic Aero" };
                for (int lk = 0; lk < 4; lk++) {
                    ui_draw_button(cx0 + 48 + lk * 172, cy0 + 258, 164, 34, LOOK_LBL[lk], setup_look == lk, false, mx, my);
                }

                gfx_draw_text(FONT_12_REG, cx0 + 48, cy0 + 300, 0xFF475569U, "Region, Updates & Audio:");
                ui_draw_button(cx0 + 48, cy0 + 320, 210, 34, SETUP_TZ_LBL[setup_tz_idx], false, false, mx, my);
                ui_draw_button(cx0 + 268, cy0 + 320, 224, 34, g_state.auto_check_updates ? "Auto Updates: ON" : "Auto Updates: OFF", g_state.auto_check_updates, false, mx, my);
                ui_draw_button(cx0 + 502, cy0 + 320, 226, 34, g_state.notif_sounds ? "Startup Chimes: ON" : "Startup Chimes: OFF", g_state.notif_sounds, false, mx, my);

                ui_draw_button(cx0 + 44, cy0 + 432, 120, 38, state_tr(&g_state, "back"), false, false, mx, my);
                ui_draw_button(cx0 + 178, cy0 + 432, 220, 38, "Skip PIN (No Lock)", false, false, mx, my);
                ui_draw_button(cx0 + 616, cy0 + 432, 120, 38, state_tr(&g_state, "next"), true, false, mx, my);
            } else if (step == 5) {
                gfx_draw_text(FONT_22_BLD, cx0 + 48, cy0 + 62, 0xFF005A9EU, "Select Disk & Partition");
                int dc = disk_count();
                if (dc == 0) {
                    gfx_draw_text(FONT_14_REG, cx0 + 48, cy0 + 145, 0xFFDC2626U, "No IDE/AHCI hard disks detected! Attach a virtual disk or choose Try Live Desktop.");
                } else {
                    for (int i = 0; i < dc && i < 3; i++) {
                        const NovaDiskDev *d = disk_get(i);
                        bool sel = (i == sel_disk);
                        char dline[64];
                        snprintf(dline, sizeof(dline), "Drive %d: %llu MB [%s]",
                                 i, (unsigned long long)d->size_mb,
                                 d->type == DISK_TYPE_AHCI ? "AHCI" : "IDE");
                        gfx_fill_round_rect(cx0 + 48 + i * 230, cy0 + 106, 220, 34, 8, sel ? 0xFF0078D4U : 0xFFF1F5F9U);
                        gfx_draw_text(FONT_12_REG, cx0 + 60 + i * 230, cy0 + 116, sel ? 0xFFFFFFFFU : 0xFF0F172AU, dline);
                    }
                    gfx_draw_text(FONT_12_REG, cx0 + 48, cy0 + 150, 0xFF475569U,
                                  "Partitions on selected disk (pick target partition or split disk below):");
                    if (part_cnt == 0) {
                        gfx_fill_round_rect(cx0 + 48, cy0 + 174, 684, 52, 8, 0xFFF8FAFCU);
                        gfx_stroke_round_rect(cx0 + 48, cy0 + 174, 684, 52, 8, 0xFFCBD5E1U);
                        gfx_draw_text(FONT_14_REG, cx0 + 64, cy0 + 190, 0xFF64748BU,
                                      "Unallocated Disk — Click 'Install Now' for full-disk FAT32, or split partitions below.");
                    } else {
                        for (int p = 0; p < part_cnt && p < 4; p++) {
                            const NovaPartInfo *pi = &parts[p];
                            bool psel = (p == sel_part);
                            char pline[160];
                            snprintf(pline, sizeof(pline),
                                     "Partition %d  •  %llu MB  •  %s  %s%s",
                                     pi->slot + 1, (unsigned long long)pi->size_mb,
                                     pi->has_fat32 ? "FAT32" : "Unformatted",
                                     pi->bootable ? "[Active] " : "",
                                     pi->has_novaos ? (pi->novaos_ver[0] ? pi->novaos_ver : "[Nova OS]") : "[Available]");
                            gfx_fill_round_rect(cx0 + 48, cy0 + 172 + p * 44, 684, 38, 8, psel ? 0xFF0078D4U : 0xFFF1F5F9U);
                            gfx_draw_text(FONT_12_REG, cx0 + 64, cy0 + 184 + p * 44, psel ? 0xFFFFFFFFU : 0xFF0F172AU, pline);
                        }
                    }
                    ui_draw_button(cx0 + 48, cy0 + 360, 175, 32, "1 Partition (Full Disk)", false, false, mx, my);
                    ui_draw_button(cx0 + 232, cy0 + 360, 185, 32, "2 Partitions (Split)", false, false, mx, my);
                    if (part_cnt > 0) ui_draw_button(cx0 + 426, cy0 + 360, 155, 32, "Format Selected", false, false, mx, my);
                    if (part_msg[0]) gfx_draw_text(FONT_12_REG, cx0 + 48, cy0 + 400, 0xFF0078D4U, part_msg);
                }
                ui_draw_button(cx0 + 44, cy0 + 432, 120, 38, state_tr(&g_state, "back"), false, false, mx, my);
                if (dc > 0) ui_draw_button(cx0 + 576, cy0 + 432, 160, 38, state_tr(&g_state, "install_now"), true, false, mx, my);
            }

            gfx_draw_cursor(mx, my);
            gfx_present();
        }
        sleep_ms(5);
    }
}

bool run_setup_wizard(NovaBootInfo *bi) {
    return run_setup_wizard_from_source(bi, false);
}
