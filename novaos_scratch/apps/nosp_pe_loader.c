#include "nova_nosp.h"
#include "nova_ui.h"
#include "nova_fat32.h"
#include "nova_net.h"
#include "nova_disk.h"
#include "nova_arch.h"
#include "nova_gfx.h"
#include "nova_audio.h"
#include "nova_media.h"

extern NovaBootInfo g_kboot_info;

/* ---------------- ELF32 / ELF64 Relocation / Loader ---------------- */
typedef struct __attribute__((packed)) {
    uint8_t  e_ident[16];
    uint16_t e_type, e_machine;
    uint32_t e_version;
    uint32_t e_entry, e_phoff, e_shoff, e_flags;
    uint16_t e_ehsize, e_phentsize, e_phnum, e_shentsize, e_shnum, e_shstrndx;
} Elf32_Ehdr;

typedef struct __attribute__((packed)) {
    uint32_t p_type, p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_flags, p_align;
} Elf32_Phdr;

typedef struct __attribute__((packed)) {
    int32_t  d_tag;
    uint32_t d_val;
} Elf32_Dyn;

typedef struct __attribute__((packed)) {
    uint32_t r_offset, r_info;
} Elf32_Rel;

typedef struct __attribute__((packed)) {
    uint8_t  e_ident[16];
    uint16_t e_type, e_machine;
    uint32_t e_version;
    uint64_t e_entry, e_phoff, e_shoff;
    uint32_t e_flags;
    uint16_t e_ehsize, e_phentsize, e_phnum, e_shentsize, e_shnum, e_shstrndx;
} Elf64_Ehdr;

typedef struct __attribute__((packed)) {
    uint32_t p_type, p_flags;
    uint64_t p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_align;
} Elf64_Phdr;

typedef struct __attribute__((packed)) {
    int64_t  d_tag;
    uint64_t d_val;
} Elf64_Dyn;

typedef struct __attribute__((packed)) {
    uint64_t r_offset, r_info;
    int64_t  r_addend;
} Elf64_Rela;

static uint8_t *g_nosp_tls_buf = NULL;

static inline void nosp_write_fs_base(uint64_t base) {
#if !defined(__i386__)
    uint32_t lo = (uint32_t)(base & 0xFFFFFFFFULL);
    uint32_t hi = (uint32_t)(base >> 32);
    __asm__ volatile("wrmsr" :: "c"(0xC0000100U), "a"(lo), "d"(hi));
#else
    (void)base;
#endif
}

static char g_cur_arg[256] = {0};
static char g_pending_chrome_url[320] = {0};

static void loader_cpuid_brand(char *out, size_t sz) {
    uint32_t regs[12] = {0};
    uint32_t max_ext = 0;
    __asm__ volatile("cpuid" : "=a"(max_ext) : "a"(0x80000000U) : "rbx", "rcx", "rdx");
    if (max_ext >= 0x80000004U) {
        for (uint32_t i = 0; i < 3; i++) {
            __asm__ volatile("cpuid"
                             : "=a"(regs[i*4+0]), "=b"(regs[i*4+1]), "=c"(regs[i*4+2]), "=d"(regs[i*4+3])
                             : "a"(0x80000002U + i));
        }
        char raw[49];
        memcpy(raw, regs, 48);
        raw[48] = '\0';
        const char *p = raw;
        while (*p == ' ') p++;
        snprintf(out, sz, "%s", p);
    } else {
#ifdef __i386__
        snprintf(out, sz, "x86 (32-bit) Processor");
#else
        snprintf(out, sz, "x86_64 Processor");
#endif
    }
}

static void *api_win_create(const char *id, const char *title, int w, int h,
                            void *ud, void *rcb, void *ecb, void *ccb) {
    return ui_create_window(id, title, w, h, ud, (WinRenderFn)rcb, (WinEventFn)ecb, (WinCloseFn)ccb);
}
static void api_win_close(void *win) { ui_close_window((NovaWin *)win); }
static void api_draw_btn(int x, int y, int w, int h, const char *lbl, int pri, int mx, int my) {
    ui_draw_button(x, y, w, h, lbl, pri != 0, strcmp(g_state.theme, "dark") == 0, mx, my);
}
static void api_draw_text(int fid, int x, int y, uint32_t col, const char *s) {
    gfx_draw_text((NovaFontId)fid, x, y, col, s);
}
static int api_meas_text(int fid, const char *s) { return gfx_measure_text((NovaFontId)fid, s); }
static bool api_is_dark(void) { return strcmp(g_state.theme, "dark") == 0; }
static bool api_http(const char *url, uint8_t **d, size_t *sz, int *st, char *err, size_t esz) {
    return net_http_get(url, d, sz, st, NULL, NULL, err, esz);
}
static bool api_ping(const char *host, int *rtt) {
    uint32_t ip = 0;
    return net_dns_resolve(host, &ip) && net_ping(ip, rtt);
}
static int api_vfs_list(const char *path, void *entries, int max_n) {
    return vfs_list_dir(path, (VfsEntry *)entries, max_n);
}
static void api_disk_info(int idx, char *out, size_t sz) {
    const NovaDiskDev *d = disk_get(idx);
    if (!d) out[0] = '\0';
    else snprintf(out, sz, "%s (%llu MB, %s)", d->dev_name, (unsigned long long)d->size_mb, d->model);
}
static void api_rtc(int *y, int *mo, int *d, int *h, int *mi, int *s) {
    NovaRtcTime t; state_local_time(&g_state, &t);
    if (y) *y = t.year;
    if (mo) *mo = t.month;
    if (d) *d = t.day;
    if (h) *h = t.hour;
    if (mi) *mi = t.minute;
    if (s) *s = t.second;
}
static const char *api_arg(void) { return g_cur_arg; }
static void api_draw_argb(int x, int y, int w, int h, const uint32_t *argb) {
    if (!argb || w <= 0 || h <= 0) return;
    NovaImg im = {w, h, (uint32_t *)(uintptr_t)argb};
    gfx_draw_img(&im, x, y);
}

