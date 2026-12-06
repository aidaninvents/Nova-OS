#include "nova_boot.h"
#include "nova_types.h"
#include "nova_arch.h"
#include "nova_disk.h"
#include "nova_fat32.h"
#include "nova_net.h"
#include "nova_wifi.h"
#include "nova_media.h"
#include "nova_vbox.h"
#include "nova_audio.h"
#include "nova_gfx.h"
#include "nova_state.h"
#include "nova_ui.h"
#include "nova_nosp.h"

NovaBootInfo g_kboot_info;

/* Multiboot2 Tag Parser */
typedef struct __attribute__((packed)) {
    uint32_t type, size;
} Mb2Tag;

typedef struct __attribute__((packed)) {
    uint32_t type, size;
    uint64_t fb_addr;
    uint32_t fb_pitch, fb_width, fb_height;
    uint8_t  fb_bpp, fb_type;
    uint16_t reserved;
} Mb2FbTag;

typedef struct __attribute__((packed)) {
    uint32_t type, size, entry_size, entry_version;
} Mb2MmapHdr;

typedef struct __attribute__((packed)) {
    uint64_t base_addr, length;
    uint32_t type, reserved;
} Mb2MmapEnt;

typedef struct __attribute__((packed)) {
    uint32_t type, size, mod_start, mod_end;
    char cmdline[1];
} Mb2ModTag;

static void init_heap_from_e820(const NovaBootInfo *bi) {
    /* Pick largest usable RAM region strictly above 0x2000000 (32 MiB) */
    uint64_t best_base = 0, best_len = 0;
    uint64_t total_ram = 0;
    for (uint32_t i = 0; i < bi->e820_count; i++) {
        if (bi->e820[i].type != 1) continue;
        uint64_t b = bi->e820[i].base;
        uint64_t l = bi->e820[i].length;
        total_ram += l;
        uint64_t end = b + l;
        if (end <= 0x2000000ULL) continue;
        if (b < 0x2000000ULL) { l = end - 0x2000000ULL; b = 0x2000000ULL; }
        /* Identity map covers 0..4 GiB */
        if (b >= 0xF0000000ULL) continue;
        if (b + l > 0xF0000000ULL) l = 0xF0000000ULL - b;
        if (l > best_len) { best_base = b; best_len = l; }
    }
    if (best_len < 32 * 1024 * 1024ULL) {
        best_base = 0x2000000ULL;
        best_len = 128 * 1024 * 1024ULL;
    }
    g_kboot_info.ram_bytes = total_ram ? total_ram : best_len;
    heap_init(best_base, best_len);
    serial_printf("[MEM] Heap initialized @ 0x%llx (%llu MB free, total RAM=%llu MB)\n",
                  (unsigned long long)best_base, (unsigned long long)(best_len >> 20),
                  (unsigned long long)(g_kboot_info.ram_bytes >> 20));
}

static void boot_kernel_common(void) {
    arch_init();
    init_heap_from_e820(&g_kboot_info);

    /* Ensure high-resolution Auto-Fit display mode (prefer 1280x800 if Bochs/QEMU started smaller) */
    if (g_kboot_info.fb_width < 1024) {
        display_set_mode(1280, 800, &g_kboot_info);
    }
    gfx_init(&g_kboot_info);
    input_set_screen_bounds((int)g_kboot_info.fb_width, (int)g_kboot_info.fb_height);

    /* Early Boot Splash (Classic 1.03 dotted spinner on 1.03.5000.1, Segoe arc spinner on 27500) */
    for (int f = 0; f < 28; f++) {
        gfx_draw_boot_splash(is_103_ui(), f * 2,
#ifdef __i386__
#if NOVA_TARGET_103
                             "Starting NovaOS...",
                             (NOVA_BUILD_STR[0] ? "NovaOS " NOVA_BUILD_STR " • Bare-Metal x86 (32-bit) Bugfix Kernel" : "NovaOS 1.03.5000.2 • Bare-Metal x86 (32-bit) Bugfix Kernel"));
#else
                             g_state.version_label[0] ? g_state.version_label : "Starting Nova OS 2.00 Beta...",
                             "Bare-Metal x86 (32-bit) HAL • Detecting ATA/AHCI, WiFi & e1000");
#endif
#else
#if NOVA_TARGET_103
                             "Starting NovaOS...",
                             (NOVA_BUILD_STR[0] ? "NovaOS " NOVA_BUILD_STR " • Bare-Metal x86_64 Bugfix Kernel" : "NovaOS 1.03.5000.2 • Bare-Metal x86_64 Bugfix Kernel"));
