#include "nova_ui.h"
#include "nova_disk.h"
#include "nova_fat32.h"
#include "nova_media.h"
#include "nova_nosp.h"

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

static void copy_pack_to_fat32(const NovaBootInfo *bi, int target_disk, bool *done_flag, int *pct_out, char *msg_out) {
    (void)done_flag;
    const uint8_t *pack = (const uint8_t *)(uintptr_t)bi->initrd_addr;
    uint64_t pack_sz = bi->initrd_size;

    *pct_out = 10;
    snprintf(msg_out, 128, "Formatting %s with FAT32 LFN filesystem...", disk_get(target_disk)->dev_name);
    gfx_draw_boot_splash(is_103_ui(), 10, msg_out, g_state.version_label);
    gfx_present();

    if (!fat32_format_disk(target_disk, 2048, is_103_ui() ? "NOVAOS_103" : "NOVAOS_275")) {
        snprintf(msg_out, 128, "Disk format failed on %s!", disk_get(target_disk)->dev_name);
        return;
    }

    *pct_out = 35;
    gfx_draw_boot_splash(is_103_ui(), 25, "Mounting newly formatted FAT32 partition...", "Creating system directories...");
    gfx_present();

    if (!fat32_mount(target_disk)) {
        snprintf(msg_out, 128, "Failed to mount formatted FAT32 volume!");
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
    gfx_draw_boot_splash(false, 40, "Writing Nova OS bare-metal kernel & UEFI/BIOS loaders (55%)...", NULL);
    gfx_present();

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
        *pct_out = 75;
        gfx_draw_boot_splash(false, 55, "Writing /BOOT/NOVAOS.ELF onto FAT32 disk (75%)...", NULL);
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

    *pct_out = 92;
    gfx_draw_boot_splash(false, 75, "Writing Core-4 system configuration (92%)...", NULL);
    gfx_present();

    g_state.oobe_done = true;
    /* Pre-stage ISO native .NOSP apps (Chrome latest + utils) onto FAT32 C:\Packages & C:\Apps */
    {
        NovaMediaFile afs[32];
        int acnt = media_list_dir(MEDIA_DVD, "\\apps", afs, 32);
        for (int i = 0; i < acnt; i++) {
            if (afs[i].is_dir) continue;
            uint8_t *np = NULL; size_t nl = 0;
            if (media_read_file(MEDIA_DVD, afs[i].path, &np, &nl) && np && nl > sizeof(Nosp275Hdr)) {
                char pdst[160], aid[32] = {0}, err[96] = {0};
                snprintf(pdst, sizeof(pdst), "C:\\Packages\\%s", afs[i].name);
                vfs_write_file(pdst, np, nl);
                if (strcasecmp(afs[i].name, "Chrome.NOSP") == 0 ||
                    strcasecmp(afs[i].name, "Terminal.NOSP") == 0) {
                    if (nosp_unpack_to_apps(np, nl, aid, sizeof(aid), err, sizeof(err))) {
                        state_add_app(&g_state, aid);
                    }
                }
                free(np);
            }
        }
        /* Fallback check \patches\Chrome.NOSP if \apps wasn't populated */
        if (!vfs_exists("C:\\Apps\\chrome.elf")) {
            uint8_t *cp = NULL; size_t cl = 0; char aid[32] = {0}, err[96] = {0};
            if (media_read_file(MEDIA_DVD, "\\patches\\Chrome.NOSP", &cp, &cl) && cp && cl > sizeof(Nosp275Hdr)) {
                vfs_write_file("C:\\Packages\\Chrome.NOSP", cp, cl);
                if (nosp_unpack_to_apps(cp, cl, aid, sizeof(aid), err, sizeof(err))) {
                    state_add_app(&g_state, aid);
                }
                free(cp);
            }
        }
    }
    state_save(&g_state);
    char inst_marker[128];
    snprintf(inst_marker, sizeof(inst_marker), "installed=1\nbuild=%s\nfs=FAT32\n", g_state.build);
    vfs_write_file("C:\\SYSTEM\\INST.DAT", inst_marker, strlen(inst_marker));
    const char *readme = "Nova OS Bare-Metal x86_64 OS\nFilesystem: Genuine FAT32 LFN\nDouble-click any .NOSP file in File Explorer or install from App Store.\nPress PrtSc anytime to save a screenshot to C:\\Pictures\\.\n";
    vfs_write_file("C:\\Documents\\Welcome.txt", readme, strlen(readme));
    disk_flush(target_disk);

    *pct_out = 100;
    serial_printf("[INSTALL] Completed FAT32 + BootPack install on disk %d\n", target_disk);
}

bool run_setup_wizard(NovaBootInfo *bi) {
    int step = 0; /* 0=Lang, 1=KB, 2=Key, 3=Ed, 4=Acct, 5=Disk, 6=Done */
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

    UiInput key_in = {0}, user_in = {0}, pin_in = {0};
    snprintf(key_in.placeholder, sizeof(key_in.placeholder), "NOVA2-XXXXX-XXXXX-XXXXX-XXXXX");
    ui_input_set(&user_in, "User");
    pin_in.password = true;
    snprintf(pin_in.placeholder, sizeof(pin_in.placeholder), "Optional PIN");

    char key_err[96] = {0};
    int sel_ed = 0; /* 0=Home, 1=Pro */
    int sel_disk = 0;
    int spin_frame = 0;
    uint64_t last_frame = timer_ms();

    while (true) {
        NovaEvent ev;
        while (input_poll(&ev)) {
            ui_handle_global_event(&ev);
            if (ev.type == EV_KEY_DOWN) {
                if (step == 2) ui_input_handle_key(&key_in, &ev);
                else if (step == 4) { ui_input_handle_key(&user_in, &ev); ui_input_handle_key(&pin_in, &ev); }
            }
            if (ev.type == EV_MOUSE_DOWN && ev.btn == 1) {
                int sw = gfx_w(), sh = gfx_h();
                int cx0 = (sw - 780) / 2, cy0 = (sh - 500) / 2;
                if (cx0 < 10) cx0 = 10; if (cy0 < 10) cy0 = 10;

                if (step == 0) {
                    for (int i = 0; i < 5; i++) {
                        if (pt_in_rect(ev.mx, ev.my, cx0 + 48, cy0 + 135 + i * 36, 680, 32)) {
                            lang_idx = i;
                            snprintf(g_state.language, 16, "%s", LANG_CODES[i]);
                            kb1_idx = i + 1;
                            input_set_layouts(KB_CODES[kb1_idx], KB_CODES[kb2_idx]);
                        }
                    }
                    if (pt_in_rect(ev.mx, ev.my, cx0 + 44, cy0 + 432, 180, 38)) {
                        /* Try Live Desktop */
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
                        /* I don't have a product key -> Quick Install */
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
                        user_in.focused = true; pin_in.focused = false;
                        step = 4;
                    }
                } else if (step == 4) {
                    if (pt_in_rect(ev.mx, ev.my, cx0 + 48, cy0 + 155, 680, 38)) { user_in.focused = true; pin_in.focused = false; }
                    if (pt_in_rect(ev.mx, ev.my, cx0 + 48, cy0 + 245, 680, 38)) { pin_in.focused = true; user_in.focused = false; }
                    if (pt_in_rect(ev.mx, ev.my, cx0 + 44, cy0 + 432, 120, 38)) step = 3;
                    if (pt_in_rect(ev.mx, ev.my, cx0 + 178, cy0 + 432, 220, 38)) {
                        snprintf(g_state.username, 32, "%s", user_in.len ? user_in.buf : "User");
                        g_state.has_pin = false;
                        step = 5;
                    }
                    if (pt_in_rect(ev.mx, ev.my, cx0 + 616, cy0 + 432, 120, 38)) {
                        snprintf(g_state.username, 32, "%s", user_in.len ? user_in.buf : "User");
                        if (pin_in.len > 0) { g_state.has_pin = true; snprintf(g_state.pin, 16, "%s", pin_in.buf); }
                        step = 5;
                    }
                } else if (step == 5) {
                    int dc = disk_count();
                    for (int i = 0; i < dc && i < 4; i++) {
                        if (pt_in_rect(ev.mx, ev.my, cx0 + 48, cy0 + 135 + i * 54, 680, 44)) sel_disk = i;
                    }
                    if (pt_in_rect(ev.mx, ev.my, cx0 + 44, cy0 + 432, 120, 38)) step = 4;
                    if (dc > 0 && pt_in_rect(ev.mx, ev.my, cx0 + 576, cy0 + 432, 160, 38)) {
                        bool done = false; int pct = 0; char msg[128] = {0};
                        copy_pack_to_fat32(bi, sel_disk, &done, &pct, msg);
                        step = 6;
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

            /* Setup backdrop: #0E4D92 Nova Setup Blue */
            gfx_clear(0xFF0E4D92U);

            int cx0 = (sw - 780) / 2, cy0 = (sh - 500) / 2;
            if (cx0 < 10) cx0 = 10; if (cy0 < 10) cy0 = 10;
            gfx_draw_shadow(cx0, cy0, 780, 500, 16);
            gfx_fill_round_rect(cx0, cy0, 780, 500, 16, 0xFFFFFFFFU);
            /* Top bar inside setup dialog */
            gfx_fill_round_rect_ex(cx0, cy0, 780, 46, 16, 0, is_103_ui() ? 0xFF5BB2F9U : 0xFFF8FAFCU);
            gfx_fill_rect(cx0, cy0 + 45, 780, 1, is_103_ui() ? 0xFF2D93ECU : 0xFFE2E8F0U);
            gfx_draw_text(FONT_14_BLD, cx0 + 20, cy0 + 14, 0xFF0F172AU,
                          is_103_ui() ? (NOVA_BUILD_STR[0] ? "NovaOS " NOVA_BUILD_STR " Setup" : "NovaOS 1.03.5000.2 Setup") : state_tr(&g_state, "setup_title"));
            gfx_draw_text(FONT_12_REG, cx0 + 545, cy0 + 16, is_103_ui() ? 0xFF0F172AU : 0xFF64748BU,
                          is_103_ui() ? (NOVA_BUILD_STR[0] ? NOVA_BUILD_STR " • Bugfix LTS" : "1.03.5000.2 • Bugfix LTS") : "Build 27500 • Bare-Metal 2026-12");

            if (step == 0) {
                gfx_draw_text(FONT_22_BLD, cx0 + 48, cy0 + 70, 0xFF005A9EU, state_tr(&g_state, "lang_hdr"));
                gfx_draw_text(FONT_12_REG, cx0 + 48, cy0 + 102, 0xFF64748BU, state_tr(&g_state, "lang_sub"));
                for (int i = 0; i < 5; i++) {
                    bool sel = (i == lang_idx);
                    gfx_fill_round_rect(cx0 + 48, cy0 + 135 + i * 36, 680, 32, 8, sel ? 0xFF0078D4U : 0xFFF1F5F9U);
                    gfx_draw_text(FONT_14_REG, cx0 + 64, cy0 + 142 + i * 36, sel ? 0xFFFFFFFFU : 0xFF0F172AU, LANG_NAMES[i]);
                }
                ui_draw_button(cx0 + 44, cy0 + 432, 180, 38, state_tr(&g_state, "try_live"), false, false, mx, my);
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
                gfx_draw_text(FONT_22_BLD, cx0 + 48, cy0 + 70, 0xFF005A9EU, state_tr(&g_state, "acct_title"));
                gfx_draw_text(FONT_14_BLD, cx0 + 48, cy0 + 128, 0xFF0F172AU, "Username:");
                ui_draw_input(&user_in, cx0 + 48, cy0 + 155, 680, 38, false);
                gfx_draw_text(FONT_14_BLD, cx0 + 48, cy0 + 218, 0xFF0F172AU, "Optional PIN:");
                ui_draw_input(&pin_in, cx0 + 48, cy0 + 245, 680, 38, false);
                ui_draw_button(cx0 + 44, cy0 + 432, 120, 38, state_tr(&g_state, "back"), false, false, mx, my);
                ui_draw_button(cx0 + 178, cy0 + 432, 220, 38, state_tr(&g_state, "no_thanks"), false, false, mx, my);
                ui_draw_button(cx0 + 616, cy0 + 432, 120, 38, state_tr(&g_state, "next"), true, false, mx, my);
            } else if (step == 5) {
                gfx_draw_text(FONT_22_BLD, cx0 + 48, cy0 + 70, 0xFF005A9EU, state_tr(&g_state, "disk_title"));
                int dc = disk_count();
                if (dc == 0) {
                    gfx_draw_text(FONT_14_REG, cx0 + 48, cy0 + 145, 0xFFDC2626U, "No IDE/AHCI hard disks detected! Attach a virtual disk or choose Try Live Desktop.");
                } else {
                    for (int i = 0; i < dc && i < 4; i++) {
                        const NovaDiskDev *d = disk_get(i);
                        bool sel = (i == sel_disk);
                        char line[160];
                        snprintf(line, sizeof(line), "Drive %d: %s  (%llu MB)  %s  [%s]",
                                 i, d->dev_name, (unsigned long long)d->size_mb, d->model,
                                 d->type == DISK_TYPE_AHCI ? "SATA AHCI" : "ATA IDE");
                        gfx_fill_round_rect(cx0 + 48, cy0 + 135 + i * 54, 680, 44, 8, sel ? 0xFF0078D4U : 0xFFF1F5F9U);
                        gfx_draw_text(FONT_14_REG, cx0 + 64, cy0 + 148 + i * 54, sel ? 0xFFFFFFFFU : 0xFF0F172AU, line);
                    }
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