static int api_app_ctl(const char *cmd, const char *arg, char *out, size_t osz) {
    if (!cmd) return -1;
    char eol_dt[16] = {0};
    int dleft = state_days_to_eol(g_state.build, NULL, eol_dt, sizeof(eol_dt));
    if (strcmp(cmd, "appshop_revive") == 0) {
        g_state.appshop_revived = true;
        state_save(&g_state);
        ui_launch_app("appstore", NULL);
        if (out && osz) snprintf(out, osz, "App Shop revived for build %s (EOL %s). Opening App Shop...", g_state.build, eol_dt);
        return 0;
    }
    if (strcmp(cmd, "appshop_lock") == 0) {
        g_state.appshop_revived = false;
        state_save(&g_state);
        if (out && osz) snprintf(out, osz, "App Shop EOL lock restored (build %s, %d days to EOL %s).", g_state.build, dleft, eol_dt);
        return 0;
    }
    if (strcmp(cmd, "appshop_status") == 0 || strcmp(cmd, "eol_status") == 0) {
        const char *st = (dleft < 0) ? (g_state.appshop_revived ? "REVIVED (Override Active)" : "CLOSED (EOL Ended)")
                                     : (dleft <= 7 ? "OPEN (EOL <= 7d Warning)" : "OPEN (Supported)");
        if (out && osz) {
            snprintf(out, osz,
                     "Build: %s | Patch: %s\nRegular EOL: %s (%s%d days)\nApp Shop: %s | Final Update: %s",
                     g_state.build, g_state.security_patch, eol_dt,
                     dleft < 0 ? "" : "+", dleft, st,
                     (strncmp(g_state.build, "1.00", 4) == 0 || strncmp(g_state.build, "1.01", 4) == 0 ||
                      (strncmp(g_state.build, "1.02", 4) == 0 && !strstr(g_state.build, ".1")))
                         ? ".1 Minimal Security Update (Update + Notifications)"
                         : "Security Update / Rollup");
        }
        return dleft;
    }
    if (strcmp(cmd, "eol_update") == 0) {
        ui_launch_app("settings", "update");
        if (out && osz) snprintf(out, osz, "Opening Settings -> Update for %s (EOL %s)...", g_state.build, eol_dt);
        return 0;
    }
    if (strcmp(cmd, "ver") == 0) {
        if (out && osz) snprintf(out, osz, "%s (Build %s, Patch %s, EOL %s)", g_state.version_label, g_state.build, g_state.security_patch, eol_dt);
        return 0;
    }
    if (strcmp(cmd, "open_app") == 0 && arg && *arg) {
        char id[48]; snprintf(id, sizeof(id), "%s", arg);
        for (int i = 0; id[i]; i++) if (id[i] >= 'A' && id[i] <= 'Z') id[i] += 32;
        size_t l = strlen(id);
        if (l > 5 && strcmp(id + l - 5, ".nosp") == 0) id[l - 5] = '\0';
        if (strcmp(id, "appshop") == 0) snprintf(id, sizeof(id), "appstore");
        ui_launch_app(id, NULL);
        if (out && osz) snprintf(out, osz, "Launched %s.", id);
        return 0;
    }
    if (strcmp(cmd, "run_setup") == 0) {
        run_setup_wizard_from_source(&g_kboot_info, true);
        if (out && osz) snprintf(out, osz, "Setup wizard finished.");
        return 0;
    }
    if (strcmp(cmd, "poll_chrome_nav") == 0) {
        if (g_pending_chrome_url[0]) {
            if (out && osz) snprintf(out, osz, "%s", g_pending_chrome_url);
            g_pending_chrome_url[0] = '\0';
            return 1;
        }
        if (out && osz) out[0] = '\0';
        return 0;
    }
    if (strcmp(cmd, "sys_specs") == 0) {
        char cpu[64];
        loader_cpuid_brand(cpu, sizeof(cpu));
        uint64_t tot = 0, fr = 0;
        vfs_stat(&tot, &fr, NULL, 0);
        uint64_t ram_mb = g_kboot_info.ram_bytes >> 20;
#ifdef __i386__
        const char *arch_s = "x86 (32-bit)";
#else
        const char *arch_s = "x86_64 (64-bit)";
#endif
        if (out && osz) {
            snprintf(out, osz, "ram_mb=%llu|cpu=%s|arch=%s|build=%s|disk_mb=%llu|disk_free_mb=%llu|tpm=None Required",
                     (unsigned long long)ram_mb, cpu, arch_s, g_state.build,
                     (unsigned long long)(tot >> 20), (unsigned long long)(fr >> 20));
        }
        return 0;
    }
    if (strcmp(cmd, "download_to_file") == 0 && arg && *arg) {
        char url_buf[512];
        const char *nl = strchr(arg, '\n');
        const char *dst = nl ? (nl + 1) : NULL;
        size_t ul = nl ? (size_t)(nl - arg) : strlen(arg);
        if (ul >= sizeof(url_buf)) ul = sizeof(url_buf) - 1;
        memcpy(url_buf, arg, ul);
        url_buf[ul] = '\0';
        char saved[256] = {0}, err[128] = {0};
        uint64_t bytes = 0;
        if (net_http_download_to_vfs(url_buf, (dst && *dst) ? dst : NULL, saved, sizeof(saved), &bytes, NULL, NULL, err, sizeof(err))) {
            char tmsg[220], bstr[32];
            uint32_t bhi = (uint32_t)(bytes / 1000000000ULL), blo = (uint32_t)(bytes % 1000000000ULL);
            if (bhi > 0) snprintf(bstr, sizeof(bstr), "%u%09u", bhi, blo);
            else snprintf(bstr, sizeof(bstr), "%u", blo);
            uint32_t kb = (uint32_t)((bytes + 1023ULL) / 1024ULL);
            if (bytes >= (1024ULL * 1024ULL * 1024ULL)) {
                uint32_t g10 = (uint32_t)((bytes * 10ULL) >> 30);
                snprintf(tmsg, sizeof(tmsg), "Saved %s (%u.%u GB)", saved, g10 / 10U, g10 % 10U);
            } else {
                snprintf(tmsg, sizeof(tmsg), "Saved %s (%u KB)", saved, kb);
            }
            ui_show_toast("Download Complete", tmsg, 5000);
            if (out && osz) snprintf(out, osz, "OK|%s|%s", saved, bstr);
            return 0;
        }
        if (out && osz) snprintf(out, osz, "ERR|%s", err[0] ? err : "Download failed");
        return -1;
    }
    if (strcmp(cmd, "open_downloads") == 0) {
        vfs_mkdir_p("C:\\Downloads");
        ui_launch_app("files", "C:\\Downloads");
        return 0;
    }
    return -1;
}