#else
                             g_state.version_label[0] ? g_state.version_label : "Starting Nova OS 2.00 Beta...",
                             "Bare-Metal x86_64 HAL • Detecting ATA/AHCI, WiFi & e1000");
#endif
#endif
        gfx_present();
        if (f == 2) { disk_init(); media_init(); }
        if (f == 8) { net_init(); wifi_init(); vbox_sf_init(); audio_init(); }
        sleep_ms(30);
    }

    /* Check if any physical/virtual ATA/AHCI disk has an installed NovaOS FAT32 filesystem */
    bool installed_disk = false;
    int dc = disk_count();
    for (int i = 0; i < dc; i++) {
        if (fat32_mount(i)) {
            if (vfs_exists("C:\\SYSTEM\\INST.DAT")) {
                installed_disk = true;
                break;
            }
        }
    }

    if (installed_disk && g_kboot_info.boot_source != NOVA_BOOT_SRC_ISO_MB2) {
        state_defaults(&g_state, "en-US");
        state_load(&g_state);
        if (!state_has_app(&g_state, "terminal")) {
            state_add_app(&g_state, "terminal");
            state_save(&g_state);
        }
        /* Keep Chrome.NOSP & Terminal.NOSP unpacked and synced with ISO \apps\ */
        NovaMediaFile afs[24];
        int ac = media_list_dir(MEDIA_DVD, "\\apps", afs, 24);
        for (int i = 0; i < ac; i++) {
            if (afs[i].is_dir) continue;
            if (strcasecmp(afs[i].name, "Terminal.NOSP") == 0 || strcasecmp(afs[i].name, "Chrome.NOSP") == 0) {
                const char *idn = (strcasecmp(afs[i].name, "Terminal.NOSP") == 0) ? "terminal" : "chrome";
                char ep[64];
                snprintf(ep, sizeof(ep), "C:\\Apps\\%s.elf", idn);
                uint8_t *np = NULL; size_t nl = 0;
                if (media_read_file(MEDIA_DVD, afs[i].path, &np, &nl) && np && nl > sizeof(Nosp275Hdr)) {
                    size_t elf_sz = nl - sizeof(Nosp275Hdr);
                    bool need = !vfs_exists(ep);
                    if (!need) {
                        uint8_t *ex = NULL; size_t exl = 0;
                        if (vfs_read_file(ep, &ex, &exl)) {
                            if (exl != elf_sz || memcmp(ex, np + sizeof(Nosp275Hdr), exl) != 0) need = true;
                            free(ex);
                        } else need = true;
                    }
                    if (need) {
                        char aid[32] = {0}, err[64] = {0};
                        vfs_mkdir_p("C:\\Packages"); vfs_mkdir_p("C:\\Apps");
                        char pdst[64]; snprintf(pdst, sizeof(pdst), "C:\\Packages\\%s", afs[i].name);
                        vfs_write_file(pdst, np, nl);
                        nosp_unpack_to_apps(np, nl, aid, sizeof(aid), err, sizeof(err));
                    }
                    free(np);
                }
            }
        }
        wifi_init();
        if (!g_state.display_auto && g_state.disp_w >= 800 && g_state.disp_h >= 600) {
            if (display_set_mode(g_state.disp_w, g_state.disp_h, &g_kboot_info)) gfx_resize(&g_kboot_info);
        }
        bool use_old = is_103_ui() || (strstr(g_state.boot_spinner, "old") != NULL);
        for (int f = 0; f < 30; f++) {
            gfx_draw_boot_splash(use_old, f * 2,
                                 is_103_ui() ? "Starting NovaOS..." : "Loading Nova OS Desktop...",
                                 g_state.version_label);
            gfx_present();
            sleep_ms(25);
        }
        ui_run_desktop(&g_kboot_info);
    } else {
        /* Live / Setup Wizard: mount 32 MiB RamDisk if no installed disk yet */
        const char *iso_lang = g_kboot_info.boot_cmdline[0] ? g_kboot_info.boot_cmdline : "en-US";
        state_defaults(&g_state, iso_lang);
        if (!installed_disk) {
            void *rm = malloc(32ULL * 1024ULL * 1024ULL);
            ramdisk_init(rm, 32ULL * 1024ULL * 1024ULL);
            fat32_format_disk(-1, 64, "NOVALIVE");
            fat32_mount(-1);
            vfs_mkdir_p("C:\\SYSTEM");
            vfs_mkdir_p("C:\\Desktop");
            vfs_mkdir_p("C:\\Documents");
            vfs_mkdir_p("C:\\Downloads");
            vfs_mkdir_p("C:\\Pictures");
            vfs_mkdir_p("C:\\Packages");
            vfs_mkdir_p("C:\\Drivers");
            vfs_mkdir_p("C:\\Shared");
            vfs_mkdir_p("C:\\Apps");
        } else {
            state_load(&g_state);
        }

        if (run_setup_wizard(&g_kboot_info)) {
            if (!state_has_app(&g_state, "terminal")) state_add_app(&g_state, "terminal");
            wifi_init();
            if (!g_state.display_auto && g_state.disp_w >= 800 && g_state.disp_h >= 600) {
                if (display_set_mode(g_state.disp_w, g_state.disp_h, &g_kboot_info)) gfx_resize(&g_kboot_info);
            }
            ui_run_desktop(&g_kboot_info);
        }
    }
    for (;;) cpu_hlt();
}