static const NovaAppApi g_api = {
    0x27503U, malloc, free, serial_printf, timer_ms,
    api_win_create, api_win_close, gfx_fill_rect_alpha, gfx_fill_round_rect,
    api_draw_text, api_meas_text, api_draw_btn, input_get_mouse, api_is_dark,
    vfs_read_file, vfs_write_file, api_vfs_list, vfs_mkdir_p, vfs_delete,
    api_http, api_ping, api_disk_info, api_rtc, api_arg,
    gfx_clip_push, gfx_clip_pop, gfx_blend_pixel,
    jpeg_decode_argb, img_scale_bilinear, api_draw_argb, audio_play_pcm16, audio_play_chime,
    api_app_ctl
};

const NovaAppApi *nosp_get_api(void) { return &g_api; }

bool nosp_unpack_to_path(const uint8_t *pkg, size_t pkg_len, const char *dir, const char *ext,
                         char *id_out, size_t isz, char *err, size_t esz) {
    if (!pkg || pkg_len < sizeof(Nosp275Hdr)) {
        snprintf(err, esz, "Package too small");
        return false;
    }
    const Nosp275Hdr *h = (const Nosp275Hdr *)pkg;
    if (memcmp(h->magic, NOSP275_MAGIC, 7) != 0) {
        snprintf(err, esz, "Invalid NOSP275 magic");
        return false;
    }
    if (sizeof(Nosp275Hdr) + h->elf_size > pkg_len || h->elf_size < 64) {
        snprintf(err, esz, "Truncated ELF payload");
        return false;
    }
    if (!h->id[0] || strstr(h->id, "..") != NULL || strchr(h->id, '/') || strchr(h->id, '\\')) {
        snprintf(err, esz, "Unsafe package ID");
        return false;
    }
    const uint8_t *elf = pkg + sizeof(Nosp275Hdr);
    if (elf[0] != 0x7F || elf[1] != 'E' || elf[2] != 'L' || elf[3] != 'F') {
        snprintf(err, esz, "Payload is not ELF");
        return false;
    }
    vfs_mkdir_p(dir);
    char path[160];
    snprintf(path, sizeof(path), "%s\\%s.%s", dir, h->id, ext ? ext : "elf");
    if (!vfs_write_file(path, elf, h->elf_size)) {
        snprintf(err, esz, "FAT32 write failed for %s", path);
        return false;
    }
    if (id_out && isz > 0) snprintf(id_out, isz, "%s", h->id);
    return true;
}

bool nosp_unpack_to_apps(const uint8_t *pkg, size_t pkg_len, char *id_out, size_t isz, char *err, size_t esz) {
    return nosp_unpack_to_path(pkg, pkg_len, "C:\\Apps", "elf", id_out, isz, err, esz);
}

bool nosp_launch_elf(const char *app_id, const char *arg) {
    NovaWin *ex = ui_find_window(app_id);
    if (ex) {
        if (strcmp(app_id, "chrome") == 0 && arg && *arg) {
            snprintf(g_pending_chrome_url, sizeof(g_pending_chrome_url), "%s", arg);
        }
        ui_focus_window(ex);
        return true;
    }

    uint8_t *raw = NULL; size_t len = 0;
    char path[128];
    snprintf(path, sizeof(path), "C:\\Apps\\%s.elf", app_id);
    if (!vfs_exists(path)) {
        NovaMediaFile afs[32];
        NovaMediaKind mks[2] = { MEDIA_DVD, MEDIA_USB };
        for (int mi = 0; mi < 2 && !vfs_exists(path) && !raw; mi++) {
            int ac = media_list_dir(mks[mi], "\\apps", afs, 32);
            for (int i = 0; i < ac; i++) {
                if (afs[i].is_dir) continue;
                uint8_t *pkg = NULL; size_t plen = 0;
                if (media_read_file(mks[mi], afs[i].path, &pkg, &plen) && pkg && plen > sizeof(Nosp275Hdr)) {
                    const Nosp275Hdr *nh = (const Nosp275Hdr *)pkg;
                    if (memcmp(nh->magic, NOSP275_MAGIC, 7) == 0 && strcasecmp(nh->id, app_id) == 0 &&
                        sizeof(Nosp275Hdr) + nh->elf_size <= plen) {
                        char aid[32] = {0}, err[64] = {0};
                        if (!nosp_unpack_to_apps(pkg, plen, aid, sizeof(aid), err, sizeof(err))) {
                            raw = (uint8_t *)malloc(nh->elf_size);
                            if (raw) {
                                memcpy(raw, pkg + sizeof(Nosp275Hdr), nh->elf_size);
                                len = nh->elf_size;
                            }
                        }
                        free(pkg);
                        break;
                    }
                    free(pkg);
                }
            }
        }
    }
    if (!raw && !vfs_read_file(path, &raw, &len)) return false;

#ifdef __i386__
    if (len < sizeof(Elf32_Ehdr)) { free(raw); return false; }
    const Elf32_Ehdr *eh = (const Elf32_Ehdr *)raw;
    if (eh->e_ident[0] != 0x7F || eh->e_ident[1] != 'E' || eh->e_ident[2] != 'L' || eh->e_ident[3] != 'F' ||
        eh->e_ident[4] != 1 || eh->e_machine != 3) {
        free(raw); return false;
    }
    if (eh->e_phoff >= len || eh->e_phoff + (uint32_t)eh->e_phnum * sizeof(Elf32_Phdr) > len) {
        free(raw); return false;
    }
    uint32_t min_v = ~0U, max_v = 0;
    const Elf32_Phdr *ph = (const Elf32_Phdr *)(raw + eh->e_phoff);
    const Elf32_Phdr *dyn_ph = NULL;
    const Elf32_Phdr *tls_ph = NULL;
    for (int i = 0; i < eh->e_phnum; i++) {
        if (ph[i].p_type == 1) {
            if (ph[i].p_filesz > ph[i].p_memsz || ph[i].p_offset + ph[i].p_filesz > len) { free(raw); return false; }
            if (ph[i].p_vaddr < min_v) min_v = ph[i].p_vaddr;
            if (ph[i].p_vaddr + ph[i].p_memsz > max_v) max_v = ph[i].p_vaddr + ph[i].p_memsz;
        } else if (ph[i].p_type == 2) dyn_ph = &ph[i];
        else if (ph[i].p_type == 7) tls_ph = &ph[i];
    }
    if (max_v <= min_v || max_v - min_v > 64 * 1024 * 1024 || eh->e_entry < min_v || eh->e_entry >= max_v) {
        free(raw); return false;
    }
    size_t img_sz = (size_t)(max_v - min_v + 4096);
    uint8_t *raw_mem = calloc(1, img_sz + 4096);
    if (!raw_mem) { free(raw); return false; }
    uint8_t *mem = (uint8_t *)(((uintptr_t)raw_mem + 4095) & ~(uintptr_t)4095);
    uint32_t load_bias = (eh->e_type == 3) ? ((uint32_t)(uintptr_t)mem - min_v) : 0;
    for (int i = 0; i < eh->e_phnum; i++) {
        if (ph[i].p_type == 1 && ph[i].p_offset + ph[i].p_filesz <= len) {
            uint8_t *dst = (eh->e_type == 3) ? (mem + (ph[i].p_vaddr - min_v)) : (uint8_t *)(uintptr_t)ph[i].p_vaddr;
            memcpy(dst, raw + ph[i].p_offset, (size_t)ph[i].p_filesz);
        }
    }
    uint32_t init_arr_v = 0, init_arr_sz = 0;
    if (eh->e_type == 3 && dyn_ph) {
        const Elf32_Dyn *dyn = (const Elf32_Dyn *)(mem + (dyn_ph->p_vaddr - min_v));
        uint32_t rel_v = 0, rel_sz = 0;
        for (; dyn->d_tag != 0; dyn++) {
            if (dyn->d_tag == 17 /* DT_REL */) rel_v = dyn->d_val;
            else if (dyn->d_tag == 18 /* DT_RELSZ */) rel_sz = dyn->d_val;
            else if (dyn->d_tag == 25 /* DT_INIT_ARRAY */) init_arr_v = dyn->d_val;
            else if (dyn->d_tag == 27 /* DT_INIT_ARRAYSZ */) init_arr_sz = dyn->d_val;
        }
        if (rel_v && rel_sz) {
            const Elf32_Rel *rel = (const Elf32_Rel *)(mem + (rel_v - min_v));
            size_t cnt = (size_t)(rel_sz / sizeof(Elf32_Rel));
            for (size_t i = 0; i < cnt; i++) {
                uint8_t rt = (uint8_t)(rel[i].r_info & 0xFFU);
                if (rt == 8 /* R_386_RELATIVE */ || rt == 1 /* R_386_32 */) {
                    uint32_t *slot = (uint32_t *)(mem + (rel[i].r_offset - min_v));
                    *slot += load_bias;
                }
            }
        }
    }
    if (tls_ph && tls_ph->p_memsz > 0 && tls_ph->p_memsz <= 65536) {
        size_t align = (size_t)(tls_ph->p_align >= 8 ? tls_ph->p_align : 8);
        size_t real_span = ((size_t)tls_ph->p_memsz + align - 1) & ~(align - 1);
        size_t pre = (real_span > 256) ? real_span : 256;
        uint8_t *tbuf = (uint8_t *)calloc(1, pre + 256);
        if (tbuf) {
            uint8_t *tp = (uint8_t *)(((uintptr_t)(tbuf + pre + 63)) & ~(uintptr_t)63);
            if (tls_ph->p_filesz > 0 && tls_ph->p_offset + tls_ph->p_filesz <= len) {
                memcpy(tp - real_span, raw + tls_ph->p_offset, (size_t)tls_ph->p_filesz);
            }
            *(uint32_t *)tp = (uint32_t)(uintptr_t)tp;
            arch_set_tls_base32((uint32_t)(uintptr_t)tp);
            if (g_nosp_tls_buf) free(g_nosp_tls_buf);
            g_nosp_tls_buf = tbuf;
        }
    }
    if (init_arr_v && init_arr_sz >= 4) {
        const uint32_t *ctors = (const uint32_t *)(mem + (init_arr_v - min_v));
        size_t n_ctors = (size_t)(init_arr_sz / 4);
        for (size_t i = 0; i < n_ctors; i++) {
            if (ctors[i] && ctors[i] != ~0U) {
                void (*ctor)(void) = (void (*)(void))(uintptr_t)ctors[i];
                ctor();
            }
        }
    }
    uint32_t entry = load_bias + eh->e_entry;
    free(raw);
    snprintf(g_cur_arg, sizeof(g_cur_arg), "%s", arg ? arg : "");
    typedef void (*ElfAppEntry)(const NovaAppApi *, const char *);
    ElfAppEntry fn = (ElfAppEntry)(uintptr_t)entry;
    serial_printf("[NOSP] Launching %s (ELF32 entry=%p)\n", path, (void *)(uintptr_t)entry);
    fn(&g_api, g_cur_arg);
    return true;
#else
    if (len < sizeof(Elf64_Ehdr)) { free(raw); return false; }

    const Elf64_Ehdr *eh = (const Elf64_Ehdr *)raw;
    if (eh->e_ident[0] != 0x7F || eh->e_ident[1] != 'E' || eh->e_ident[2] != 'L' || eh->e_ident[3] != 'F' ||
        eh->e_ident[4] != 2 || eh->e_machine != 0x3E) {
        free(raw); return false;
    }

    if (eh->e_phoff >= len || eh->e_phoff + (uint64_t)eh->e_phnum * sizeof(Elf64_Phdr) > len) {
        free(raw); return false;
    }
    uint64_t min_v = ~0ULL, max_v = 0;
    const Elf64_Phdr *ph = (const Elf64_Phdr *)(raw + eh->e_phoff);
    const Elf64_Phdr *dyn_ph = NULL;
    const Elf64_Phdr *tls_ph = NULL;
    for (int i = 0; i < eh->e_phnum; i++) {
        if (ph[i].p_type == 1 /* PT_LOAD */) {
            if (ph[i].p_filesz > ph[i].p_memsz || ph[i].p_offset + ph[i].p_filesz > len) {
                free(raw); return false;
            }
            if (ph[i].p_vaddr < min_v) min_v = ph[i].p_vaddr;
            if (ph[i].p_vaddr + ph[i].p_memsz > max_v) max_v = ph[i].p_vaddr + ph[i].p_memsz;
        } else if (ph[i].p_type == 2 /* PT_DYNAMIC */) {
            dyn_ph = &ph[i];
        } else if (ph[i].p_type == 7 /* PT_TLS */) {
            tls_ph = &ph[i];
        }
    }
    if (max_v <= min_v || max_v - min_v > 64 * 1024 * 1024 || eh->e_entry < min_v || eh->e_entry >= max_v) {
        free(raw); return false;
    }

    /* Support PIE ET_DYN (e_type == 3) relocatable into heap */
    size_t img_sz = (size_t)(max_v - min_v + 4096);
    uint8_t *raw_mem = calloc(1, img_sz + 4096);
    if (!raw_mem) { free(raw); return false; }
    uint8_t *mem = (uint8_t *)(((uintptr_t)raw_mem + 4095) & ~(uintptr_t)4095);
    uint64_t load_bias = (eh->e_type == 3) ? ((uint64_t)(uintptr_t)mem - min_v) : 0;
    uint8_t *dest_base = (eh->e_type == 3) ? (uint8_t *)(uintptr_t)load_bias : NULL;

    for (int i = 0; i < eh->e_phnum; i++) {
        if (ph[i].p_type == 1 && ph[i].p_offset + ph[i].p_filesz <= len) {
            uint8_t *dst = (eh->e_type == 3) ? (mem + (ph[i].p_vaddr - min_v))
                                             : (uint8_t *)(uintptr_t)ph[i].p_vaddr;
            memcpy(dst, raw + ph[i].p_offset, (size_t)ph[i].p_filesz);
        }
    }

    /* Apply R_X86_64_RELATIVE relocations & locate C++ .init_array if PIE */
    uint64_t init_arr_v = 0, init_arr_sz = 0;
    if (eh->e_type == 3 && dyn_ph) {
        const Elf64_Dyn *dyn = (const Elf64_Dyn *)(mem + (dyn_ph->p_vaddr - min_v));
        uint64_t rela_v = 0, rela_sz = 0;
        for (; dyn->d_tag != 0; dyn++) {
            if (dyn->d_tag == 7 /* DT_RELA */) rela_v = dyn->d_val;
            else if (dyn->d_tag == 8 /* DT_RELASZ */) rela_sz = dyn->d_val;
            else if (dyn->d_tag == 25 /* DT_INIT_ARRAY */) init_arr_v = dyn->d_val;
            else if (dyn->d_tag == 27 /* DT_INIT_ARRAYSZ */) init_arr_sz = dyn->d_val;
        }
        if (rela_v && rela_sz) {
            const Elf64_Rela *rel = (const Elf64_Rela *)(mem + (rela_v - min_v));
            size_t cnt = (size_t)(rela_sz / sizeof(Elf64_Rela));
            for (size_t i = 0; i < cnt; i++) {
                if ((rel[i].r_info & 0xFFFFFFFFU) == 8 /* R_X86_64_RELATIVE */) {
                    uint64_t *slot = (uint64_t *)(mem + (rel[i].r_offset - min_v));
                    *slot = load_bias + (uint64_t)rel[i].r_addend;
                }
            }
        }
    }
    (void)dest_base;

    /* Set up ELF Variant II TLS block (%fs:0 = tp, .tdata/.tbss at negative offsets)
     * and keep it resident because GUI .NOSP callbacks run after app_main returns. */
    if (tls_ph && tls_ph->p_memsz > 0 && tls_ph->p_memsz <= 65536) {
        size_t align = (size_t)(tls_ph->p_align >= 8 ? tls_ph->p_align : 8);
        size_t real_span = ((size_t)tls_ph->p_memsz + align - 1) & ~(align - 1);
        size_t pre = (real_span > 256) ? real_span : 256;
        uint8_t *tbuf = (uint8_t *)calloc(1, pre + 256);
        if (tbuf) {
            uint8_t *tp = (uint8_t *)(((uintptr_t)(tbuf + pre + 63)) & ~(uintptr_t)63);
            if (tls_ph->p_filesz > 0 && tls_ph->p_offset + tls_ph->p_filesz <= len) {
                memcpy(tp - real_span, raw + tls_ph->p_offset, (size_t)tls_ph->p_filesz);
            }
            *(uint64_t *)tp = (uint64_t)(uintptr_t)tp;
            nosp_write_fs_base((uint64_t)(uintptr_t)tp);
            if (g_nosp_tls_buf) free(g_nosp_tls_buf);
            g_nosp_tls_buf = tbuf;
        }
    }

    if (init_arr_v && init_arr_sz >= 8) {
        const uint64_t *ctors = (const uint64_t *)(mem + (init_arr_v - min_v));
        size_t n_ctors = (size_t)(init_arr_sz / 8);
        for (size_t i = 0; i < n_ctors; i++) {
            if (ctors[i] && ctors[i] != ~(uint64_t)0) {
                void (*ctor)(void) = (void (*)(void))(uintptr_t)ctors[i];
                ctor();
            }
        }
    }

    uint64_t entry = load_bias + eh->e_entry;
    free(raw);

    snprintf(g_cur_arg, sizeof(g_cur_arg), "%s", arg ? arg : "");
    typedef void (*ElfAppEntry)(const NovaAppApi *, const char *);
    ElfAppEntry fn = (ElfAppEntry)(uintptr_t)entry;
    serial_printf("[NOSP] Launching %s (ELF64 entry=%p)\n", path, (void *)(uintptr_t)entry);
    fn(&g_api, g_cur_arg);
    return true;
#endif
}