void kmain_mb2(uint32_t mb2_addr) {
    serial_init();
#if NOVA_TARGET_103
    serial_puts("\n=== NovaOS 1.03.5000.1 Bare-Metal Boot (Multiboot2) ===\n");
#else
    serial_printf("\n=== Nova OS 2.00 Beta %d (Build %d) Bare-Metal Boot (Multiboot2) ===\n", NOVA_BETA_NUM, NOVA_BUILD_NUM);
#endif
    memset(&g_kboot_info, 0, sizeof(g_kboot_info));
    g_kboot_info.magic = NOVA_BOOT_MAGIC;
    g_kboot_info.boot_source = NOVA_BOOT_SRC_ISO_MB2;

    const uint8_t *p = (const uint8_t *)(uintptr_t)(mb2_addr + 8);
    uint32_t tot_sz = *(const uint32_t *)(uintptr_t)mb2_addr;
    const uint8_t *end = (const uint8_t *)(uintptr_t)mb2_addr + tot_sz;

    while (p + 8 <= end) {
        const Mb2Tag *tag = (const Mb2Tag *)p;
        if (tag->type == 0) break;
        if (tag->type == 1 && tag->size > 8) { /* cmdline */
            snprintf(g_kboot_info.boot_cmdline, sizeof(g_kboot_info.boot_cmdline), "%s", (const char *)(p + 8));
        } else if (tag->type == 3 && tag->size >= sizeof(Mb2ModTag)) { /* bootpack module */
            const Mb2ModTag *mt = (const Mb2ModTag *)p;
            g_kboot_info.initrd_addr = mt->mod_start;
            g_kboot_info.initrd_size = (mt->mod_end > mt->mod_start) ? (mt->mod_end - mt->mod_start) : 0;
        } else if (tag->type == 6 && tag->size >= sizeof(Mb2MmapHdr)) { /* mmap */
            const Mb2MmapHdr *mh = (const Mb2MmapHdr *)p;
            const uint8_t *ep = p + sizeof(Mb2MmapHdr);
            while (ep + mh->entry_size <= p + tag->size && g_kboot_info.e820_count < 64) {
                const Mb2MmapEnt *e = (const Mb2MmapEnt *)ep;
                NovaE820Entry *dst = &g_kboot_info.e820[g_kboot_info.e820_count++];
                dst->base = e->base_addr; dst->length = e->length; dst->type = e->type;
                ep += mh->entry_size;
            }
        } else if (tag->type == 8 && tag->size >= sizeof(Mb2FbTag)) { /* framebuffer */
            const Mb2FbTag *fb = (const Mb2FbTag *)p;
            g_kboot_info.fb_addr   = fb->fb_addr;
            g_kboot_info.fb_width  = fb->fb_width;
            g_kboot_info.fb_height = fb->fb_height;
            g_kboot_info.fb_pitch  = fb->fb_pitch;
            g_kboot_info.fb_bpp    = fb->fb_bpp;
            g_kboot_info.fb_is_bgr = 1;
        }
        p += ((tag->size + 7U) & ~7U);
    }
    boot_kernel_common();
}

void kmain_direct(NovaBootInfo *bi) {
    serial_init();
#if NOVA_TARGET_103
    serial_printf("\n=== NovaOS %s Bare-Metal Boot (src=%u) ===\n",
                  NOVA_BUILD_STR, bi ? bi->boot_source : 99);
#else
    serial_printf("\n=== Nova OS 2.00 Beta %d (Build %d) Bare-Metal Boot (src=%u) ===\n",
                  NOVA_BETA_NUM, NOVA_BUILD_NUM, bi ? bi->boot_source : 99);
#endif
    if (bi && bi->magic == NOVA_BOOT_MAGIC) {
        memcpy(&g_kboot_info, bi, sizeof(g_kboot_info));
    }
    boot_kernel_common();
}