/* ============================================================================
 * Real PE32 / PE32+ Windows .EXE Inspector & Mini Win32 Subset Executor
 * ============================================================================ */
static inline uint16_t rd16(const uint8_t *p) { uint16_t v; memcpy(&v, p, 2); return v; }
static inline uint32_t rd32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static inline uint64_t rd64(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }

static uint32_t pe_rva_to_off(const uint8_t *buf, size_t len, uint32_t sec_off, int nsec, uint32_t rva) {
    for (int i = 0; i < nsec; i++) {
        uint32_t o = sec_off + (uint32_t)i * 40;
        if (o + 40 > len) break;
        uint32_t va = rd32(buf + o + 12), vsz = rd32(buf + o + 8);
        uint32_t raw_sz = rd32(buf + o + 16), raw_ptr = rd32(buf + o + 20);
        uint32_t span = (vsz > raw_sz) ? vsz : raw_sz;
        if (rva >= va && rva < va + span) return raw_ptr + (rva - va);
    }
    return 0;
}

static const char *SUPPORTED_WIN32_APIS[] = {
    "ExitProcess", "GetStdHandle", "WriteFile", "WriteConsoleA", "GetTickCount",
    "Sleep", "GetLastError", "GetModuleHandleA", "GetCommandLineA", "GetProcessHeap",
    "HeapAlloc", "HeapFree", "VirtualAlloc", "MessageBoxA", "puts", "printf", "exit", NULL
};

static bool is_api_supported(const char *name) {
    for (int i = 0; SUPPORTED_WIN32_APIS[i]; i++) {
        if (strcmp(SUPPORTED_WIN32_APIS[i], name) == 0) return true;
    }
    return false;
}

bool pe_inspect_buffer(const uint8_t *buf, size_t len, PeInspectInfo *out) {
    memset(out, 0, sizeof(*out));
    if (!buf || len < 0x100 || rd16(buf) != 0x5A4D /* MZ */) {
        snprintf(out->summary, sizeof(out->summary), "Not a valid DOS/PE executable (missing MZ signature).");
        return false;
    }
    uint32_t pe_off = rd32(buf + 0x3C);
    if (pe_off + 24 > len || rd32(buf + pe_off) != 0x00004550U /* PE\0\0 */) {
        snprintf(out->summary, sizeof(out->summary), "Missing PE\\0\\0 NT header.");
        return false;
    }
    uint16_t mach = rd16(buf + pe_off + 4);
    uint16_t nsec = rd16(buf + pe_off + 6);
    uint16_t opt_sz = rd16(buf + pe_off + 20);
    uint32_t opt_off = pe_off + 24;
    if (opt_off + opt_sz > len || opt_sz < 96) {
        snprintf(out->summary, sizeof(out->summary), "Truncated PE Optional Header.");
        return false;
    }

    uint16_t magic = rd16(buf + opt_off);
    out->valid_pe = true;
    out->machine = mach;
    out->num_sections = nsec;
    out->is_64bit = (magic == 0x20B);
    out->entry_rva = rd32(buf + opt_off + 16);
    out->image_base = out->is_64bit ? rd64(buf + opt_off + 24) : rd32(buf + opt_off + 28);
    out->image_size = rd32(buf + opt_off + 56);

    uint32_t dd_off = out->is_64bit ? (opt_off + 112) : (opt_off + 96);
    uint32_t sec_off = opt_off + opt_sz;
    uint32_t imp_rva = (dd_off + 16 <= len) ? rd32(buf + dd_off + 8) : 0;

    out->can_run_native_win32 = out->is_64bit;
    if (imp_rva) {
        uint32_t ioff = pe_rva_to_off(buf, len, sec_off, nsec, imp_rva);
        while (ioff && ioff + 20 <= len) {
            uint32_t name_rva = rd32(buf + ioff + 12);
            if (!name_rva) break;
            uint32_t noff = pe_rva_to_off(buf, len, sec_off, nsec, name_rva);
            if (noff && noff < len && out->dll_count < 24) {
                snprintf(out->dlls[out->dll_count++], 48, "%s", (const char *)(buf + noff));
            }
            uint32_t ilt_rva = rd32(buf + ioff + 0);
            if (!ilt_rva) ilt_rva = rd32(buf + ioff + 16);
            uint32_t ilt_off = pe_rva_to_off(buf, len, sec_off, nsec, ilt_rva);
            while (ilt_off) {
                if (out->is_64bit) {
                    if (ilt_off + 8 > len) break;
                    uint64_t tv = rd64(buf + ilt_off);
                    if (!tv) break;
                    if (!(tv & (1ULL << 63))) {
                        uint32_t hint_off = pe_rva_to_off(buf, len, sec_off, nsec, (uint32_t)(tv & 0x7FFFFFFFU));
                        if (hint_off && hint_off + 2 < len) {
                            const char *an = (const char *)(buf + hint_off + 2);
                            if (!is_api_supported(an)) {
                                out->can_run_native_win32 = false;
                                if (out->unsupported_count < 16) snprintf(out->unsupported_apis[out->unsupported_count++], 64, "%s", an);
                            }
                        }
                    }
                    ilt_off += 8;
                } else {
                    if (ilt_off + 4 > len) break;
                    uint32_t tv = rd32(buf + ilt_off);
                    if (!tv) break;
                    if (!(tv & (1U << 31))) {
                        uint32_t hint_off = pe_rva_to_off(buf, len, sec_off, nsec, tv);
                        if (hint_off && hint_off + 2 < len) {
                            const char *an = (const char *)(buf + hint_off + 2);
                            if (!is_api_supported(an)) {
                                out->can_run_native_win32 = false;
                                if (out->unsupported_count < 16) snprintf(out->unsupported_apis[out->unsupported_count++], 64, "%s", an);
                            }
                        }
                    }
                    ilt_off += 4;
                }
            }
            ioff += 20;
        }
    }

    snprintf(out->summary, sizeof(out->summary), "PE%s (%s), %d sections, %d DLLs, entry=0x%x",
             out->is_64bit ? "32+ (x64)" : "32 (x86)",
             out->can_run_native_win32 ? "Runnable subset" : "Requires full Windows/D3D11/Hyperion",
             out->num_sections, out->dll_count, out->entry_rva);
    return true;
}

/* Bare-metal __attribute__((ms_abi)) Win32 shim callbacks */
static char *g_pe_con = NULL;
static size_t g_pe_con_sz = 0;
static char *g_pe_mb_t = NULL;
static char *g_pe_mb_b = NULL;

static void __attribute__((ms_abi)) w32_exit(uint32_t code) { (void)code; }
static uint64_t __attribute__((ms_abi)) w32_getstdhandle(uint32_t id) { (void)id; return 1; }
static int __attribute__((ms_abi)) w32_writefile(uint64_t h, const char *buf, uint32_t n, uint32_t *w, void *ov) {
    (void)h; (void)ov;
    if (g_pe_con && buf && n > 0) {
        size_t cur = strlen(g_pe_con);
        size_t cp = (cur + n < g_pe_con_sz - 1) ? n : (g_pe_con_sz - 1 - cur);
        memcpy(g_pe_con + cur, buf, cp);
        g_pe_con[cur + cp] = '\0';
    }
    if (w) *w = n;
    return 1;
}
static int __attribute__((ms_abi)) w32_writeconsole(uint64_t h, const char *buf, uint32_t n, uint32_t *w, void *r) {
    return w32_writefile(h, buf, n, w, r);
}
static int __attribute__((ms_abi)) w32_messagebox(void *hw, const char *txt, const char *cap, uint32_t typ) {
    (void)hw; (void)typ;
    if (g_pe_mb_t && cap) snprintf(g_pe_mb_t, 64, "%s", cap);
    if (g_pe_mb_b && txt) snprintf(g_pe_mb_b, 192, "%s", txt);
    return 1;
}
static uint32_t __attribute__((ms_abi)) w32_gettickcount(void) { return (uint32_t)timer_ms(); }
static void __attribute__((ms_abi)) w32_sleep(uint32_t ms) { sleep_ms(ms); }
static uint32_t __attribute__((ms_abi)) w32_getlasterr(void) { return 0; }
static void *__attribute__((ms_abi)) w32_valloc(void *addr, size_t sz, uint32_t fl, uint32_t pr) {
    (void)addr; (void)fl; (void)pr; return calloc(1, sz);
}
static void *__attribute__((ms_abi)) w32_heap(void) { return (void *)1; }
static void *__attribute__((ms_abi)) w32_halloc(void *h, uint32_t f, size_t sz) { (void)h; (void)f; return calloc(1, sz); }
static int __attribute__((ms_abi)) w32_hfree(void *h, uint32_t f, void *p) { (void)h; (void)f; free(p); return 1; }
static int __attribute__((ms_abi)) w32_puts(const char *s) {
    uint32_t w = 0;
    if (s) w32_writefile(1, s, (uint32_t)strlen(s), &w, NULL);
    w32_writefile(1, "\n", 1, &w, NULL);
    return 1;
}

static void *resolve_win32_fn(const char *name) {
    if (strcmp(name, "ExitProcess") == 0 || strcmp(name, "exit") == 0) return (void *)w32_exit;
    if (strcmp(name, "GetStdHandle") == 0) return (void *)w32_getstdhandle;
    if (strcmp(name, "WriteFile") == 0) return (void *)w32_writefile;
    if (strcmp(name, "WriteConsoleA") == 0) return (void *)w32_writeconsole;
    if (strcmp(name, "MessageBoxA") == 0) return (void *)w32_messagebox;
    if (strcmp(name, "GetTickCount") == 0) return (void *)w32_gettickcount;
    if (strcmp(name, "Sleep") == 0) return (void *)w32_sleep;
    if (strcmp(name, "GetLastError") == 0) return (void *)w32_getlasterr;
    if (strcmp(name, "VirtualAlloc") == 0) return (void *)w32_valloc;
    if (strcmp(name, "GetProcessHeap") == 0 || strcmp(name, "GetModuleHandleA") == 0) return (void *)w32_heap;
    if (strcmp(name, "HeapAlloc") == 0) return (void *)w32_halloc;
    if (strcmp(name, "HeapFree") == 0) return (void *)w32_hfree;
    if (strcmp(name, "puts") == 0 || strcmp(name, "printf") == 0) return (void *)w32_puts;
    return NULL;
}

bool pe_execute_subset(const uint8_t *buf, size_t len, char *console_out, size_t csz,
                       char *msgbox_title, char *msgbox_body) {
    PeInspectInfo info;
    if (!pe_inspect_buffer(buf, len, &info) || !info.can_run_native_win32 || !info.is_64bit) return false;
    if (info.image_size == 0 || info.image_size > 8 * 1024 * 1024) return false;

    uint32_t pe_off = rd32(buf + 0x3C);
    uint16_t opt_sz = rd16(buf + pe_off + 20);
    uint32_t opt_off = pe_off + 24;
    uint32_t sec_off = opt_off + opt_sz;
    uint32_t hdr_sz = rd32(buf + opt_off + 60);

    uint8_t *raw_mem = calloc(1, info.image_size + 4096);
    if (!raw_mem) return false;
    uint8_t *img = (uint8_t *)(((uintptr_t)raw_mem + 4095) & ~(uintptr_t)4095);
    memcpy(img, buf, hdr_sz < len ? hdr_sz : len);
    for (int i = 0; i < info.num_sections; i++) {
        uint32_t o = sec_off + (uint32_t)i * 40;
        uint32_t va = rd32(buf + o + 12), rsz = rd32(buf + o + 16), rptr = rd32(buf + o + 20);
        if (va + rsz <= info.image_size && rptr + rsz <= len) memcpy(img + va, buf + rptr, rsz);
    }

    /* Apply Base Relocations (DataDirectory[5]) if ImageBase != (uint64_t)img */
    uint32_t dd_off = opt_off + 112;
    uint32_t rel_rva = rd32(buf + dd_off + 5 * 8), rel_sz = rd32(buf + dd_off + 5 * 8 + 4);
    int64_t delta = (int64_t)(uintptr_t)img - (int64_t)info.image_base;
    if (rel_rva && rel_sz && delta != 0) {
        uint32_t p = rel_rva;
        while (p < rel_rva + rel_sz && p + 8 <= info.image_size) {
            uint32_t blk_rva = rd32(img + p), blk_sz = rd32(img + p + 4);
            if (blk_sz < 8) break;
            int cnt = (int)(blk_sz - 8) / 2;
            for (int k = 0; k < cnt; k++) {
                uint16_t e = rd16(img + p + 8 + k * 2);
                if ((e >> 12) == 10 /* IMAGE_REL_BASED_DIR64 */) {
                    uint64_t *patch = (uint64_t *)(img + blk_rva + (e & 0xFFF));
                    *patch = (uint64_t)((int64_t)*patch + delta);
                }
            }
            p += blk_sz;
        }
    }

    /* Patch IAT */
    uint32_t imp_rva = rd32(buf + dd_off + 8);
    if (imp_rva) {
        uint32_t p = imp_rva;
        while (p + 20 <= info.image_size && rd32(img + p + 12)) {
            uint32_t ilt_rva = rd32(img + p), iat_rva = rd32(img + p + 16);
            if (!ilt_rva) ilt_rva = iat_rva;
            uint32_t k = 0;
            while (ilt_rva + k * 8 + 8 <= info.image_size) {
                uint64_t tv = rd64(img + ilt_rva + k * 8);
                if (!tv) break;
                const char *nm = (const char *)(img + (tv & 0x7FFFFFFFU) + 2);
                void *fn = resolve_win32_fn(nm);
                if (fn) {
                    uint64_t *slot = (uint64_t *)(img + iat_rva + k * 8);
                    *slot = (uint64_t)(uintptr_t)fn;
                }
                k++;
            }
            p += 20;
        }
    }

    if (console_out && csz) { console_out[0] = '\0'; }
    if (msgbox_title) msgbox_title[0] = '\0';
    if (msgbox_body) msgbox_body[0] = '\0';
    g_pe_con = console_out; g_pe_con_sz = csz;
    g_pe_mb_t = msgbox_title; g_pe_mb_b = msgbox_body;

    typedef void (__attribute__((ms_abi)) *PeEntry64)(void);
    PeEntry64 ep = (PeEntry64)(uintptr_t)(img + info.entry_rva);
    ep();
    free(raw_mem);
    return true;
}
