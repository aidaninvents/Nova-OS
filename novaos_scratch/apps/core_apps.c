#include "nova_ui.h"
#include "nova_nosp.h"
#include "nova_fat32.h"
#include "nova_disk.h"
#include "nova_net.h"
#include "nova_wifi.h"
#include "nova_media.h"
#include "nova_vbox.h"
#include "nova_iso.h"

extern NovaBootInfo g_kboot_info;

static void cpuid_brand(char *out, size_t sz) {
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

/* ============================================================================
 * 1. FILE EXPLORER (FAT32 C:\ + VBox Shared Folders S:\ + DVD/USB/Floppy + DnD)
 * ============================================================================ */
typedef struct {
    int           mode; /* 0=FAT32/PC, 1=VBox Shared S:\, 2=DVD D:\, 3=USB U:\, 4=Floppy A:\, 5=ISO M:\ */
    char          cur_dir[256];
    char          iso_vol[48];
    VfsEntry      entries[64];
    int           entry_cnt;
    NovaSfShare   sf_shares[8];
    int           sf_cnt;
    uint32_t      cur_sf_root;
    NovaSfEntry   sf_ents[64];
    int           sf_ent_cnt;
    NovaMediaDev  mdevs[3];
    NovaMediaFile *mfiles;
    int           mfile_cnt;
    int           scroll;
    uint32_t      media_gen;
    int           selected;
    bool          mouse_down_item;
    bool          moved_since_down;
    int           down_idx, down_x, down_y;
    int           last_click_idx;
    uint64_t      last_click_ms;
    bool          prompt_mkdir;
    bool          prompt_dl;
    bool          prompt_rename;
    char          rename_old[384];
    bool          ctx_open;
    int           ctx_x, ctx_y, ctx_idx;
    bool          prop_open;
    char          prop_name[96];
    char          prop_path[384];
    char          prop_type[48];
    uint64_t      prop_size;
    bool          prop_is_dir;
    bool          prop_is_sys;
    UiInput       in_box;
    char          status[160];
} FilesCtx;

static void files_reload(FilesCtx *fc) {
    fc->selected = -1;
    fc->scroll = 0;
    fc->mouse_down_item = false;
    media_scan_all(fc->mdevs);
    fc->media_gen = media_generation();
    if (fc->mode == 1) {
        fc->sf_cnt = vbox_sf_list_shares(fc->sf_shares, 8);
        if (fc->sf_cnt > 0) {
            if (!fc->cur_sf_root) fc->cur_sf_root = fc->sf_shares[0].root_handle;
            fc->sf_ent_cnt = vbox_sf_list_dir(fc->cur_sf_root, fc->cur_dir, fc->sf_ents, 64);
            snprintf(fc->status, sizeof(fc->status), "S:\\%s (%d shared items) - Drag & Drop supported!", fc->sf_shares[0].name, fc->sf_ent_cnt);
        } else {
            /* Fallback: C:\Shared */
            vfs_mkdir_p("C:\\Shared");
            fc->entry_cnt = vfs_list_dir("C:\\Shared", fc->entries, 64);
            snprintf(fc->status, sizeof(fc->status), "%s (%d items in C:\\Shared)", vbox_sf_status_str(), fc->entry_cnt);
        }
        return;
    }
    if (fc->mode == 5) {
        if (!iso_is_mounted()) {
            fc->mfile_cnt = 0;
            snprintf(fc->status, sizeof(fc->status), "No .ISO mounted. Double-click any .iso file to open it.");
            return;
        }
        fc->mfile_cnt = iso_mount_list_dir(fc->cur_dir[0] ? fc->cur_dir : "/", fc->mfiles, 2400);
        snprintf(fc->status, sizeof(fc->status), "ISO (%s) %s (%d items) - Double-click setup.nosp or files!",
                 fc->iso_vol[0] ? fc->iso_vol : "M:", fc->cur_dir[0] ? fc->cur_dir : "/", fc->mfile_cnt);
        return;
    }
    if (fc->mode >= 2 && fc->mode <= 4) {
        NovaMediaKind mk = (fc->mode == 2) ? MEDIA_DVD : (fc->mode == 3 ? MEDIA_USB : MEDIA_FLOPPY);
        fc->mfile_cnt = media_list_dir(mk, fc->cur_dir, fc->mfiles, 2400);
        snprintf(fc->status, sizeof(fc->status), "%s - %s (%d items)",
                 fc->mdevs[fc->mode - 2].label, fc->mdevs[fc->mode - 2].hw_info, fc->mfile_cnt);
        return;
    }
    if (!fc->cur_dir[0]) {
        fc->entry_cnt = 0;
        fc->sf_cnt = vbox_sf_list_shares(fc->sf_shares, 8);
        snprintf(fc->status, sizeof(fc->status), "This PC - C:\\ + Shared + DVD + USB + Floppy");
        return;
    }
    fc->entry_cnt = vfs_list_dir(fc->cur_dir, fc->entries, 64);
    snprintf(fc->status, sizeof(fc->status), "%s  (%d items) • Drag files to Desktop or Apps!", fc->cur_dir, fc->entry_cnt);
}

static void files_launch_buf_or_path(FilesCtx *fc, const char *name, const uint8_t *raw, size_t sz, const char *fat_path) {
    size_t n = strlen(name);
    if (n > 4 && strcasecmp(name + n - 4, ".iso") == 0) {
        if (iso_mount_open(fat_path, fat_path ? NULL : raw, fat_path ? 0 : sz, fc->iso_vol, sizeof(fc->iso_vol))) {
            fc->mode = 5;
            fc->cur_dir[0] = '\0';
            files_reload(fc);
        } else {
            snprintf(fc->status, sizeof(fc->status), "Failed to open ISO: %s", name);
        }
        return;
    }
    if (n > 5 && strcasecmp(name + n - 5, ".NOSP") == 0 && raw) {
        char aid[48] = {0}, err[128] = {0}, ppath[192];
        vfs_mkdir_p("C:\\Packages");
        snprintf(ppath, sizeof(ppath), "C:\\Packages\\%s", name);
        vfs_write_file(ppath, raw, sz);
        const Nosp275Hdr *nh = (sz >= sizeof(Nosp275Hdr)) ? (const Nosp275Hdr *)raw : NULL;
        if (nh && nh->flags == 2) {
            if (wifi_install_driver_nosp(raw, sz, name, aid, sizeof(aid), err, sizeof(err))) {
                snprintf(fc->status, sizeof(fc->status), "Installed driver %s -> C:\\Drivers\\%s.elf", name, aid);
                ui_show_toast("Wi-Fi .NOSP Driver Installed", fc->status, 4500);
            } else {
                snprintf(fc->status, sizeof(fc->status), "NOSP driver error: %s", err);
            }
        } else if (nosp_unpack_to_apps(raw, sz, aid, sizeof(aid), err, sizeof(err))) {
            state_add_app(&g_state, aid);
            state_save(&g_state);
            snprintf(fc->status, sizeof(fc->status), "Installed & launched %s (C:\\Apps\\%s.elf)", name, aid);
            ui_launch_app(aid, NULL);
        } else {
            snprintf(fc->status, sizeof(fc->status), "NOSP error: %s", err);
        }
        return;
    }
    if (n > 4 && strcasecmp(name + n - 4, ".wav") == 0 && fat_path) {
        ui_launch_app("musicplayer", fat_path);
        snprintf(fc->status, sizeof(fc->status), "Playing %s in Music Player...", name);
        return;
    }
    char tmp[192] = {0};
    if (!fat_path && raw) {
        vfs_mkdir_p("C:\\Downloads");
        snprintf(tmp, sizeof(tmp), "C:\\Downloads\\%s", name);
        vfs_write_file(tmp, raw, sz);
        fat_path = tmp;
    }
    if (fat_path) {
        if (n > 4 && strcasecmp(name + n - 4, ".bmp") == 0) app_open_imageviewer(fat_path);
        else if (n > 4 && strcasecmp(name + n - 4, ".exe") == 0) app_open_exetonosp(fat_path);
        else app_open_notepad(fat_path);
    }
}

static void files_open_item(FilesCtx *fc, int idx) {
    if (fc->mode == 1 && fc->sf_cnt > 0) {
        if (idx < 0 || idx >= fc->sf_ent_cnt) return;
        NovaSfEntry *se = &fc->sf_ents[idx];
        char p[320];
        if (fc->cur_dir[0]) snprintf(p, sizeof(p), "%s\\%s", fc->cur_dir, se->name);
        else snprintf(p, sizeof(p), "%s", se->name);
        if (se->is_dir) { snprintf(fc->cur_dir, sizeof(fc->cur_dir), "%s", p); files_reload(fc); return; }
        uint8_t *raw = NULL; size_t sz = 0;
        if (vbox_sf_read_file(fc->cur_sf_root, p, &raw, &sz)) {
            files_launch_buf_or_path(fc, se->name, raw, sz, NULL);
            free(raw);
        }
        return;
    }
    if (fc->mode == 5) {
        if (idx < 0 || idx >= fc->mfile_cnt) return;
        NovaMediaFile *mf = &fc->mfiles[idx];
        if (mf->is_dir) {
            snprintf(fc->cur_dir, sizeof(fc->cur_dir), "/%s", mf->path[0] == '/' ? mf->path + 1 : mf->path);
            files_reload(fc);
            return;
        }
        uint8_t *raw = NULL; size_t sz = 0;
        if (iso_mount_read_file(mf->path, &raw, &sz)) {
            files_launch_buf_or_path(fc, mf->name, raw, sz, NULL);
            free(raw);
        } else {
            snprintf(fc->status, sizeof(fc->status), "Failed to read ISO entry: %s", mf->name);
        }
        return;
    }
    if (fc->mode >= 2 && fc->mode <= 4) {
        if (idx < 0 || idx >= fc->mfile_cnt) return;
        NovaMediaFile *mf = &fc->mfiles[idx];
        if (mf->is_dir) { snprintf(fc->cur_dir, sizeof(fc->cur_dir), "%s", mf->path); files_reload(fc); return; }
        NovaMediaKind mk = (fc->mode == 2) ? MEDIA_DVD : (fc->mode == 3 ? MEDIA_USB : MEDIA_FLOPPY);
        uint8_t *raw = NULL; size_t sz = 0;
        if (media_read_file(mk, mf->path, &raw, &sz)) {
            files_launch_buf_or_path(fc, mf->name, raw, sz, NULL);
            free(raw);
        }
        return;
    }

    if (idx < 0 || idx >= fc->entry_cnt) return;
    VfsEntry *e = &fc->entries[idx];
    const char *base = (fc->mode == 1) ? "C:\\Shared" : fc->cur_dir;
    char full[384];
    if (strcmp(base, "C:\\") == 0) snprintf(full, sizeof(full), "C:\\%s", e->name);
    else snprintf(full, sizeof(full), "%s\\%s", base, e->name);
    if (e->is_dir) {
        fc->mode = 0;
        snprintf(fc->cur_dir, sizeof(fc->cur_dir), "%s", full);
        files_reload(fc);
        return;
    }
    size_t en = strlen(e->name);
    if (en > 4 && strcasecmp(e->name + en - 4, ".iso") == 0) {
        files_launch_buf_or_path(fc, e->name, NULL, 0, full);
        return;
    }
    uint8_t *raw = NULL; size_t sz = 0;
    if (vfs_read_file(full, &raw, &sz)) {
        files_launch_buf_or_path(fc, e->name, raw, sz, full);
        free(raw);
    }
}

static void files_on_drop(NovaWin *w, const NovaDragFile *df, int mx, int my) {
    (void)mx; (void)my;
    FilesCtx *fc = (FilesCtx *)w->user_data;
    if (!fc || !df) return;
    uint8_t *dat = NULL; size_t sz = 0; bool ok = false;
    if (df->source_kind == 0) ok = vfs_read_file(df->full_path, &dat, &sz);
    else if (df->source_kind == 1) ok = vbox_sf_read_file(df->sf_root, df->full_path, &dat, &sz);
    else if (df->source_kind == 2) ok = media_read_file(MEDIA_DVD, df->full_path, &dat, &sz);
    else if (df->source_kind == 3) ok = media_read_file(MEDIA_USB, df->full_path, &dat, &sz);
    else if (df->source_kind == 4) ok = media_read_file(MEDIA_FLOPPY, df->full_path, &dat, &sz);
    if (!ok || !dat) return;

    if (fc->mode == 1 && fc->sf_cnt > 0) {
        char p[320];
        if (fc->cur_dir[0]) snprintf(p, sizeof(p), "%s\\%s", fc->cur_dir, df->name);
        else snprintf(p, sizeof(p), "%s", df->name);
        if (vbox_sf_write_file(fc->cur_sf_root, p, dat, sz)) {
            snprintf(fc->status, sizeof(fc->status), "Copied %s -> Shared Folder S:\\%s", df->name, p);
        }
    } else {
        const char *dir = (fc->mode == 1) ? "C:\\Shared" : (fc->cur_dir[0] ? fc->cur_dir : "C:\\Downloads");
        vfs_mkdir_p(dir);
        char dst[320];
        if (strcmp(dir, "C:\\") == 0) snprintf(dst, sizeof(dst), "C:\\%s", df->name);
        else snprintf(dst, sizeof(dst), "%s\\%s", dir, df->name);
        vfs_write_file(dst, dat, sz);
        snprintf(fc->status, sizeof(fc->status), "Dropped %s -> %s (%u B)", df->name, dst, (unsigned)sz);
    }
    free(dat);
    files_reload(fc);
}

static bool files_item_info(FilesCtx *fc, int idx, char *name_out, size_t nsz, char *path_out, size_t psz, uint64_t *sz_out, bool *dir_out) {
    if (idx < 0) return false;
    if (fc->mode == 1 && fc->sf_cnt > 0 && idx < fc->sf_ent_cnt) {
        if (name_out) snprintf(name_out, nsz, "%s", fc->sf_ents[idx].name);
        if (path_out) {
            if (fc->cur_dir[0]) snprintf(path_out, psz, "%s\\%s", fc->cur_dir, fc->sf_ents[idx].name);
            else snprintf(path_out, psz, "%s", fc->sf_ents[idx].name);
        }
        if (sz_out) *sz_out = fc->sf_ents[idx].size;
        if (dir_out) *dir_out = fc->sf_ents[idx].is_dir;
        return true;
    }
    if (fc->mode >= 2 && fc->mode <= 5 && idx < fc->mfile_cnt) {
        if (name_out) snprintf(name_out, nsz, "%s", fc->mfiles[idx].name);
        if (path_out) snprintf(path_out, psz, "%s", fc->mfiles[idx].path);
        if (sz_out) *sz_out = fc->mfiles[idx].size;
        if (dir_out) *dir_out = fc->mfiles[idx].is_dir;
        return true;
    }
    if (fc->mode == 0 && fc->cur_dir[0] && idx < fc->entry_cnt) {
        if (name_out) snprintf(name_out, nsz, "%s", fc->entries[idx].name);
        if (path_out) {
            if (strcmp(fc->cur_dir, "C:\\") == 0) snprintf(path_out, psz, "C:\\%s", fc->entries[idx].name);
            else snprintf(path_out, psz, "%s\\%s", fc->cur_dir, fc->entries[idx].name);
        }
        if (sz_out) *sz_out = fc->entries[idx].size;
        if (dir_out) *dir_out = fc->entries[idx].is_dir;
        return true;
    }
    return false;
}

static void files_do_copy_selected(FilesCtx *fc, int idx) {
    char nm[96] = {0}, fp[384] = {0}; uint64_t sz = 0; bool isd = false;
    if (!files_item_info(fc, idx, nm, sizeof(nm), fp, sizeof(fp), &sz, &isd) || isd) {
        snprintf(fc->status, sizeof(fc->status), "Select a file to copy.");
        return;
    }
    ui_clipboard_set_file(nm, fp, fc->mode, fc->cur_sf_root, isd);
    snprintf(fc->status, sizeof(fc->status), "Copied '%s' (Ctrl+V in another folder to paste)", nm);
}

static void files_do_paste_exec(FilesCtx *fc) {
    char nm[96] = {0}, sp[320] = {0}; int sm = 0; uint32_t sf = 0; bool isd = false;
    if (!ui_clipboard_get_file(nm, sizeof(nm), sp, sizeof(sp), &sm, &sf, &isd) || isd) return;
    if (fc->mode != 0 || !fc->cur_dir[0]) {
        snprintf(fc->status, sizeof(fc->status), "Open a C:\\ folder to paste into.");
        return;
    }
    uint8_t *raw = NULL; size_t sz = 0; bool ok = false;
    if (sm == 0) ok = vfs_read_file(sp, &raw, &sz);
    else if (sm == 1 && sf) ok = vbox_sf_read_file(sf, sp, &raw, &sz);
    else if (sm == 5) ok = iso_mount_read_file(sp, &raw, &sz);
    else if (sm >= 2 && sm <= 4) ok = media_read_file(sm == 2 ? MEDIA_DVD : (sm == 3 ? MEDIA_USB : MEDIA_FLOPPY), sp, &raw, &sz);
    if (!ok || !raw) {
        snprintf(fc->status, sizeof(fc->status), "Paste failed: could not read %s", nm);
        return;
    }
    char dst[384];
    if (strcmp(fc->cur_dir, "C:\\") == 0) snprintf(dst, sizeof(dst), "C:\\%s", nm);
    else snprintf(dst, sizeof(dst), "%s\\%s", fc->cur_dir, nm);
    if (strcmp(dst, sp) == 0) {
        if (strcmp(fc->cur_dir, "C:\\") == 0) snprintf(dst, sizeof(dst), "C:\\Copy_%s", nm);
        else snprintf(dst, sizeof(dst), "%s\\Copy_%s", fc->cur_dir, nm);
    }
    bool w_ok = vfs_write_file(dst, raw, sz);
    free(raw);
    if (w_ok) {
        files_reload(fc);
        snprintf(fc->status, sizeof(fc->status), "Pasted %s (%u B) -> %s", nm, (unsigned)sz, fc->cur_dir);
    } else {
        snprintf(fc->status, sizeof(fc->status), "Paste write failed: %s", dst);
    }
}
static void files_uac_paste_cb(bool allowed, void *ud) {
    FilesCtx *fc = (FilesCtx *)ud;
    if (allowed && fc) files_do_paste_exec(fc);
    else if (fc) snprintf(fc->status, sizeof(fc->status), "Paste cancelled (Administrator permission denied).");
}

static void files_do_delete_exec(FilesCtx *fc) {
    if (fc->mode != 0 || !fc->cur_dir[0] || fc->selected < 0 || fc->selected >= fc->entry_cnt) return;
    char full[384];
    if (strcmp(fc->cur_dir, "C:\\") == 0) snprintf(full, sizeof(full), "C:\\%s", fc->entries[fc->selected].name);
    else snprintf(full, sizeof(full), "%s\\%s", fc->cur_dir, fc->entries[fc->selected].name);
    vfs_delete(full);
    files_reload(fc);
}
static void files_uac_delete_cb(bool allowed, void *ud) {
    FilesCtx *fc = (FilesCtx *)ud;
    if (allowed && fc) files_do_delete_exec(fc);
    else if (fc) snprintf(fc->status, sizeof(fc->status), "Delete cancelled (Administrator permission denied).");
}

static void files_do_rename_exec(FilesCtx *fc) {
    if (!fc->rename_old[0] || fc->in_box.len <= 0) { fc->prompt_rename = false; return; }
    char new_p[384];
    if (strcmp(fc->cur_dir, "C:\\") == 0) snprintf(new_p, sizeof(new_p), "C:\\%s", fc->in_box.buf);
    else snprintf(new_p, sizeof(new_p), "%s\\%s", fc->cur_dir, fc->in_box.buf);
    uint8_t *raw = NULL; size_t sz = 0;
    if (vfs_read_file(fc->rename_old, &raw, &sz) && raw) {
        if (vfs_write_file(new_p, raw, sz)) {
            vfs_delete(fc->rename_old);
            snprintf(fc->status, sizeof(fc->status), "Renamed -> %s", fc->in_box.buf);
        }
        free(raw);
    }
    fc->prompt_rename = false;
    files_reload(fc);
}
static void files_uac_rename_cb(bool allowed, void *ud) {
    FilesCtx *fc = (FilesCtx *)ud;
    if (allowed && fc) files_do_rename_exec(fc);
    else if (fc) { fc->prompt_rename = false; snprintf(fc->status, sizeof(fc->status), "Rename cancelled."); }
}

static void files_open_properties(FilesCtx *fc, int idx) {
    char nm[96] = {0}, fp[384] = {0}; uint64_t sz = 0; bool isd = false;
    if (!files_item_info(fc, idx, nm, sizeof(nm), fp, sizeof(fp), &sz, &isd)) return;
    snprintf(fc->prop_name, sizeof(fc->prop_name), "%s", nm);
    snprintf(fc->prop_path, sizeof(fc->prop_path), "%s", fp);
    fc->prop_size = sz;
    fc->prop_is_dir = isd;
    fc->prop_is_sys = ui_is_system_path(fp);
    if (isd) snprintf(fc->prop_type, sizeof(fc->prop_type), "File Folder");
    else {
        const char *dot = strrchr(nm, '.');
        if (dot) snprintf(fc->prop_type, sizeof(fc->prop_type), "%s File", dot);
        else snprintf(fc->prop_type, sizeof(fc->prop_type), "File");
    }
    fc->prop_open = true;
}

static void files_render(NovaWin *w, int bx, int by, int bw, int bh) {
    FilesCtx *fc = (FilesCtx *)w->user_data;
    if (fc->media_gen != media_generation()) files_reload(fc);
    bool dark = (strcmp(g_state.theme, "dark") == 0);
    uint32_t fg = dark ? 0xFFF1F5F9U : 0xFF0F172AU;
    uint32_t sb = dark ? 0xFF111D33U : 0xFFF3F4F6U;
    int mx = 0, my = 0, mb = 0; input_get_mouse(&mx, &my, &mb);

    gfx_fill_rect(bx, by, bw, 42, sb);
    gfx_fill_rect(bx, by + 41, bw, 1, dark ? 0xFF334155U : 0xFFCBD5E1U);
    ui_draw_button(bx + 10, by + 6, 70, 30, "^ Up", false, dark, mx, my);
    ui_draw_button(bx + 88, by + 6, 108, 30, "New Folder", false, dark, mx, my);
    ui_draw_button(bx + 204, by + 6, 130, 30, "Download URL", false, dark, mx, my);
    ui_draw_button(bx + 342, by + 6, 76, 30, fc->mode == 5 ? "Extract" : "Delete", false, dark, mx, my);
    gfx_draw_text(FONT_12_REG, bx + 430, by + 13, 0xFF64748BU,
                  fc->mode == 5 ? (fc->cur_dir[0] ? fc->cur_dir : "ISO (M:\\)") :
                  (fc->mode == 1 ? "Shared (S:)" : (fc->mode == 2 ? "DVD (D:)" : (fc->mode == 3 ? "USB (U:)" : (fc->mode == 4 ? "Floppy (A:)" : (fc->cur_dir[0] ? fc->cur_dir : "This PC"))))));

    gfx_fill_rect(bx, by + 42, 174, bh - 70, sb);
    gfx_fill_rect(bx + 173, by + 42, 1, bh - 70, dark ? 0xFF334155U : 0xFFCBD5E1U);
    static const char *snames[10] = {"This PC", "Local Disk (C:)", "Shared (S:)", "DVD Drive (D:)", "USB Drive (U:)", "Floppy (A:)", "ISO Image (M:)", "Desktop", "Downloads", "Pictures"};
    for (int i = 0; i < 10; i++) {
        int sy = by + 48 + i * 31;
        bool active_sb = (i == 6 && fc->mode == 5 && iso_is_mounted());
        if (active_sb) gfx_fill_round_rect(bx + 8, sy, 158, 27, 6, 0x330078D4U);
        else if (pt_in_rect(mx, my, bx + 8, sy, 158, 27)) gfx_fill_round_rect(bx + 8, sy, 158, 27, 6, 0x260078D4U);
        gfx_draw_text(FONT_14_REG, bx + 16, sy + 5, fg, snames[i]);
    }

    int rx = bx + 184, ry = by + 50, rw = bw - 196;
    if (fc->prompt_mkdir || fc->prompt_dl || fc->prompt_rename) {
        const char *plbl = fc->prompt_dl ? "Enter HTTP/HTTPS URL to download into Downloads:"
                                         : (fc->prompt_rename ? "Rename selected file to:" : "New Folder Name:");
        gfx_draw_text(FONT_14_BLD, rx, ry, fg, plbl);
        ui_draw_input(&fc->in_box, rx, ry + 26, rw - 110, 34, dark);
        ui_draw_button(rx + rw - 102, ry + 26, 94, 34, "Go", true, dark, mx, my);
        ry += 72;
    }

    if (fc->mode == 0 && !fc->cur_dir[0]) {
        uint64_t tot = 0, fr = 0; char vol[32] = {0};
        vfs_stat(&tot, &fr, vol, sizeof(vol));
        gfx_fill_round_rect(rx, ry, 270, 74, 10, dark ? 0xFF1E293BU : 0xFFF1F5F9U);
        gfx_stroke_round_rect(rx, ry, 270, 74, 10, 0xFF0078D4U);
        gfx_draw_text(FONT_14_BLD, rx + 12, ry + 12, fg, "Local Disk (C:) - FAT32");
        char szs[96]; snprintf(szs, sizeof(szs), "%llu MB free / %llu MB", (unsigned long long)(fr >> 20), (unsigned long long)(tot >> 20));
        gfx_draw_text(FONT_12_REG, rx + 12, ry + 40, 0xFF64748BU, szs);

        gfx_fill_round_rect(rx + 282, ry, 270, 74, 10, dark ? 0xFF1E293BU : 0xFFF1F5F9U);
        gfx_stroke_round_rect(rx + 282, ry, 270, 74, 10, 0xFF10B981U);
        gfx_draw_text(FONT_14_BLD, rx + 294, ry + 12, fg, "Shared Folders (S:)");
        gfx_clip_push(rx + 294, ry + 38, 246, 22);
        gfx_draw_text(FONT_12_REG, rx + 294, ry + 40, 0xFF64748BU, fc->sf_cnt > 0 ? fc->sf_shares[0].name : "C:\\Shared / VBoxSF");
        gfx_clip_pop();

        for (int m = 0; m < 3; m++) {
            int dy = ry + 86 + (m / 2) * 84, dx = rx + (m % 2) * 282;
            gfx_fill_round_rect(dx, dy, 270, 74, 10, dark ? 0xFF1E293BU : 0xFFF1F5F9U);
            gfx_stroke_round_rect(dx, dy, 270, 74, 10, fc->mdevs[m].present ? 0xFF0078D4U : 0xFF94A3B8U);
            gfx_draw_text(FONT_14_BLD, dx + 12, dy + 12, fg, fc->mdevs[m].label);
            gfx_clip_push(dx + 12, dy + 38, 246, 22);
            gfx_draw_text(FONT_12_REG, dx + 12, dy + 40, 0xFF64748BU, fc->mdevs[m].hw_info);
            gfx_clip_pop();
        }
    } else if (fc->mode == 1 && fc->sf_cnt > 0) {
        if (fc->sf_ent_cnt == 0) gfx_draw_text(FONT_14_REG, rx + 10, ry + 20, 0xFF64748BU, "Shared folder is empty (drop files here!).");
        for (int i = 0; i < fc->sf_ent_cnt && ry + i * 32 < by + bh - 34; i++) {
            int iy = ry + i * 32;
            if (i == fc->selected) gfx_fill_round_rect(rx, iy, rw, 28, 6, 0x330078D4U);
            gfx_draw_text(FONT_12_REG, rx + 8, iy + 6, fc->sf_ents[i].is_dir ? 0xFF10B981U : 0xFF64748BU, fc->sf_ents[i].is_dir ? "[DIR]" : "[SF]");
            gfx_draw_text(FONT_14_REG, rx + 58, iy + 5, fg, fc->sf_ents[i].name);
        }
    } else if (fc->mode >= 2 && fc->mode <= 5) {
        if (fc->mfile_cnt == 0) gfx_draw_text(FONT_14_REG, rx + 10, ry + 20, 0xFF64748BU,
            fc->mode == 5 ? "No files in this ISO folder." : "No medium or files detected on this drive.");
        for (int i = fc->scroll; i < fc->mfile_cnt; i++) {
            int iy = ry + (i - fc->scroll) * 32;
            if (iy >= by + bh - 34) break;
            if (i == fc->selected) gfx_fill_round_rect(rx, iy, rw, 28, 6, 0x330078D4U);
            const char *tag = fc->mfiles[i].is_dir ? "[DIR]" : (fc->mode == 5 ? "[ISO]" : "[MED]");
            gfx_draw_text(FONT_12_REG, rx + 8, iy + 6, fc->mfiles[i].is_dir ? 0xFF0078D4U : 0xFF64748BU, tag);
            gfx_draw_text(FONT_14_REG, rx + 58, iy + 5, fg, fc->mfiles[i].name);
            if (!fc->mfiles[i].is_dir && fc->mode == 5) {
                char sz[32]; snprintf(sz, sizeof(sz), "%llu B", (unsigned long long)fc->mfiles[i].size);
                gfx_draw_text(FONT_12_REG, rx + rw - 95, iy + 6, 0xFF64748BU, sz);
            }
        }
    } else if (fc->entry_cnt == 0) {
        gfx_draw_text(FONT_14_REG, rx + 10, ry + 20, 0xFF64748BU, "This folder is empty.");
    } else {
        for (int i = 0; i < fc->entry_cnt && ry + i * 32 < by + bh - 34; i++) {
            int iy = ry + i * 32;
            if (i == fc->selected) gfx_fill_round_rect(rx, iy, rw, 28, 6, 0x330078D4U);
            else if (pt_in_rect(mx, my, rx, iy, rw, 28)) gfx_fill_round_rect(rx, iy, rw, 28, 6, 0x180078D4U);
            gfx_draw_text(FONT_12_REG, rx + 8, iy + 6, fc->entries[i].is_dir ? 0xFF0078D4U : 0xFF64748BU, fc->entries[i].is_dir ? "[DIR]" : "[FILE]");
            gfx_draw_text(FONT_14_REG, rx + 60, iy + 5, fg, fc->entries[i].name);
            if (!fc->entries[i].is_dir) {
                char sz[32]; snprintf(sz, sizeof(sz), "%u B", fc->entries[i].size);
                gfx_draw_text(FONT_12_REG, rx + rw - 95, iy + 6, 0xFF64748BU, sz);
            }
        }
    }

    gfx_fill_rect(bx, by + bh - 26, bw, 26, sb);
    gfx_draw_text(FONT_12_REG, bx + 10, by + bh - 20, 0xFF64748BU, fc->status);

    /* File Properties Modal */
    if (fc->prop_open) {
        int pw = 420, ph = 266, px0 = bx + (bw - pw) / 2, py0 = by + (bh - ph) / 2;
        gfx_draw_shadow(px0, py0, pw, ph, 12);
        gfx_fill_round_rect(px0, py0, pw, ph, 10, dark ? 0xFF1E293BU : 0xFFFFFFFFU);
        gfx_fill_round_rect_ex(px0, py0, pw, 38, 10, 0, 0xFF0078D4U);
        gfx_stroke_round_rect(px0, py0, pw, ph, 10, 0xFF0078D4U);
        gfx_draw_text(FONT_14_BLD, px0 + 14, py0 + 11, 0xFFFFFFFFU, "File Properties");
        gfx_draw_text(FONT_14_BLD, px0 + 16, py0 + 52, fg, fc->prop_name);
        char l1[96], l2[96], l3[96];
        snprintf(l1, sizeof(l1), "Type: %s", fc->prop_type);
        if (fc->prop_is_dir) snprintf(l2, sizeof(l2), "Size: Directory");
        else if (fc->prop_size >= (1024ULL * 1024ULL))
            snprintf(l2, sizeof(l2), "Size: %llu MB (%llu bytes)", (unsigned long long)(fc->prop_size >> 20), (unsigned long long)fc->prop_size);
        else if (fc->prop_size >= 1024ULL)
            snprintf(l2, sizeof(l2), "Size: %llu KB (%llu bytes)", (unsigned long long)(fc->prop_size >> 10), (unsigned long long)fc->prop_size);
        else snprintf(l2, sizeof(l2), "Size: %llu bytes", (unsigned long long)fc->prop_size);
        snprintf(l3, sizeof(l3), "Attributes: %s", fc->prop_is_sys ? "System (Admin Protected)" : "Normal");
        gfx_draw_text(FONT_12_REG, px0 + 16, py0 + 82, fg, l1);
        gfx_draw_text(FONT_12_REG, px0 + 16, py0 + 104, fg, l2);
        gfx_draw_text(FONT_12_REG, px0 + 16, py0 + 126, 0xFF64748BU, l3);
        gfx_draw_text(FONT_12_REG, px0 + 16, py0 + 150, 0xFF64748BU, "Address:");
        gfx_clip_push(px0 + 16, py0 + 168, pw - 32, 24);
        gfx_draw_text(FONT_12_REG, px0 + 16, py0 + 170, 0xFF0284C7U, fc->prop_path);
        gfx_clip_pop();
        ui_draw_button(px0 + 16, py0 + ph - 50, 150, 34, "Copy Address", false, dark, mx, my);
        ui_draw_button(px0 + pw - 116, py0 + ph - 50, 100, 34, "Close", true, dark, mx, my);
    }

    /* Right-Click Context Menu */
    if (fc->ctx_open) {
        static const char * const citems[7] = {
            "Open", "Copy (Ctrl+C)", "Paste (Ctrl+V)", "Copy Address", "Rename", "Delete", "Properties"
        };
        int cw = 186, ch = 224;
        int cx = (fc->ctx_x + cw > bx + bw) ? (bx + bw - cw - 6) : fc->ctx_x;
        int cy = (fc->ctx_y + ch > by + bh) ? (by + bh - ch - 6) : fc->ctx_y;
        gfx_draw_shadow(cx, cy, cw, ch, 8);
        gfx_fill_round_rect(cx, cy, cw, ch, 8, dark ? 0xFF1E293BU : 0xFFFFFFFFU);
        gfx_stroke_round_rect(cx, cy, cw, ch, 8, dark ? 0xFF475569U : 0xFFCBD5E1U);
        for (int k = 0; k < 7; k++) {
            int iy = cy + 6 + k * 30;
            if (pt_in_rect(mx, my, cx + 4, iy, cw - 8, 28))
                gfx_fill_round_rect(cx + 4, iy, cw - 8, 28, 6, 0x330078D4U);
            gfx_draw_text(FONT_12_REG, cx + 12, iy + 7, fg, citems[k]);
        }
    }
}

static void files_event(NovaWin *w, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    FilesCtx *fc = (FilesCtx *)w->user_data;
    if (ev->type == EV_KEY_DOWN && (fc->prompt_mkdir || fc->prompt_dl || fc->prompt_rename)) {
        if (ev->ch == '\n') goto do_prompt;
        if (ev->ch == 27) { fc->prompt_mkdir = fc->prompt_dl = fc->prompt_rename = false; return; }
        ui_input_handle_key(&fc->in_box, ev);
        return;
    }
    if (ev->type == EV_KEY_DOWN) {
        if (ev->ctrl && (ev->ch == 'c' || ev->ch == 'C' || ev->scancode == 0x2E)) {
            files_do_copy_selected(fc, fc->selected);
            return;
        }
        if (ev->ctrl && (ev->ch == 'v' || ev->ch == 'V' || ev->scancode == 0x2F)) {
            if (ui_clipboard_has_file() && fc->mode == 0 && fc->cur_dir[0]) {
                if (ui_is_system_path(fc->cur_dir)) {
                    ui_request_uac("File Explorer", fc->cur_dir, files_uac_paste_cb, fc);
                } else {
                    files_do_paste_exec(fc);
                }
            }
            return;
        }
    }
    if (ev->type == EV_MOUSE_MOVE && fc->mouse_down_item && !ui_get_drag_file()) {
        int dx = ev->mx - fc->down_x, dy = ev->my - fc->down_y;
        if (dx * dx + dy * dy > 36 && fc->down_idx >= 0) {
            fc->moved_since_down = true;
            if (fc->mode == 0 && fc->cur_dir[0] && fc->down_idx < fc->entry_cnt && !fc->entries[fc->down_idx].is_dir) {
                char full[320];
                if (strcmp(fc->cur_dir, "C:\\") == 0) snprintf(full, sizeof(full), "C:\\%s", fc->entries[fc->down_idx].name);
                else snprintf(full, sizeof(full), "%s\\%s", fc->cur_dir, fc->entries[fc->down_idx].name);
                ui_begin_file_drag(fc->entries[fc->down_idx].name, full, 0, 0, ev->mx, ev->my);
            } else if (fc->mode == 1 && fc->sf_cnt > 0 && fc->down_idx < fc->sf_ent_cnt && !fc->sf_ents[fc->down_idx].is_dir) {
                char p[320];
                if (fc->cur_dir[0]) snprintf(p, sizeof(p), "%s\\%s", fc->cur_dir, fc->sf_ents[fc->down_idx].name);
                else snprintf(p, sizeof(p), "%s", fc->sf_ents[fc->down_idx].name);
                ui_begin_file_drag(fc->sf_ents[fc->down_idx].name, p, 1, fc->cur_sf_root, ev->mx, ev->my);
            } else if (fc->mode >= 2 && fc->mode <= 4 && fc->down_idx < fc->mfile_cnt && !fc->mfiles[fc->down_idx].is_dir) {
                ui_begin_file_drag(fc->mfiles[fc->down_idx].name, fc->mfiles[fc->down_idx].path, fc->mode, 0, ev->mx, ev->my);
            }
        }
        return;
    }
    if (ev->type == EV_MOUSE_WHEEL && fc->mode >= 2 && fc->mode <= 5) {
        fc->scroll -= ev->wheel * 3;
        if (fc->scroll < 0) fc->scroll = 0;
        if (fc->mfile_cnt > 12 && fc->scroll > fc->mfile_cnt - 12) fc->scroll = fc->mfile_cnt - 12;
        return;
    }
    if (ev->type == EV_MOUSE_UP) {
        if (fc->mouse_down_item && ev->btn == 1 && !fc->moved_since_down && fc->down_idx >= 0) {
            uint64_t now_c = timer_ms();
            if (fc->last_click_idx == fc->down_idx && (now_c - fc->last_click_ms) <= 500ULL) {
                fc->last_click_idx = -1;
                files_open_item(fc, fc->down_idx);
            } else {
                fc->selected = fc->down_idx;
                fc->last_click_idx = fc->down_idx;
                fc->last_click_ms = now_c;
            }
        }
        fc->mouse_down_item = false;
        return;
    }
    if (ev->type != EV_MOUSE_DOWN) return;

    if (fc->prop_open && ev->btn == 1) {
        int pw = 420, ph = 266, px0 = bx + (bw - pw) / 2, py0 = by + (bh - ph) / 2;
        if (pt_in_rect(ev->mx, ev->my, px0 + 16, py0 + ph - 50, 150, 34)) {
            ui_clipboard_set_text(fc->prop_path);
            snprintf(fc->status, sizeof(fc->status), "Copied address: %s", fc->prop_path);
        } else if (pt_in_rect(ev->mx, ev->my, px0 + pw - 116, py0 + ph - 50, 100, 34) ||
                   !pt_in_rect(ev->mx, ev->my, px0, py0, pw, ph)) {
            fc->prop_open = false;
        }
        return;
    }

    if (fc->ctx_open && ev->btn == 1) {
        int cw = 186, ch = 224;
        int cx = (fc->ctx_x + cw > bx + bw) ? (bx + bw - cw - 6) : fc->ctx_x;
        int cy = (fc->ctx_y + ch > by + bh) ? (by + bh - ch - 6) : fc->ctx_y;
        int cidx = fc->ctx_idx;
        fc->ctx_open = false;
        if (pt_in_rect(ev->mx, ev->my, cx, cy, cw, ch)) {
            int k = (ev->my - cy - 6) / 30;
            if (k == 0) files_open_item(fc, cidx);
            else if (k == 1) files_do_copy_selected(fc, cidx);
            else if (k == 2) {
                if (ui_clipboard_has_file() && fc->mode == 0 && fc->cur_dir[0]) {
                    if (ui_is_system_path(fc->cur_dir)) ui_request_uac("File Explorer", fc->cur_dir, files_uac_paste_cb, fc);
                    else files_do_paste_exec(fc);
                }
            } else if (k == 3) {
                char nm[96] = {0}, fp[384] = {0}; uint64_t sz = 0; bool isd = false;
                if (files_item_info(fc, cidx, nm, sizeof(nm), fp, sizeof(fp), &sz, &isd)) {
                    ui_clipboard_set_text(fp);
                    snprintf(fc->status, sizeof(fc->status), "Copied address: %s (Ctrl+V in Terminal)", fp);
                }
            } else if (k == 4 && fc->mode == 0 && fc->cur_dir[0]) {
                char nm[96] = {0}, fp[384] = {0}; uint64_t sz = 0; bool isd = false;
                if (files_item_info(fc, cidx, nm, sizeof(nm), fp, sizeof(fp), &sz, &isd) && !isd) {
                    snprintf(fc->rename_old, sizeof(fc->rename_old), "%s", fp);
                    fc->prompt_rename = true; fc->prompt_mkdir = false; fc->prompt_dl = false;
                    ui_input_set(&fc->in_box, nm); fc->in_box.focused = true;
                }
            } else if (k == 5 && fc->mode == 0 && fc->cur_dir[0]) {
                fc->selected = cidx;
                if (ui_is_system_path(fc->cur_dir)) ui_request_uac("File Explorer", fc->cur_dir, files_uac_delete_cb, fc);
                else files_do_delete_exec(fc);
            } else if (k == 6) {
                files_open_properties(fc, cidx);
            }
            return;
        }
    }
    if (ev->btn != 1 && ev->btn != 2) return;

    if (pt_in_rect(ev->mx, ev->my, bx + 10, by + 6, 70, 30)) {
        if (fc->mode == 5) {
            if (!fc->cur_dir[0] || strcmp(fc->cur_dir, "/") == 0) { fc->mode = 0; fc->cur_dir[0] = '\0'; }
            else {
                char *sl = strrchr(fc->cur_dir, '/');
                if (sl && sl > fc->cur_dir) *sl = '\0';
                else fc->cur_dir[0] = '\0';
            }
        } else if (fc->mode != 0 && !fc->cur_dir[0]) fc->mode = 0;
        else if (!fc->cur_dir[0] || strcmp(fc->cur_dir, "C:\\") == 0) fc->cur_dir[0] = '\0';
        else {
            char *sl = strrchr(fc->cur_dir, '\\');
            if (sl && sl > fc->cur_dir + 2) *sl = '\0';
            else if (fc->mode == 0) snprintf(fc->cur_dir, 256, "C:\\");
            else fc->cur_dir[0] = '\0';
        }
        files_reload(fc); return;
    }
    if (pt_in_rect(ev->mx, ev->my, bx + 88, by + 6, 108, 30)) {
        fc->prompt_mkdir = true; fc->prompt_dl = false;
        ui_input_set(&fc->in_box, "NewFolder"); fc->in_box.focused = true;
        return;
    }
    if (pt_in_rect(ev->mx, ev->my, bx + 204, by + 6, 130, 30)) {
        fc->prompt_dl = true; fc->prompt_mkdir = false;
        ui_input_set(&fc->in_box, "https://"); fc->in_box.focused = true;
        return;
    }
    if (pt_in_rect(ev->mx, ev->my, bx + 342, by + 6, 76, 30) && fc->selected >= 0) {
        if (fc->mode == 5 && fc->selected < fc->mfile_cnt && !fc->mfiles[fc->selected].is_dir) {
            uint8_t *raw = NULL; size_t sz = 0;
            if (iso_mount_read_file(fc->mfiles[fc->selected].path, &raw, &sz) && raw) {
                char dst[192];
                vfs_mkdir_p("C:\\Downloads");
                snprintf(dst, sizeof(dst), "C:\\Downloads\\%s", fc->mfiles[fc->selected].name);
                vfs_write_file(dst, raw, sz);
                free(raw);
                snprintf(fc->status, sizeof(fc->status), "Extracted %s -> C:\\Downloads (%u B)",
                         fc->mfiles[fc->selected].name, (unsigned)sz);
            }
            return;
        }
        if (fc->mode == 0 && fc->cur_dir[0]) {
            if (ui_is_system_path(fc->cur_dir)) ui_request_uac("File Explorer", fc->cur_dir, files_uac_delete_cb, fc);
            else files_do_delete_exec(fc);
            return;
        }
    }

    for (int i = 0; i < 10; i++) {
        if (pt_in_rect(ev->mx, ev->my, bx + 8, by + 48 + i * 31, 158, 27)) {
            fc->cur_dir[0] = '\0';
            if (i == 0) { fc->mode = 0; }
            else if (i == 1) { fc->mode = 0; snprintf(fc->cur_dir, 256, "C:\\"); }
            else if (i == 2) { fc->mode = 1; }
            else if (i == 3) { fc->mode = 2; }
            else if (i == 4) { fc->mode = 3; }
            else if (i == 5) { fc->mode = 4; }
            else if (i == 6) { fc->mode = 5; }
            else {
                static const char *extra[3] = {"C:\\Desktop", "C:\\Downloads", "C:\\Pictures"};
                fc->mode = 0; snprintf(fc->cur_dir, 256, "%s", extra[i - 7]); vfs_mkdir_p(fc->cur_dir);
            }
            files_reload(fc); return;
        }
    }

    int rx = bx + 184, ry = by + 50, rw = bw - 196;
    if (fc->prompt_mkdir || fc->prompt_dl || fc->prompt_rename) {
        if (pt_in_rect(ev->mx, ev->my, rx + rw - 102, ry + 26, 94, 34)) {
        do_prompt:
            if (fc->prompt_rename) {
                if (ui_is_system_path(fc->cur_dir)) ui_request_uac("File Explorer", fc->cur_dir, files_uac_rename_cb, fc);
                else files_do_rename_exec(fc);
            } else if (fc->prompt_mkdir && fc->in_box.len > 0) {
                if (!fc->cur_dir[0]) { fc->mode = 0; snprintf(fc->cur_dir, 256, "C:\\"); }
                char np[384];
                if (strcmp(fc->cur_dir, "C:\\") == 0) snprintf(np, sizeof(np), "C:\\%s", fc->in_box.buf);
                else snprintf(np, sizeof(np), "%s\\%s", fc->cur_dir, fc->in_box.buf);
                vfs_mkdir_p(np); fc->prompt_mkdir = false; files_reload(fc);
            } else if (fc->prompt_dl && fc->in_box.len > 0) {
                snprintf(fc->status, sizeof(fc->status), "Downloading %s -> C:\\Downloads...", fc->in_box.buf);
                char saved[256] = {0}, err[128] = {0};
                uint64_t bytes = 0;
                if (net_http_download_to_vfs(fc->in_box.buf, NULL, saved, sizeof(saved), &bytes, NULL, NULL, err, sizeof(err))) {
                    fc->mode = 0; snprintf(fc->cur_dir, 256, "C:\\Downloads");
                    fc->prompt_dl = false; files_reload(fc);
                    snprintf(fc->status, sizeof(fc->status), "Downloaded %s (%u MB)", saved, (unsigned)((bytes + 1048575ULL) >> 20));
                } else {
                    snprintf(fc->status, sizeof(fc->status), "Download failed: %s", err);
                }
            }
            return;
        }
        ry += 72;
    }

    if (fc->mode == 0 && !fc->cur_dir[0]) {
        if (pt_in_rect(ev->mx, ev->my, rx, ry, 270, 74)) { fc->mode = 0; snprintf(fc->cur_dir, 256, "C:\\"); files_reload(fc); return; }
        if (pt_in_rect(ev->mx, ev->my, rx + 282, ry, 270, 74)) { fc->mode = 1; files_reload(fc); return; }
        for (int m = 0; m < 3; m++) {
            int dy = ry + 86 + (m / 2) * 84, dx = rx + (m % 2) * 282;
            if (pt_in_rect(ev->mx, ev->my, dx, dy, 270, 74)) { fc->mode = 2 + m; files_reload(fc); return; }
        }
        return;
    }

    int cnt = (fc->mode == 1 && fc->sf_cnt > 0) ? fc->sf_ent_cnt : (fc->mode >= 2 ? fc->mfile_cnt : fc->entry_cnt);
    int start_i = (fc->mode >= 2 && fc->mode <= 5) ? fc->scroll : 0;
    for (int i = start_i; i < cnt; i++) {
        int iy = ry + (i - start_i) * 32;
        if (iy > 900) break;
        if (pt_in_rect(ev->mx, ev->my, rx, iy, rw, 28)) {
            fc->selected = i;
            if (ev->btn == 2) {
                fc->ctx_open = true; fc->ctx_x = ev->mx; fc->ctx_y = ev->my; fc->ctx_idx = i;
                return;
            }
            fc->mouse_down_item = true; fc->moved_since_down = false;
            fc->down_idx = i; fc->down_x = ev->mx; fc->down_y = ev->my;
            return;
        }
    }
    if (ev->btn == 2) {
        fc->ctx_open = true; fc->ctx_x = ev->mx; fc->ctx_y = ev->my; fc->ctx_idx = fc->selected;
    }
}

static void free_ud(NovaWin *w) { free(w->user_data); w->user_data = NULL; }

static void files_close(NovaWin *w) {
    FilesCtx *fc = (FilesCtx *)w->user_data;
    if (fc) { free(fc->mfiles); free(fc); }
    w->user_data = NULL;
}

void app_open_files(const char *start_path) {
    NovaWin *ex = ui_find_window("files");
    if (ex) { ui_focus_window(ex); return; }
    FilesCtx *fc = calloc(1, sizeof(*fc));
    fc->mfiles = calloc(2400, sizeof(NovaMediaFile));
    if (start_path && *start_path) snprintf(fc->cur_dir, 256, "%s", start_path);
    files_reload(fc);
    NovaWin *w = ui_create_window("files", state_app_name(&g_state, "files", "File Explorer"), 780, 530, fc, files_render, files_event, files_close);
    ui_register_win_drop(w, files_on_drop);
}

/* ============================================================================
 * 2. NETWORK / WIFI / ETHERNET (Real e1000 + PCI Scan + WiFi Drivers .NOSP)
 * ============================================================================ */
typedef struct {
    char id[40];
    char name[64];
    char filename[64];
    char vendor[24];
    char pci_id[16];
    char std_band[24];
    char url[256];
    bool is_ethernet;
} RemoteWifiDrv;

typedef struct {
    int            tab; /* 0=WiFi Networks, 1=Drivers (.NOSP), 2=Diagnostics */
    int            drv_src; /* 0=Installed Offline (1000), 1=GitHub (+1000), 2=DVD Drive, 3=USB Drive, 4=Floppy Drive */
    int            drv_filter; /* 0=All, 1=Ethernet (50%), 2=Wi-Fi (50%) */
    UiInput        host;
    UiInput        drv_search;
    char           log[512];
    char           drv_status[160];
    NovaNetHw      hw[8];
    int            hw_cnt;
    NovaWifiDrv    inst_drvs[16];
    int            inst_cnt;
    int            off_total;
    int            off_eth;
    int            off_wifi;
    NovaWifiNet    ssids[8];
    int            ssid_cnt;
    RemoteWifiDrv *repo_drvs;
    int            repo_cnt;
    NovaMediaFile *media_drvs;
    int            media_cnt;
    uint32_t       media_gen;
    int            drv_scroll;
} WifiCtx;

static void wifi_jstr(const char *obj, const char *end, const char *key, char *out, size_t osz) {
    out[0] = '\0';
    char pat[48]; snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(obj, pat);
    if (!p || p >= end) return;
    p = strchr(p + strlen(pat), ':');
    if (!p || p >= end) return;
    p = strchr(p, '"');
    if (!p || p >= end) return;
    p++;
    const char *q = strchr(p, '"');
    if (!q || q > end) return;
    size_t l = (size_t)(q - p);
    if (l >= osz) l = osz - 1;
    memcpy(out, p, l); out[l] = '\0';
}

static void wifi_refresh_log(WifiCtx *wc) {
    const NovaNetState *ns = net_state();
    char ips[24], gws[24], dns[24], ms[24];
    net_fmt_ip(ns->ip, ips, sizeof(ips));
    net_fmt_ip(ns->gateway, gws, sizeof(gws));
    net_fmt_ip(ns->dns, dns, sizeof(dns));
    net_fmt_ip(ns->netmask, ms, sizeof(ms));
    wc->hw_cnt   = wifi_scan_hw(wc->hw, 8);
    wc->inst_cnt = wifi_list_drivers(wc->inst_drvs, 16);
    wc->off_total = wifi_offline_driver_count(&wc->off_eth, &wc->off_wifi);
    wc->ssid_cnt = wifi_scan_ssids(wc->ssids, 8);
    snprintf(wc->log, sizeof(wc->log),
             "Adapter: %s\nActive Driver: %s\nMAC: %02x:%02x:%02x:%02x:%02x:%02x  Link: %s\nIPv4: %s  Mask: %s\nGateway: %s  DNS: %s",
             ns->nic_found ? ns->nic_name : "No e1000/PCI NIC found",
             wifi_active_driver_name(),
             ns->mac[0], ns->mac[1], ns->mac[2], ns->mac[3], ns->mac[4], ns->mac[5],
             ns->link_up ? "UP (1 Gbps)" : "DOWN", ips, ms, gws, dns);
}

static void wifi_fetch_repo_drivers(WifiCtx *wc) {
    if (!wc->repo_drvs) wc->repo_drvs = calloc(1200, sizeof(RemoteWifiDrv));
    if (!wc->repo_drvs) return;
    wc->repo_cnt = 0;
    snprintf(wc->drv_status, sizeof(wc->drv_status), "Fetching 1000 Ethernet & Wi-Fi drivers from GitHub...");
    const char *urls[2] = {
        "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/wifi_drivers.json",
        "http://10.0.2.2:8095/wifi_drivers.json"
    };
    uint8_t *dat = NULL; size_t len = 0; int st = 0; char err[96] = {0};
    for (int u = 0; u < 2; u++) {
        if (net_http_get(urls[u], &dat, &len, &st, NULL, NULL, err, sizeof(err)) && dat) break;
        free(dat); dat = NULL;
    }
    if (!dat) {
        snprintf(wc->drv_status, sizeof(wc->drv_status), "Driver repo offline (%s) - 1000 offline drivers active!", err);
        return;
    }
    const char *cur = (const char *)dat;
    const char *arr = strstr(cur, "\"drivers\"");
    if (arr) cur = arr;
    int gh_eth = 0, gh_wifi = 0;
    while (wc->repo_cnt < 1200) {
        const char *ob = strchr(cur, '{');
        if (!ob) break;
        const char *cb = strchr(ob, '}');
        if (!cb) break;
        RemoteWifiDrv *d = &wc->repo_drvs[wc->repo_cnt];
        memset(d, 0, sizeof(*d));
        char kbuf[24] = {0};
        wifi_jstr(ob, cb, "id", d->id, sizeof(d->id));
        wifi_jstr(ob, cb, "name", d->name, sizeof(d->name));
        wifi_jstr(ob, cb, "filename", d->filename, sizeof(d->filename));
        wifi_jstr(ob, cb, "vendor", d->vendor, sizeof(d->vendor));
        wifi_jstr(ob, cb, "pci_id", d->pci_id, sizeof(d->pci_id));
        wifi_jstr(ob, cb, "std", d->std_band, sizeof(d->std_band));
        wifi_jstr(ob, cb, "kind", kbuf, sizeof(kbuf));
        wifi_jstr(ob, cb, "url", d->url, sizeof(d->url));
        d->is_ethernet = (strcasecmp(kbuf, "Ethernet") == 0 || strstr(d->std_band, "802.3") != NULL);
        if (d->id[0] && d->url[0]) {
            wc->repo_cnt++;
            if (d->is_ethernet) gh_eth++; else gh_wifi++;
        }
        cur = cb + 1;
    }
    free(dat);
    snprintf(wc->drv_status, sizeof(wc->drv_status),
             "Loaded %d drivers from GitHub (%d Ethernet + %d Wi-Fi)", wc->repo_cnt, gh_eth, gh_wifi);
    serial_printf("[WIFI] %s\n", wc->drv_status);
}

static bool is_nosp_ext(const char *nm) {
    size_t l = strlen(nm);
    return l > 5 && strcasecmp(nm + l - 5, ".nosp") == 0;
}

static void wifi_scan_media_drivers(WifiCtx *wc, int src) {
    wc->drv_src = src;
    wc->media_cnt = 0;
    wc->drv_scroll = 0;
    wc->media_gen = media_generation();
    if (src == 0) {
        wc->off_total = wifi_offline_driver_count(&wc->off_eth, &wc->off_wifi);
        snprintf(wc->drv_status, sizeof(wc->drv_status),
                 "Offline Pre-installed Pack: %d drivers (%d Ethernet + %d Wi-Fi, no internet needed)",
                 wc->off_total, wc->off_eth, wc->off_wifi);
        return;
    }
    if (src == 1) {
        if (wc->repo_cnt == 0 && net_state()->dhcp_ok) wifi_fetch_repo_drivers(wc);
        else snprintf(wc->drv_status, sizeof(wc->drv_status), "GitHub nosp-repo-27500: %d online drivers (500 Ethernet + 500 Wi-Fi)", wc->repo_cnt);
        return;
    }
    if (!wc->media_drvs) wc->media_drvs = calloc(1200, sizeof(NovaMediaFile));
    if (!wc->media_drvs) return;
    media_init();
    NovaMediaKind mk = (src == 2) ? MEDIA_DVD : (src == 3 ? MEDIA_USB : MEDIA_FLOPPY);
    const char *mname = (src == 2) ? "DVD Drive (D:)" : (src == 3 ? "USB Drive (U:)" : "Floppy Drive (A:)");
    NovaMediaFile *tmp = calloc(1200, sizeof(NovaMediaFile));
    if (!tmp) return;
    int n = 0;
    if (src == 2 || src == 3) {
        int nd = media_list_dir(mk, "/drivers", tmp, 1200);
        for (int i = 0; i < nd && wc->media_cnt < 1200; i++) {
            if (!tmp[i].is_dir && is_nosp_ext(tmp[i].name)) wc->media_drvs[wc->media_cnt++] = tmp[i];
        }
        n = media_list_dir(mk, "/", tmp, 1200);
        for (int i = 0; i < n && wc->media_cnt < 1200; i++) {
            if (!tmp[i].is_dir && is_nosp_ext(tmp[i].name)) wc->media_drvs[wc->media_cnt++] = tmp[i];
        }
    } else {
        n = media_list_dir(mk, "/", tmp, 1200);
        for (int i = 0; i < n && wc->media_cnt < 1200; i++) {
            if (!tmp[i].is_dir && is_nosp_ext(tmp[i].name)) wc->media_drvs[wc->media_cnt++] = tmp[i];
        }
    }
    free(tmp);
    if (wc->media_cnt > 0) {
        snprintf(wc->drv_status, sizeof(wc->drv_status), "Found %d .NOSP drivers on %s", wc->media_cnt, mname);
    } else {
        snprintf(wc->drv_status, sizeof(wc->drv_status), "No .NOSP drivers found on %s (insert media or attach ISO/disk)", mname);
    }
}

static bool media_drv_matches(const NovaMediaFile *mf, const UiInput *q) {
    if (q->len <= 0) return true;
    for (int k = 0; mf->name[k]; k++)
        if (strncasecmp(mf->name + k, q->buf, (size_t)q->len) == 0) return true;
    for (int k = 0; mf->path[k]; k++)
        if (strncasecmp(mf->path + k, q->buf, (size_t)q->len) == 0) return true;
    return false;
}

static bool drv_matches(const RemoteWifiDrv *d, int filter_mode, const UiInput *q) {
    if (filter_mode == 1 && !d->is_ethernet) return false;
    if (filter_mode == 2 && d->is_ethernet) return false;
    if (q->len <= 0) return true;
    for (int k = 0; d->name[k]; k++)
        if (strncasecmp(d->name + k, q->buf, (size_t)q->len) == 0) return true;
    for (int k = 0; d->vendor[k]; k++)
        if (strncasecmp(d->vendor + k, q->buf, (size_t)q->len) == 0) return true;
    for (int k = 0; d->pci_id[k]; k++)
        if (strncasecmp(d->pci_id + k, q->buf, (size_t)q->len) == 0) return true;
    return false;
}

static void wifi_render(NovaWin *w, int bx, int by, int bw, int bh) {
    WifiCtx *wc = (WifiCtx *)w->user_data;
    bool dark = (strcmp(g_state.theme, "dark") == 0);
    uint32_t fg = dark ? 0xFFF1F5F9U : 0xFF0F172AU;
    uint32_t sub = 0xFF64748BU;
    int mx = 0, my = 0, mb = 0; input_get_mouse(&mx, &my, &mb);

    gfx_draw_text(FONT_22_BLD, bx + 18, by + 12, fg, "WiFi & Ethernet Manager");
    ui_draw_button(bx + 18,  by + 52, 138, 32, "Networks", wc->tab == 0, dark, mx, my);
    ui_draw_button(bx + 164, by + 52, 196, 32, "Drivers (1000 + GitHub)", wc->tab == 1, dark, mx, my);
    ui_draw_button(bx + 368, by + 52, 138, 32, "Diagnostics / Ping", wc->tab == 2, dark, mx, my);

    if (wc->tab == 0) {
        const NovaNetState *ns = net_state();
        char ips[24]; net_fmt_ip(ns->ip, ips, sizeof(ips));
        gfx_fill_round_rect(bx + 18, by + 96, bw - 36, 56, 10, dark ? 0xFF1E293BU : 0xFFEFF6FFU);
        char st_line[160];
        bool has_radio = wifi_has_hw_radio();
        snprintf(st_line, sizeof(st_line), "%s  •  IP: %s  •  Adapter: %s",
                 has_radio && g_state.wifi_connected && g_state.wifi_ssid[0]
                     ? g_state.wifi_ssid
                     : (ns->dhcp_ok ? "Wired Ethernet Active (1 Gbps)" : "Disconnected"),
                 ips, wifi_active_driver_name());
        gfx_draw_text(FONT_14_BLD, bx + 32, by + 105,
                      (has_radio && g_state.wifi_connected) || ns->dhcp_ok ? 0xFF16A34AU : fg,
                      has_radio && g_state.wifi_connected ? "WiFi Connected (Signal: Excellent)"
                                                          : (ns->dhcp_ok ? "Connected via Wired Ethernet (Intel PRO/1000)" : "No Network Connection"));
        gfx_clip_push(bx + 32, by + 126, bw - 64, 20);
        gfx_draw_text(FONT_12_REG, bx + 32, by + 128, sub, st_line);
        gfx_clip_pop();

        int sy = by + 164;
        if (wc->ssid_cnt == 0) {
            gfx_fill_round_rect(bx + 18, sy, bw - 36, 86, 10, dark ? 0xFF141E30U : 0xFFF8FAFCU);
            gfx_draw_text(FONT_14_BLD, bx + 32, sy + 16, fg, "No Wi-Fi Radio Detected on This Machine");
            gfx_draw_text(FONT_12_REG, bx + 32, sy + 42, sub,
                          "Only physical network adapters detected on PCI are shown (no simulated Wi-Fi SSIDs).");
            gfx_draw_text(FONT_12_REG, bx + 32, sy + 62, sub,
                          "Attach a Wi-Fi card & install its .NOSP driver in the next tab, or use Wired Ethernet.");
        }
        for (int i = 0; i < wc->ssid_cnt && sy + 44 < by + bh; i++) {
            const NovaWifiNet *sn = &wc->ssids[i];
            bool cur = (g_state.wifi_connected && strcmp(g_state.wifi_ssid, sn->ssid) == 0);
            gfx_fill_round_rect(bx + 18, sy, bw - 36, 42, 8, cur ? (dark ? 0xFF1E3A5FU : 0xFFE0F2FEU) : (dark ? 0xFF141E30U : 0xFFF8FAFCU));
            /* Crisp 4 signal bars */
            int bars = sn->rssi_pct > 85 ? 4 : (sn->rssi_pct > 65 ? 3 : (sn->rssi_pct > 40 ? 2 : 1));
            for (int b = 0; b < 4; b++) {
                uint32_t bc = (b < bars) ? (cur ? 0xFF0078D4U : 0xFF16A34AU) : 0xFFCBD5E1U;
                gfx_fill_rect(bx + 28 + b * 5, sy + 26 - (b + 1) * 4, 3, (b + 1) * 4, bc);
            }
            gfx_draw_text(FONT_14_BLD, bx + 58, sy + 6, fg, sn->ssid);
            char meta[64];
            snprintf(meta, sizeof(meta), "%s • %s • %s (%d%%)", sn->band, sn->channel, sn->secured ? "WPA3/WPA2" : "Open", sn->rssi_pct);
            gfx_draw_text(FONT_12_REG, bx + 58, sy + 24, sub, meta);
            ui_draw_button(bx + bw - 134, sy + 6, 104, 30, cur ? "Disconnect" : "Connect", !cur, dark, mx, my);
            sy += 48;
        }
    } else if (wc->tab == 1) {
        char hw_hdr[144];
        if (wc->hw_cnt > 0) {
            snprintf(hw_hdr, sizeof(hw_hdr), "PCI: %s  |  Pre-installed: %d (%d Eth + %d WiFi)  |  GitHub: +1000",
                     wc->hw[0].device_name, wc->off_total, wc->off_eth, wc->off_wifi);
        } else {
            snprintf(hw_hdr, sizeof(hw_hdr), "Pre-installed Offline Drivers: %d (%d Eth + %d WiFi)  |  GitHub Catalog: +1000",
                     wc->off_total, wc->off_eth, wc->off_wifi);
        }
        gfx_draw_text(FONT_12_REG, bx + 18, by + 92, fg, hw_hdr);

        /* Source Selector: Installed Offline (1000), GitHub (+1000), DVD, USB, Floppy */
        ui_draw_button(bx + 18,  by + 112, 126, 28, "Installed (1000)", wc->drv_src == 0, dark, mx, my);
        ui_draw_button(bx + 148, by + 112, 118, 28, "GitHub (+1000)",   wc->drv_src == 1, dark, mx, my);
        ui_draw_button(bx + 270, by + 112, 74,  28, "DVD",              wc->drv_src == 2, dark, mx, my);
        ui_draw_button(bx + 348, by + 112, 68,  28, "USB",              wc->drv_src == 3, dark, mx, my);
        ui_draw_button(bx + 420, by + 112, 74,  28, "Floppy",           wc->drv_src == 4, dark, mx, my);
        ui_draw_button(bx + bw - 216, by + 112, 54, 28, "All",  wc->drv_filter == 0, dark, mx, my);
        ui_draw_button(bx + bw - 158, by + 112, 74, 28, "Eth",  wc->drv_filter == 1, dark, mx, my);
        ui_draw_button(bx + bw - 80,  by + 112, 64, 28, "WiFi", wc->drv_filter == 2, dark, mx, my);

        ui_draw_input(&wc->drv_search, bx + 18, by + 146, bw - 260, 30, dark);
        ui_draw_button(bx + bw - 234, by + 146, 30, 30, "^", false, dark, mx, my);
        ui_draw_button(bx + bw - 198, by + 146, 30, 30, "v", false, dark, mx, my);
        ui_draw_button(bx + bw - 160, by + 146, 142, 30,
                       wc->drv_src == 1 ? "Fetch GitHub" : (wc->drv_src == 0 ? "Refresh Offline" : "Rescan Media"), true, dark, mx, my);
        gfx_draw_text(FONT_12_REG, bx + 18, by + 182,
                      ((wc->drv_src == 0 && wc->off_total > 0) || (wc->drv_src == 1 && wc->repo_cnt > 0) || (wc->drv_src >= 2 && wc->media_cnt > 0)) ? 0xFF16A34AU : sub,
                      wc->drv_status[0] ? wc->drv_status : "1000 Offline Drivers pre-installed (500 Eth + 500 WiFi) • +1000 more on GitHub.");

        if (wc->drv_src >= 2 && wc->media_gen != media_generation()) {
            wifi_scan_media_drivers(wc, wc->drv_src);
        }
        int ly = by + 202, vis = 0;
        gfx_clip_push(bx + 12, ly, bw - 24, bh - (ly - by) - 8);
        if (wc->drv_src >= 2) {
            if (wc->media_cnt == 0) {
                gfx_fill_round_rect(bx + 18, ly, bw - 36, 44, 8, dark ? 0xFF1E293BU : 0xFFF1F5F9U);
                gfx_draw_text(FONT_12_REG, bx + 28, ly + 14, sub,
                              "No .NOSP drivers found on selected drive. Attach driver media and click Rescan Media.");
            }
            for (int i = 0; i < wc->media_cnt; i++) {
                const NovaMediaFile *mf = &wc->media_drvs[i];
                if (!media_drv_matches(mf, &wc->drv_search)) continue;
                if (vis < wc->drv_scroll) { vis++; continue; }
                int ry = ly + (vis - wc->drv_scroll) * 46;
                if (ry > by + bh - 20) break;
                gfx_fill_round_rect(bx + 18, ry, bw - 36, 40, 8, dark ? 0xFF1E293BU : 0xFFF8FAFCU);
                char sl[128];
                snprintf(sl, sizeof(sl), "%s (%u KB)  •  Source: %s", mf->path,
                         (unsigned)((mf->size + 1023U) / 1024U),
                         wc->drv_src == 2 ? "DVD (D:)" : (wc->drv_src == 3 ? "USB (U:)" : "Floppy (A:)"));
                gfx_clip_push(bx + 26, ry + 3, bw - 165, 34);
                gfx_draw_text(FONT_12_REG, bx + 26, ry + 5, fg, mf->name);
                gfx_draw_text(FONT_12_REG, bx + 26, ry + 21, sub, sl);
                gfx_clip_pop();
                ui_draw_button(bx + bw - 126, ry + 6, 98, 28, "Install .NOSP", true, dark, mx, my);
                vis++;
            }
        } else if (wc->drv_src == 0) {
            NovaWifiDrv page_drvs[12];
            int total_m = 0;
            int got = wifi_list_offline_pack(page_drvs, 12, wc->drv_filter, wc->drv_search.buf, wc->drv_scroll, &total_m);
            if (got == 0) {
                for (int i = 0; i < wc->inst_cnt; i++) {
                    int ry = ly + i * 44;
                    if (ry > by + bh - 20) break;
                    gfx_fill_round_rect(bx + 18, ry, bw - 36, 38, 8, dark ? 0xFF1E293BU : 0xFFF1F5F9U);
                    char dl[128];
                    snprintf(dl, sizeof(dl), "%s  [%04x:%04x • %s • %u Mbps]", wc->inst_drvs[i].chipset,
                             wc->inst_drvs[i].vendor_id, wc->inst_drvs[i].device_id, wc->inst_drvs[i].standard, wc->inst_drvs[i].max_mbps);
                    gfx_draw_text(FONT_12_REG, bx + 28, ry + 11, fg, dl);
                }
            } else {
                for (int i = 0; i < got; i++) {
                    int ry = ly + i * 46;
                    if (ry > by + bh - 20) break;
                    const NovaWifiDrv *d = &page_drvs[i];
                    gfx_fill_round_rect(bx + 18, ry, bw - 36, 40, 8, dark ? 0xFF1E293BU : 0xFFF8FAFCU);
                    char tl[96], sl[112];
                    snprintf(tl, sizeof(tl), "[%s] %s", d->is_ethernet ? "Ethernet" : "Wi-Fi", d->chipset);
                    snprintf(sl, sizeof(sl), "%s  •  PCI %04x:%04x  •  %s (%u Mbps)", d->filename, d->vendor_id, d->device_id, d->standard, d->max_mbps);
                    gfx_clip_push(bx + 26, ry + 3, bw - 165, 34);
                    gfx_draw_text(FONT_12_REG, bx + 26, ry + 5, fg, tl);
                    gfx_draw_text(FONT_12_REG, bx + 26, ry + 21, sub, sl);
                    gfx_clip_pop();
                    ui_draw_button(bx + bw - 126, ry + 6, 98, 28, d->active ? "Active" : "Load Offline", !d->active, dark, mx, my);
                }
            }
        } else {
            for (int i = 0; i < wc->repo_cnt; i++) {
                const RemoteWifiDrv *d = &wc->repo_drvs[i];
                if (!drv_matches(d, wc->drv_filter, &wc->drv_search)) continue;
                if (vis < wc->drv_scroll) { vis++; continue; }
                int ry = ly + (vis - wc->drv_scroll) * 46;
                if (ry > by + bh - 20) break;
                gfx_fill_round_rect(bx + 18, ry, bw - 36, 40, 8, dark ? 0xFF1E293BU : 0xFFF8FAFCU);
                char tl[96], sl[96];
                snprintf(tl, sizeof(tl), "[%s] %s (%s)", d->is_ethernet ? "Ethernet" : "Wi-Fi", d->name, d->filename);
                snprintf(sl, sizeof(sl), "PCI %s  •  %s  •  %s", d->pci_id, d->vendor, d->std_band);
                gfx_clip_push(bx + 26, ry + 3, bw - 165, 34);
                gfx_draw_text(FONT_12_REG, bx + 26, ry + 5, fg, tl);
                gfx_draw_text(FONT_12_REG, bx + 26, ry + 21, sub, sl);
                gfx_clip_pop();
                ui_draw_button(bx + bw - 126, ry + 6, 98, 28, "Install .NOSP", true, dark, mx, my);
                vis++;
            }
        }
        gfx_clip_pop();
    } else {
        ui_draw_input(&wc->host, bx + 18, by + 98, 260, 34, dark);
        ui_draw_button(bx + 288, by + 98, 100, 34, "Ping Host", true, dark, mx, my);
        ui_draw_button(bx + 398, by + 98, 130, 34, "Renew DHCP", false, dark, mx, my);

        gfx_fill_round_rect(bx + 18, by + 146, bw - 36, 220, 10, dark ? 0xFF1E293BU : 0xFFF1F5F9U);
        int y = by + 162;
        const char *p = wc->log;
        while (*p && y < by + 356) {
            char line[160]; int k = 0;
            while (*p && *p != '\n' && k < 159) line[k++] = *p++;
            line[k] = '\0';
            if (*p == '\n') p++;
            gfx_draw_text(FONT_14_REG, bx + 32, y, fg, line);
            y += 26;
        }
    }
}

static void wifi_event(NovaWin *w, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    WifiCtx *wc = (WifiCtx *)w->user_data;
    if (ev->type == EV_KEY_DOWN) {
        if (wc->tab == 1) { ui_input_handle_key(&wc->drv_search, ev); wc->drv_scroll = 0; }
        else if (wc->tab == 2) ui_input_handle_key(&wc->host, ev);
        return;
    }
    if (ev->type == EV_MOUSE_WHEEL && wc->tab == 1) {
        wc->drv_scroll -= ev->wheel * 3;
        if (wc->drv_scroll < 0) wc->drv_scroll = 0;
        return;
    }
    if (ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;

    if (pt_in_rect(ev->mx, ev->my, bx + 18, by + 52, 138, 32)) { wc->tab = 0; return; }
    if (pt_in_rect(ev->mx, ev->my, bx + 164, by + 52, 196, 32)) {
        wc->tab = 1;
        wc->off_total = wifi_offline_driver_count(&wc->off_eth, &wc->off_wifi);
        if (wc->drv_src == 0) {
            snprintf(wc->drv_status, sizeof(wc->drv_status),
                     "Offline Pre-installed Pack: %d drivers (%d Ethernet + %d Wi-Fi, no internet needed)",
                     wc->off_total, wc->off_eth, wc->off_wifi);
        }
        return;
    }
    if (pt_in_rect(ev->mx, ev->my, bx + 368, by + 52, 138, 32)) { wc->tab = 2; wifi_refresh_log(wc); return; }

    if (wc->tab == 0) {
        int sy = by + 164;
        for (int i = 0; i < wc->ssid_cnt && sy + 44 < by + bh; i++) {
            if (pt_in_rect(ev->mx, ev->my, bx + bw - 134, sy + 6, 104, 30)) {
                if (g_state.wifi_connected && strcmp(g_state.wifi_ssid, wc->ssids[i].ssid) == 0) wifi_disconnect();
                else wifi_connect_ssid(wc->ssids[i].ssid);
                wifi_refresh_log(wc);
                return;
            }
            sy += 48;
        }
    } else if (wc->tab == 1) {
        if (pt_in_rect(ev->mx, ev->my, bx + 18,  by + 112, 126, 28)) { wifi_scan_media_drivers(wc, 0); return; }
        if (pt_in_rect(ev->mx, ev->my, bx + 148, by + 112, 118, 28)) { wifi_scan_media_drivers(wc, 1); return; }
        if (pt_in_rect(ev->mx, ev->my, bx + 270, by + 112, 74,  28)) { wifi_scan_media_drivers(wc, 2); return; }
        if (pt_in_rect(ev->mx, ev->my, bx + 348, by + 112, 68,  28)) { wifi_scan_media_drivers(wc, 3); return; }
        if (pt_in_rect(ev->mx, ev->my, bx + 420, by + 112, 74,  28)) { wifi_scan_media_drivers(wc, 4); return; }
        if (pt_in_rect(ev->mx, ev->my, bx + bw - 216, by + 112, 54, 28)) { wc->drv_filter = 0; wc->drv_scroll = 0; return; }
        if (pt_in_rect(ev->mx, ev->my, bx + bw - 158, by + 112, 74, 28)) { wc->drv_filter = 1; wc->drv_scroll = 0; return; }
        if (pt_in_rect(ev->mx, ev->my, bx + bw - 80,  by + 112, 64, 28)) { wc->drv_filter = 2; wc->drv_scroll = 0; return; }

        wc->drv_search.focused = pt_in_rect(ev->mx, ev->my, bx + 18, by + 146, bw - 260, 30);
        if (pt_in_rect(ev->mx, ev->my, bx + bw - 234, by + 146, 30, 30)) { if (wc->drv_scroll > 0) wc->drv_scroll--; return; }
        if (pt_in_rect(ev->mx, ev->my, bx + bw - 198, by + 146, 30, 30)) { wc->drv_scroll += 5; return; }
        if (pt_in_rect(ev->mx, ev->my, bx + bw - 160, by + 146, 142, 30)) {
            if (wc->drv_src == 1) wifi_fetch_repo_drivers(wc);
            else wifi_scan_media_drivers(wc, wc->drv_src);
            return;
        }

        int ly = by + 202, vis = 0;
        if (wc->drv_src >= 2) {
            NovaMediaKind mk = (wc->drv_src == 2) ? MEDIA_DVD : (wc->drv_src == 3 ? MEDIA_USB : MEDIA_FLOPPY);
            for (int i = 0; i < wc->media_cnt; i++) {
                const NovaMediaFile *mf = &wc->media_drvs[i];
                if (!media_drv_matches(mf, &wc->drv_search)) continue;
                if (vis < wc->drv_scroll) { vis++; continue; }
                int ry = ly + (vis - wc->drv_scroll) * 46;
                if (ry > by + bh - 20) break;
                if (pt_in_rect(ev->mx, ev->my, bx + bw - 126, ry + 6, 98, 28)) {
                    uint8_t *pkg = NULL; size_t plen = 0; char err[96] = {0}, did[48] = {0};
                    if (!media_read_file(mk, mf->path, &pkg, &plen)) {
                        snprintf(wc->drv_status, sizeof(wc->drv_status), "Read failed from media: %s", mf->path);
                        return;
                    }
                    if (wifi_install_driver_nosp(pkg, plen, mf->name, did, sizeof(did), err, sizeof(err))) {
                        snprintf(wc->drv_status, sizeof(wc->drv_status), "Installed %s from %s -> C:\\Drivers\\%s.elf",
                                 mf->name, wc->drv_src == 2 ? "DVD" : (wc->drv_src == 3 ? "USB" : "Floppy"), did);
                        wc->inst_cnt = wifi_list_drivers(wc->inst_drvs, 16);
                    } else {
                        snprintf(wc->drv_status, sizeof(wc->drv_status), "Install error: %s", err);
                    }
                    free(pkg);
                    return;
                }
                vis++;
            }
            return;
        }
        if (wc->drv_src == 0) {
            NovaWifiDrv page_drvs[12];
            int total_m = 0;
            int got = wifi_list_offline_pack(page_drvs, 12, wc->drv_filter, wc->drv_search.buf, wc->drv_scroll, &total_m);
            for (int i = 0; i < got; i++) {
                int ry = ly + i * 46;
                if (ry > by + bh - 20) break;
                if (pt_in_rect(ev->mx, ev->my, bx + bw - 126, ry + 6, 98, 28)) {
                    snprintf(g_state.active_wifi_drv, sizeof(g_state.active_wifi_drv), "%s", page_drvs[i].chipset);
                    state_save(&g_state);
                    snprintf(wc->drv_status, sizeof(wc->drv_status), "Activated Offline %s Driver: %s (%04x:%04x)",
                             page_drvs[i].is_ethernet ? "Ethernet" : "Wi-Fi", page_drvs[i].chipset,
                             page_drvs[i].vendor_id, page_drvs[i].device_id);
                    return;
                }
            }
            return;
        }
        for (int i = 0; i < wc->repo_cnt; i++) {
            const RemoteWifiDrv *d = &wc->repo_drvs[i];
            if (!drv_matches(d, wc->drv_filter, &wc->drv_search)) continue;
            if (vis < wc->drv_scroll) { vis++; continue; }
            int ry = ly + (vis - wc->drv_scroll) * 46;
            if (ry > by + bh - 20) break;
            if (pt_in_rect(ev->mx, ev->my, bx + bw - 126, ry + 6, 98, 28)) {
                snprintf(wc->drv_status, sizeof(wc->drv_status), "Downloading %s...", d->filename);
                uint8_t *pkg = NULL; size_t plen = 0; int st = 0; char err[96] = {0}, did[48] = {0};
                if (!net_http_get(d->url, &pkg, &plen, &st, NULL, NULL, err, sizeof(err))) {
                    snprintf(wc->drv_status, sizeof(wc->drv_status), "Download failed: %s", err);
                    return;
                }
                if (wifi_install_driver_nosp(pkg, plen, d->filename, did, sizeof(did), err, sizeof(err))) {
                    snprintf(wc->drv_status, sizeof(wc->drv_status), "Installed %s (%s) -> C:\\Drivers\\%s.elf", d->filename, d->pci_id, did);
                    wc->inst_cnt = wifi_list_drivers(wc->inst_drvs, 16);
                } else {
                    snprintf(wc->drv_status, sizeof(wc->drv_status), "Install error: %s", err);
                }
                free(pkg);
                return;
            }
            vis++;
        }
    } else {
        wc->host.focused = pt_in_rect(ev->mx, ev->my, bx + 18, by + 98, 260, 34);
        if (pt_in_rect(ev->mx, ev->my, bx + 288, by + 98, 100, 34)) {
            uint32_t ip = 0; int rtt = 0;
            wifi_refresh_log(wc);
            if (net_dns_resolve(wc->host.buf, &ip) && net_ping(ip, &rtt)) {
                char ips[24]; net_fmt_ip(ip, ips, sizeof(ips));
                snprintf(wc->log + strlen(wc->log), sizeof(wc->log) - strlen(wc->log),
                         "\nPing %s (%s): reply in %d ms!", wc->host.buf, ips, rtt);
            } else {
                snprintf(wc->log + strlen(wc->log), sizeof(wc->log) - strlen(wc->log),
                         "\nPing %s: timed out / unreachable.", wc->host.buf);
            }
        } else if (pt_in_rect(ev->mx, ev->my, bx + 398, by + 98, 130, 34)) {
            net_dhcp_renew();
            wifi_refresh_log(wc);
        }
    }
}

static void wifi_close(NovaWin *w) {
    WifiCtx *wc = (WifiCtx *)w->user_data;
    if (wc) { free(wc->repo_drvs); free(wc->media_drvs); free(wc); }
    w->user_data = NULL;
}

void app_open_wifi(void) {
    NovaWin *ex = ui_find_window("wifi");
    if (ex) { ui_focus_window(ex); return; }
    WifiCtx *wc = calloc(1, sizeof(*wc));
    wc->media_drvs = calloc(2400, sizeof(NovaMediaFile));
    wc->media_gen = media_generation();
    ui_input_set(&wc->host, "1.1.1.1");
    snprintf(wc->drv_search.placeholder, sizeof(wc->drv_search.placeholder), "Search 1000+ WiFi drivers (Intel, Realtek, AX210, 8086...)");
    wifi_refresh_log(wc);
    ui_create_window("wifi", "WiFi / Ethernet", 740, 480, wc, wifi_render, wifi_event, wifi_close);
}

/* ============================================================================
 * 3. SETTINGS (About, Screen, Personalization, Time & Date, Activation, Update)
 * ============================================================================ */
typedef struct {
    char version[24];
    char label[48];
    char eol_date[16];
    char max_target[24];
    char pkg_id[48];
    char dl_url[256];
    char kurl[256];
    char kurl_x86[256];
    char nurl[256];
    char nurl_x86[256];
} UpdVerOpt;

typedef struct {
    int  tab; /* 0=About, 1=Screen, 2=Pers, 3=Time, 4=Act, 5=Update, 6=Advanced, 7=Accounts & PIN */
    NovaDispMode modes[8];
    int  mode_cnt;
    char gpu_name[64];
    UiInput key_in;
    UiInput user_in;
    UiInput pc_in;
    UiInput pin_in;
    char acct_msg[128];
    char msg[220];
    char upd_msg[220];
    char upd_pkg_name[64];
    char upd_pkg_url[256];
    char upd_sec_title[96];
    char upd_nosp_url[256];
    char upd_nosp_name[64];
    char upd_kernel_url[256];
    char upd_sec_month[24];
    char upd_target_build[32];
    char upd_max_build[24];
    char req_next_ver[32];
    char req_min_ram[16];
    char req_min_cpu[64];
    char req_tpm[48];
    bool upd_available;
    bool upd_reboot_req;
    int  upd_beta_idx; /* 0=Current/Auto, 1=Beta 7 (27600), ... */
    int  adv_mode;     /* 0=Menu, 1=Confirm Revert Reason, 2=Select Older Version */
    int  ver_page;     /* List scroll offset inside Advanced Revert */
    UiInput revert_reason_in;
    char revert_fb_status[160];
    UpdVerOpt ver_raw[48];
    int  ver_raw_cnt;
    UpdVerOpt ver_opts[48];
    int  ver_count;
    int  ver_idx;
    bool     dl_active;
    uint64_t dl_got;
    uint64_t dl_total;
    int      dl_pct;
} SettingsCtx;

static void settings_seed_default_vers(SettingsCtx *sc) {
    static const struct { const char *ver; const char *lbl; const char *eol; const char *pkg; bool has_nosp; } defs[40] = {
        {"1.00.0000",   "1.00.0000 (OG Nov 2026)",   "2026-12-07", "VER-1.00.0000",   false},
        {"1.00.0000.1", "1.00.0000.1 (.1 Notif EOL)","2027-01-31", "VER-1.00.0000.1", true},
        {"1.00.0000.2", "1.00.0000.2 (.2 Fix)",      "2027-01-31", "VER-1.00.0000.2", true},
        {"1.01.0000",   "1.01.0000 (OG Nov 2026)",   "2026-12-10", "VER-1.01.0000",   false},
        {"1.01.0000.1", "1.01.0000.1 (.1 Notif EOL)","2027-01-31", "VER-1.01.0000.1", true},
        {"1.01.0000.2", "1.01.0000.2 (.2 Fix)",      "2027-01-31", "VER-1.01.0000.2", true},
        {"1.02.0000",   "1.02.0000 (OG Nov 2026)",   "2026-12-10", "VER-1.02.0000",   false},
        {"1.02.0000.1", "1.02.0000.1 (.1 Notif EOL)","2027-01-31", "VER-1.02.0000.1", true},
        {"1.02.1000",   "1.02.1000 (OG Nov 2026)",   "2026-12-14", "VER-1.02.1000",   false},
        {"1.02.1000.1", "1.02.1000.1 (.1 Notif EOL)","2027-01-31", "VER-1.02.1000.1", true},
        {"1.02.2000",   "1.02.2000 (OG Nov 2026)",   "2026-12-14", "VER-1.02.2000",   false},
        {"1.02.2000.1", "1.02.2000.1 (.1 Notif EOL)","2027-01-31", "VER-1.02.2000.1", true},
        {"1.02.3000",   "1.02.3000 (OG Nov 2026)",   "2026-12-15", "VER-1.02.3000",   false},
        {"1.02.3000.1", "1.02.3000.1 (.1 Notif EOL)","2027-01-31", "VER-1.02.3000.1", true},
        {"1.02.4000",   "1.02.4000 (OG Nov 2026)",   "2026-12-15", "VER-1.02.4000",   false},
        {"1.02.4000.1", "1.02.4000.1 (.1 Notif EOL)","2027-01-31", "VER-1.02.4000.1", true},
        {"1.02.5000",   "1.02.5000 (OG LTS Base)",   "2027-11-20", "VER-1.02.5000",   false},
        {"1.02.5000.1", "1.02.5000.1 (.1 LTS Notif)","2027-12-20", "VER-1.02.5000.1", true},
        {"1.03.0000",   "1.03.0000 (OG Nov 2026)",   "2026-12-20", "VER-1.03.0000",   false},
        {"1.03.1000",   "1.03.1000 (OG Nov 2026)",   "2026-12-21", "VER-1.03.1000",   false},
        {"1.03.2000",   "1.03.2000 (OG Nov 2026)",   "2026-12-21", "VER-1.03.2000",   false},
        {"1.03.3000",   "1.03.3000 (OG Nov 2026)",   "2026-12-21", "VER-1.03.3000",   false},
        {"1.03.4000",   "1.03.4000 (OG Nov 2026)",   "2026-12-21", "VER-1.03.4000",   false},
        {"1.03.5000",   "1.03.5000 (OG 1.03 LTS)",   "2027-11-21", "VER-1.03.5000",   false},
        {"1.03.5000.1", "1.03.5000.1 (1.03 LTS .1)", "2027-12-05", "VER-1.03.5000.1", false},
        {"1.03.5000.2", "1.03.5000.2 (.2 Bugfix)",   "2027-12-05", "VER-1.03.5000.2", true},
        {"27000",       "27000 (2.00 Beta 1)",       "2026-12-21", "VER-27000",       true},
        {"27100",       "27100 (2.00 Beta 2)",       "2026-12-21", "VER-27100",       true},
        {"27200",       "27200 (2.00 Beta 3)",       "2026-12-21", "VER-27200",       true},
        {"27300",       "27300 (2.00 Beta 4)",       "2026-12-22", "VER-27300",       true},
        {"27400",       "27400 (2.00 Beta 5)",       "2026-12-25", "VER-27400",       true},
        {"27500",       "27500 (2.00 Beta 6)",       "2026-12-30", "VER-27500",       true},
        {"27600",       "27600 (2.00 Beta 7)",       "2027-01-31", "VER-27600",       true},
        {"27600.1",     "27600.1 (Beta 7 JS Fix)",   "2027-01-31", "VER-27600.1",     true},
        {"27600.2",     "27600.2 (.2 Simpl Settings)","2027-01-31", "VER-27600.2",    true},
        {"27700",       "27700 (2.00 Beta 8)",       "2027-02-28", "VER-27700",       true},
        {"27800",       "27800 (2.00 Beta 9)",       "2027-03-31", "VER-27800",       true},
        {"27900",       "27900 (2.00 Final Beta)",   "2027-04-30", "VER-27900",       true},
        {"28000",       "28000 (2.00 Plasma RTM)",   "2027-06-30", "VER-28000",       true},
        {"28000.1",     "28000.1 (2.00.1 Update)",   "2027-01-15", "VER-28000.1",     true}
    };
    sc->ver_raw_cnt = 40;
    for (int i = 0; i < 40; i++) {
        UpdVerOpt *o = &sc->ver_raw[i];
        memset(o, 0, sizeof(*o));
        snprintf(o->version, sizeof(o->version), "%s", defs[i].ver);
        snprintf(o->label, sizeof(o->label), "%s", defs[i].lbl);
        snprintf(o->eol_date, sizeof(o->eol_date), "%s", defs[i].eol);
        snprintf(o->max_target, sizeof(o->max_target), "28000.1");
        snprintf(o->pkg_id, sizeof(o->pkg_id), "%s", defs[i].pkg);
        snprintf(o->dl_url, sizeof(o->dl_url),
                 "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/updates/%s.json", defs[i].pkg);
        snprintf(o->kurl, sizeof(o->kurl),
                 "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/kernels/novaos_%s.elf", defs[i].ver);
        snprintf(o->kurl_x86, sizeof(o->kurl_x86),
                 "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/kernels/novaos32_%s.elf", defs[i].ver);
        if (defs[i].has_nosp) {
            snprintf(o->nurl, sizeof(o->nurl),
                     "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/packages/Chrome.NOSP");
            snprintf(o->nurl_x86, sizeof(o->nurl_x86),
                     "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/packages32/Chrome.NOSP");
        }
    }
    if (!sc->upd_max_build[0]) snprintf(sc->upd_max_build, sizeof(sc->upd_max_build), "28000.1");
    if (!sc->req_next_ver[0]) snprintf(sc->req_next_ver, sizeof(sc->req_next_ver), "28000.1");
    if (!sc->req_min_ram[0]) snprintf(sc->req_min_ram, sizeof(sc->req_min_ram), "256 MB");
    if (!sc->req_min_cpu[0]) snprintf(sc->req_min_cpu, sizeof(sc->req_min_cpu), "1.0 GHz x86 / x86_64");
    if (!sc->req_tpm[0]) snprintf(sc->req_tpm, sizeof(sc->req_tpm), "None Required");
}

static void settings_filter_ver_opts(SettingsCtx *sc) {
    if (sc->ver_raw_cnt <= 0) settings_seed_default_vers(sc);
    char prev_ver[24] = {0};
    if (sc->ver_count > 0 && sc->ver_idx >= 0 && sc->ver_idx < sc->ver_count) {
        snprintf(prev_ver, sizeof(prev_ver), "%s", sc->ver_opts[sc->ver_idx].version);
    }
    sc->ver_count = 0;
    for (int i = 0; i < sc->ver_raw_cnt && sc->ver_count < 48; i++) {
        UpdVerOpt *src = &sc->ver_raw[i];
        int dleft = state_days_to_eol(src->version, src->eol_date[0] ? src->eol_date : NULL, NULL, 0);
        if (dleft > 0) {
            sc->ver_opts[sc->ver_count++] = *src;
        }
    }
    if (sc->ver_count <= 0) { sc->ver_idx = 0; return; }
    int new_idx = sc->ver_count - 1;
    if (prev_ver[0]) {
        for (int i = 0; i < sc->ver_count; i++) {
            if (strcmp(sc->ver_opts[i].version, prev_ver) == 0) { new_idx = i; break; }
        }
    }
    sc->ver_idx = new_idx;
}

static void settings_stage_ver_opt(SettingsCtx *sc, int idx) {
    if (idx < 0 || idx >= sc->ver_count) return;
    const UpdVerOpt *o = &sc->ver_opts[idx];
    snprintf(sc->upd_pkg_name, sizeof(sc->upd_pkg_name), "%s", o->pkg_id[0] ? o->pkg_id : o->version);
    snprintf(sc->upd_sec_title, sizeof(sc->upd_sec_title), "Install %s (EOL %s, Max %s)",
             o->label[0] ? o->label : o->version, o->eol_date, o->max_target[0] ? o->max_target : "27700");
    snprintf(sc->upd_pkg_url, sizeof(sc->upd_pkg_url), "%s", o->dl_url);
#ifdef __i386__
    snprintf(sc->upd_nosp_url, sizeof(sc->upd_nosp_url), "%s", o->nurl_x86[0] ? o->nurl_x86 : o->nurl);
    snprintf(sc->upd_kernel_url, sizeof(sc->upd_kernel_url), "%s", o->kurl_x86[0] ? o->kurl_x86 : o->kurl);
#else
    snprintf(sc->upd_nosp_url, sizeof(sc->upd_nosp_url), "%s", o->nurl);
    snprintf(sc->upd_kernel_url, sizeof(sc->upd_kernel_url), "%s", o->kurl);
#endif
    if (sc->upd_nosp_url[0]) snprintf(sc->upd_nosp_name, sizeof(sc->upd_nosp_name), "Chrome.NOSP");
    else sc->upd_nosp_name[0] = '\0';
    snprintf(sc->upd_sec_month, sizeof(sc->upd_sec_month), "2026-12-P3");
    snprintf(sc->upd_target_build, sizeof(sc->upd_target_build), "%s", o->version);
    sc->upd_available = true;
    sc->upd_reboot_req = false;
    snprintf(sc->upd_msg, sizeof(sc->upd_msg), "Selected %s to install on %s (click Download & Install)",
             o->version, g_state.build);
}

static const int TIME_TZ_PRESETS[10] = {-480, -420, -360, -300, 0, 60, 120, 330, 480, 540};
static const struct { const char *lbl; int delta_min; } TIME_ADJ_BTNS[6] = {
    {"-1 Day", -1440}, {"-1 Hr", -60}, {"-1 Min", -1},
    {"+1 Min", 1}, {"+1 Hr", 60}, {"+1 Day", 1440}
};

static const char *BETA_TARGET_BUILDS[10] = { "", "27900", "27800", "27700", "27600", "27500", "27400", "27300", "27200", "27100" };
static const char *BETA_TARGET_LABELS[10] = {
    "Beta Target: Auto (Latest)",
    "Target: Final Beta (27900)",
    "Target: Beta 9 (27800)",
    "Target: Beta 8 (27700)",
    "Target: Beta 7 (27600)",
    "Target: Beta 6 (27500)",
    "Target: Beta 5 (27400)",
    "Target: Beta 4 (27300)",
    "Target: Beta 3 (27200)",
    "Target: Beta 2 (27100)"
};
static const uint32_t ACCENT_SWATCHES[7] = {
    0xFF0078D4U, 0xFF38BDF8U, 0xFF06B6D4U, 0xFF10B981U, 0xFFF97316U, 0xFF8B5CF6U, 0xFFE11D48U
};
static const char *WALL_NAMES[10] = {
    "0: Scenic", "1: Aurora", "2: Nebula", "3: Frutiger", "4: Sunset",
    "5: Emerald", "6: Nova Logo", "7: Nova N", "8: Red Nova", "9: Red N"
};
static const char *PRESET_SHORT[7] = {
    "  Sky Blue", "  Midnight", "  Frutiger", "  Emerald", "  Sunset", "  Violet", "  Obsidian"
};

static void settings_render(NovaWin *w, int bx, int by, int bw, int bh) {
    SettingsCtx *sc = (SettingsCtx *)w->user_data;
    bool dark = (strcmp(g_state.theme, "dark") == 0);
    uint32_t fg = dark ? 0xFFF1F5F9U : 0xFF0F172AU;
    uint32_t sb = g_state.aero
        ? (dark ? 0x9C111D33U : 0xA8EDF4FCU)
        : (dark ? 0xFF111D33U : 0xFFF3F4F6U);
    int mx = 0, my = 0, mb = 0; input_get_mouse(&mx, &my, &mb);

    gfx_fill_rect_alpha(bx, by, 180, bh, sb);
    gfx_fill_rect(bx + 179, by, 1, bh, dark ? 0xFF334155U : 0xFFCBD5E1U);
    static const char *tkeys[8] = {"tab_about", "tab_screen", "tab_pers", "tab_time", "tab_act", "tab_upd", "tab_adv", "tab_sec"};
    settings_filter_ver_opts(sc);
    if (is_minimal_dot1()) {
        static const int min_ids[3] = {0, 5, 6};
        for (int s = 0; s < 3; s++) {
            int ty = by + 14 + s * 40, tid = min_ids[s];
            if (sc->tab == tid) gfx_fill_round_rect(bx + 10, ty, 160, 34, 8, 0x330078D4U);
            gfx_draw_text(FONT_14_REG, bx + 20, ty + 8, sc->tab == tid ? 0xFF0078D4U : fg, state_tr(&g_state, tkeys[tid]));
        }
    } else {
        for (int i = 0; i < 8; i++) {
            int ty = by + 14 + i * 40;
            if (sc->tab == i) gfx_fill_round_rect(bx + 10, ty, 160, 34, 8, 0x330078D4U);
            gfx_draw_text(FONT_14_REG, bx + 20, ty + 8, sc->tab == i ? 0xFF0078D4U : fg, state_tr(&g_state, tkeys[i]));
        }
    }

    int px = bx + 200, py = by + 20, pw = bw - 220;
    if (sc->tab == 0) {
        gfx_draw_text(FONT_22_BLD, px, py, fg, g_state.version_label);
        char cpu[64]; cpuid_brand(cpu, sizeof(cpu));
        uint64_t tot = 0, fr = 0; vfs_stat(&tot, &fr, NULL, 0);
        char lines[8][96];
#ifdef __i386__
        snprintf(lines[0], 96, "Architecture: 100%% Bare-Metal x86 (32-bit) Kernel (Zero Linux)");
#else
        snprintf(lines[0], 96, "Architecture: 100%% Bare-Metal x86_64 Kernel (Zero Linux)");
#endif
        snprintf(lines[1], 96, "Processor: %s", cpu);
        snprintf(lines[2], 96, "Memory: %llu MB RAM (Heap free: %llu MB)",
                 (unsigned long long)(g_kboot_info.ram_bytes >> 20), (unsigned long long)(heap_free_bytes() >> 20));
        snprintf(lines[3], 96, "Filesystem: Genuine FAT32 LFN (%llu MB / %llu MB free)",
                 (unsigned long long)(tot >> 20), (unsigned long long)(fr >> 20));
        snprintf(lines[4], 96, "Display: %dx%d • Edition: %s %s", gfx_w(), gfx_h(),
                 is_103_ui() ? "NovaOS 1.03" : "Nova OS 2", g_state.edition);
        snprintf(lines[5], 96, "Boot Spinner: %s • Keyboard: %s / %s",
                 g_state.boot_spinner, g_state.keyboard_layout,
                 g_state.keyboard_layout_2[0] ? g_state.keyboard_layout_2 : "None");
        snprintf(lines[6], 96, "Security Update: %s (KB202612) • Beta: %s (%s)",
                 g_state.security_patch[0] ? g_state.security_patch : "2026-12",
                 g_state.beta_enrolled ? "Applied" : "Not enrolled", g_state.update_channel);
        char eol_dt[16] = {0};
        int dleft = state_days_to_eol(g_state.build, NULL, eol_dt, sizeof(eol_dt));
        snprintf(lines[7], 96, "Regular EOL: %s (%d days left) • %s",
                 eol_dt, dleft, wifi_active_driver_name());
        for (int i = 0; i < 8; i++) gfx_draw_text(FONT_14_REG, px, py + 42 + i * 28, fg, lines[i]);
    } else if (sc->tab == 1) {
        gfx_draw_text(FONT_22_BLD, px, py, fg, "Screen & Graphics Adapter");
        char info[128];
        snprintf(info, sizeof(info), "%s  •  Current: %dx%d", sc->gpu_name, gfx_w(), gfx_h());
        gfx_draw_text(FONT_14_REG, px, py + 38, 0xFF64748BU, info);
        ui_draw_button(px, py + 72, 240, 34, "Auto-Fit Largest Fit", true, dark, mx, my);
        for (int i = 0; i < sc->mode_cnt && i < 6; i++) {
            int col = i % 2, row = i / 2;
            bool cur = (sc->modes[i].w == gfx_w() && sc->modes[i].h == gfx_h());
            ui_draw_button(px + col * 210, py + 122 + row * 44, 195, 36, sc->modes[i].label, cur, dark, mx, my);
        }
    } else if (sc->tab == 2) {
        gfx_draw_text(FONT_22_BLD, px, py, fg, "Personalization, Themes & Nova Aero");
        ui_draw_button(px, py + 36, 155, 30, dark ? "Switch to Light" : "Switch to Dark", false, dark, mx, my);
        const char *gl = (g_state.aero_mode == 2) ? "Glass: Aero Blur (Live)"
                       : (g_state.aero_mode == 1 ? "Glass: Aero Classic" : "Glass: Flat Off");
        ui_draw_button(px + 165, py + 36, 225, 30, gl, g_state.aero_mode > 0, dark, mx, my);
        ui_draw_button(px + 400, py + 36, 125, 30, "Lock Screen", true, dark, mx, my);

        gfx_draw_text(FONT_12_REG, px, py + 76, 0xFF64748BU, "Theme Presets:");
        for (int i = 0; i < 7; i++) {
            int col = i % 4, row = i / 4;
            int bx0 = px + col * 132, by0 = py + 96 + row * 34;
            bool cur = (g_state.theme_preset == i);
            ui_draw_button(bx0, by0, 124, 28, PRESET_SHORT[i], cur, dark, mx, my);
            gfx_fill_round_rect(bx0 + 6, by0 + 8, 8, 12, 3, state_preset_accent(i));
        }
        ui_draw_button(px + 396, py + 130, 128, 28, g_state.lock_on_boot ? "Boot Lock: ON" : "Boot Lock: OFF",
                       g_state.lock_on_boot, dark, mx, my);

        gfx_draw_text(FONT_12_REG, px, py + 170, 0xFF64748BU, "Accent Color:");
        for (int k = 0; k < 7; k++) {
            int sx = px + 106 + k * 36, sy = py + 164;
            gfx_fill_round_rect(sx, sy, 28, 26, 6, ACCENT_SWATCHES[k]);
            if (g_state.accent_color == ACCENT_SWATCHES[k]) {
                gfx_stroke_round_rect(sx - 2, sy - 2, 32, 30, 7, fg);
            }
        }

        gfx_draw_text(FONT_12_REG, px, py + 202, 0xFF64748BU, "Wallpaper & Nova Logo Backdrop:");
        for (int k = 0; k < 10; k++) {
            int col = k % 5, row = k / 5;
            ui_draw_button(px + col * 108, py + 222 + row * 36, 102, 30, WALL_NAMES[k],
                           g_state.wallpaper_id == k, dark, mx, my);
        }

        if (is_103_ui()) {
            gfx_draw_text(FONT_12_REG, px, py + 306, 0xFF64748BU, "Boot Spinner: Classic 1.03 Dotted Ring (oldbootspin.fnt)");
        } else {
            ui_draw_button(px, py + 302, 250, 30,
                           strstr(g_state.boot_spinner, "old") ? "Boot Spinner: Old (Classic)" : "Boot Spinner: New Segoe",
                           false, dark, mx, my);
        }
        ui_draw_button(px + 260, py + 302, 130, 30,
                       g_state.show_desktop_icons ? "Icons: Shown" : "Icons: Hidden",
                       g_state.show_desktop_icons, dark, mx, my);
        ui_draw_button(px + 398, py + 302, 130, 30,
                       g_state.notif_sounds ? "Sounds: ON" : "Sounds: OFF",
                       g_state.notif_sounds, dark, mx, my);
        {
            char al[32];
            if (g_state.auto_lock_min == 0) snprintf(al, sizeof(al), "Auto-Lock: Never");
            else snprintf(al, sizeof(al), "Auto-Lock: %dm", (int)g_state.auto_lock_min);
            ui_draw_button(px, py + 338, 165, 28, al, g_state.auto_lock_min > 0, dark, mx, my);
        }
        ui_draw_button(px + 175, py + 338, 130, 28, "Reset Theme", false, dark, mx, my);
        gfx_draw_text(FONT_12_REG, px + 315, py + 345, 0xFF64748BU,
                      "Aero Blur = live frosted glass");
    } else if (sc->tab == 3) {
        gfx_draw_text(FONT_22_BLD, px, py, fg, "Time & Date Settings");
        NovaRtcTime lt, hw;
        state_local_time(&g_state, &lt);
        rtc_read(&hw);
        char t_big[32], tz_s[32], sub[128], hw_s[96];
        state_format_time(&g_state, &lt, false, t_big, sizeof(t_big));
        state_tz_label(g_state.tz_offset_min, tz_s, sizeof(tz_s));
        snprintf(sub, sizeof(sub), "%04d-%02d-%02d  •  %s", lt.year, lt.month, lt.day, tz_s);
        snprintf(hw_s, sizeof(hw_s), "CMOS Hardware RTC: %04d-%02d-%02d %02d:%02d:%02d  •  Manual Adj: %s%d min",
                 hw.year, hw.month, hw.day, hw.hour, hw.minute, hw.second,
                 g_state.time_manual_min >= 0 ? "+" : "", g_state.time_manual_min);

        uint32_t card_bg = g_state.aero ? (dark ? 0xA81E293BU : 0xB8EFF6FFU) : (dark ? 0xFF1E293BU : 0xFFEFF4FAU);
        gfx_fill_round_rect(px, py + 38, pw, 88, 10, card_bg);
        gfx_stroke_round_rect(px, py + 38, pw, 88, 10, dark ? 0xFF334155U : 0xFFCBD5E1U);
        gfx_draw_text(FONT_22_BLD, px + 16, py + 48, 0xFF0078D4U, t_big);
        gfx_draw_text(FONT_14_REG, px + 16, py + 80, fg, sub);
        gfx_draw_text(FONT_12_REG, px + 16, py + 102, 0xFF64748BU, hw_s);

        ui_draw_button(px, py + 140, 195, 34, g_state.time_24h ? "Clock: 24-Hour" : "Clock: 12-Hour AM/PM", g_state.time_24h, dark, mx, my);
        ui_draw_button(px + 205, py + 140, 155, 34, g_state.time_show_sec ? "Seconds: ON" : "Seconds: OFF", g_state.time_show_sec, dark, mx, my);
        ui_draw_button(px + 370, py + 140, 160, 34, g_state.time_show_date ? "Taskbar Date: ON" : "Taskbar Date: OFF", g_state.time_show_date, dark, mx, my);

        gfx_draw_text(FONT_14_REG, px, py + 188, fg, "Time Zone:");
        ui_draw_button(px, py + 210, 260, 34, tz_s, false, dark, mx, my);
        ui_draw_button(px + 270, py + 210, 125, 34, "-30m TZ", false, dark, mx, my);
        ui_draw_button(px + 405, py + 210, 125, 34, "+30m TZ", false, dark, mx, my);

        gfx_draw_text(FONT_14_REG, px, py + 258, fg, "Adjust Time & Date:");
        for (int k = 0; k < 6; k++) {
            ui_draw_button(px + k * 88, py + 280, 82, 34, TIME_ADJ_BTNS[k].lbl, false, dark, mx, my);
        }
        ui_draw_button(px, py + 330, 230, 34, "Reset to Hardware RTC", true, dark, mx, my);
        ui_draw_button(px + 242, py + 330, 210, 34, "Open Clock (.NOSP)", false, dark, mx, my);
    } else if (sc->tab == 4) {
        gfx_draw_text(FONT_22_BLD, px, py, fg, "Activation");
        gfx_draw_text(FONT_14_REG, px, py + 40, fg, g_state.activated ? "Status: Activated" : "Status: Not Activated (Quick Install)");
        ui_draw_input(&sc->key_in, px, py + 78, pw - 130, 36, dark);
        ui_draw_button(px + pw - 120, py + 78, 110, 36, "Activate", true, dark, mx, my);
        if (sc->msg[0]) gfx_draw_text(FONT_14_REG, px, py + 130, 0xFF0078D4U, sc->msg);
    } else if (sc->tab == 5) {
        settings_filter_ver_opts(sc);
        gfx_draw_text(FONT_22_BLD, px, py, fg, "Nova OS Update");
        ui_draw_button(px + pw - 216, py - 2, 216, 30, "Check PC Requirements", false, dark, mx, my);

        ui_draw_button(px, py + 40, 200, 36, state_tr(&g_state, "check_upd"), true, dark, mx, my);
        char chk_line[96], build_line[128];
        snprintf(chk_line, sizeof(chk_line), "Last checked: %s",
                 g_state.last_upd_check[0] ? g_state.last_upd_check : "Never (click Check for Updates)");
        snprintf(build_line, sizeof(build_line), "Installed: %s (%s)  |  Server Max: %s",
                 g_state.build, g_state.security_patch[0] ? g_state.security_patch : "2026-12",
                 sc->upd_max_build[0] ? sc->upd_max_build : "27700");
        gfx_clip_push(px + 210, py + 38, pw - 210, 42);
        gfx_draw_text(FONT_12_REG, px + 210, py + 41, fg, chk_line);
        gfx_draw_text(FONT_12_REG, px + 210, py + 60, 0xFF64748BU, build_line);
        gfx_clip_pop();

        ui_draw_button(px, py + 88, 266, 32,
                       g_state.auto_check_updates ? "Auto-check on Startup: ON" : "Auto-check on Startup: OFF",
                       g_state.auto_check_updates, dark, mx, my);
        ui_draw_button(px + 276, py + 88, pw - 276, 32,
                       g_state.stay_current_os ? "Keep Same OS (.1/.2): ON" : "Keep Same OS (.1/.2): OFF",
                       g_state.stay_current_os, dark, mx, my);

        uint32_t card_bg = g_state.aero ? (dark ? 0xA81E293BU : 0xB8EFF6FFU) : (dark ? 0xFF1E293BU : 0xFFEFF4FAU);
        gfx_fill_round_rect(px, py + 130, pw, 78, 10, card_bg);
        gfx_stroke_round_rect(px, py + 130, pw, 78, 10, dark ? 0xFF334155U : 0xFFCBD5E1U);
        gfx_clip_push(px + 12, py + 136, pw - 24, 68);
        gfx_draw_text(FONT_14_BLD, px + 14, py + 138, sc->upd_available ? 0xFF0078D4U : fg,
                      sc->upd_msg[0] ? sc->upd_msg : "Press Check for Updates to scan the Nova OS update server.");
        gfx_draw_text(FONT_12_REG, px + 14, py + 162, 0xFF64748BU,
                      sc->upd_sec_title[0] ? sc->upd_sec_title :
                      (g_state.stay_current_os ? "Track: Keep Same OS (.1/.2) is turned ON (saves automatically across reboots)." : "Track: Latest OS Updates / Beta"));
        if (sc->dl_active || sc->dl_pct > 0) {
            int pct = sc->dl_pct; if (pct < 0) pct = 0; if (pct > 100) pct = 100;
            gfx_fill_round_rect(px + 14, py + 186, pw - 28, 12, 6, dark ? 0xFF334155U : 0xFFCBD5E1U);
            int fw = ((pw - 28) * pct) / 100;
            if (fw > 4) gfx_fill_round_rect(px + 14, py + 186, fw, 12, 6, 0xFF0078D4U);
        } else {
            gfx_draw_text(FONT_12_REG, px + 14, py + 184, 0xFF64748BU, "Looking to revert to older versions? See Settings -> Advanced.");
        }
        gfx_clip_pop();

        if (sc->upd_reboot_req) {
            ui_draw_button(px, py + 218, 270, 36, "Restart Now to Apply Update", true, dark, mx, my);
        } else if (sc->upd_available && sc->upd_pkg_url[0]) {
            ui_draw_button(px, py + 218, 270, 36, "Download & Install Update", true, dark, mx, my);
        }
        if (state_build_allows_custom_server(g_state.build)) {
            char srv_chk[128] = {0};
            bool has_srv = state_has_custom_server(srv_chk, sizeof(srv_chk));
            ui_draw_button(px + 280, py + 218, pw - 280, 36,
                           has_srv ? "NovaServer: Connected" : "Connect NovaServer (10.0.2.2)",
                           has_srv, dark, mx, my);
        }

        /* Live Next-OS System Requirements summary box */
        int ry0 = py + 266;
        gfx_fill_round_rect(px, ry0, pw, 144, 10, card_bg);
        gfx_stroke_round_rect(px, ry0, pw, 144, 10, dark ? 0xFF334155U : 0xFFCBD5E1U);
        char req_hdr[96], req_l1[128], req_l2[128], cpu_now[64];
        cpuid_brand(cpu_now, sizeof(cpu_now));
        uint64_t ram_mb = g_kboot_info.ram_bytes >> 20;
        snprintf(req_hdr, sizeof(req_hdr), "System Requirements for Next Update (%s)",
                 sc->req_next_ver[0] ? sc->req_next_ver : "27700");
        int min_ram_val = atoi(sc->req_min_ram[0] ? sc->req_min_ram : "256");
        bool ram_ok = (ram_mb >= (uint64_t)(min_ram_val > 0 ? min_ram_val : 256));
        snprintf(req_l1, sizeof(req_l1), "Min RAM: %s (This PC: %llu MB)  |  TPM: %s",
                 sc->req_min_ram[0] ? sc->req_min_ram : "256 MB", (unsigned long long)ram_mb,
                 sc->req_tpm[0] ? sc->req_tpm : "None Required");
        snprintf(req_l2, sizeof(req_l2), "Min CPU: %s  |  PC CPU: %s",
                 sc->req_min_cpu[0] ? sc->req_min_cpu : "1.0 GHz x86/x64", cpu_now);
        gfx_draw_text(FONT_14_BLD, px + 14, ry0 + 12, fg, req_hdr);
        gfx_draw_text(FONT_12_REG, px + pw - 96, ry0 + 14, ram_ok ? 0xFF16A34AU : 0xFFDC2626U,
                      ram_ok ? "[PC PASSES]" : "[LOW RAM]");
        gfx_clip_push(px + 14, ry0 + 38, pw - 28, 48);
        gfx_draw_text(FONT_12_REG, px + 14, ry0 + 40, fg, req_l1);
        gfx_draw_text(FONT_12_REG, px + 14, ry0 + 62, 0xFF64748BU, req_l2);
        gfx_clip_pop();
        ui_draw_button(px + 14, ry0 + 98, 290, 32, "Open novaos://system-requirements", false, dark, mx, my);
    } else if (sc->tab == 6) {
        settings_filter_ver_opts(sc);
        gfx_draw_text(FONT_22_BLD, px, py, fg, "Advanced Settings & Revert");
        uint32_t card_bg = g_state.aero ? (dark ? 0xA81E293BU : 0xB8EFF6FFU) : (dark ? 0xFF1E293BU : 0xFFEFF4FAU);

        if (sc->adv_mode == 0) {
            gfx_draw_text(FONT_14_BLD, px, py + 38, fg, "Update Channel, Beta Program & Offline Patch");
            ui_draw_button(px, py + 64, 152, 32, strcmp(g_state.update_channel, "MR") == 0 ? "Channel: MR" : "Channel: SR/LTS", false, dark, mx, my);
            ui_draw_button(px + 160, py + 64, 178, 32,
                           g_state.beta_opt_out ? "Rejoin Beta Testing" : "Cancel Beta Testing",
                           g_state.beta_opt_out, dark, mx, my);
            ui_draw_button(px + 346, py + 64, pw - 346, 32, BETA_TARGET_LABELS[sc->upd_beta_idx % 10], false, dark, mx, my);

            ui_draw_button(px, py + 106, 200, 32, "Apply DVD/USB Patch", false, dark, mx, my);
            ui_draw_button(px + 210, py + 106, 230, 32, "View PC Requirements (Chrome)", false, dark, mx, my);

            gfx_fill_round_rect(px, py + 154, pw, 160, 10, card_bg);
            gfx_stroke_round_rect(px, py + 154, pw, 160, 10, dark ? 0xFF334155U : 0xFFCBD5E1U);
            gfx_draw_text(FONT_14_BLD, px + 16, py + 168, fg, "Revert to Older Versions");
            gfx_draw_text(FONT_12_REG, px + 16, py + 194, 0xFF64748BU,
                          "Need an earlier build? You can roll back to any still-supported version");
            gfx_draw_text(FONT_12_REG, px + 16, py + 212, 0xFF64748BU,
                          "(authentic 1.00 - 1.03 OG ISOs, .1/.2 security releases, Beta 1 - 27900, or 2.00.1).");
            ui_draw_button(px + 16, py + 248, 230, 38, "Revert to Older Versions", true, dark, mx, my);
            if (sc->upd_msg[0]) {
                gfx_clip_push(px, py + 324, pw, 48);
                gfx_draw_text(FONT_12_REG, px, py + 328, 0xFF0078D4U, sc->upd_msg);
                gfx_clip_pop();
            }
        } else if (sc->adv_mode == 1) {
            gfx_fill_round_rect(px, py + 40, pw, 210, 10, card_bg);
            gfx_stroke_round_rect(px, py + 40, pw, 210, 10, 0xFF0078D4U);
            gfx_draw_text(FONT_14_BLD, px + 16, py + 56, fg, "Are you sure you want to revert?");
            gfx_draw_text(FONT_14_REG, px + 16, py + 84, 0xFF64748BU,
                          "If yes, please tell us why (optional - leave blank and click Yes to continue):");
            ui_draw_input(&sc->revert_reason_in, px + 16, py + 116, pw - 32, 38, dark);
            gfx_draw_text(FONT_12_REG, px + 16, py + 162, 0xFF64748BU,
                          "Typed reasons are reported to this PC's feedback server so issues can be fixed.");
            ui_draw_button(px + 16, py + 192, 130, 38, "Yes", true, dark, mx, my);
            ui_draw_button(px + 158, py + 192, 140, 38, "No (Back)", false, dark, mx, my);
        } else {
            gfx_draw_text(FONT_14_BLD, px, py + 38, fg, "Select Older Supported Version to Install:");
            ui_draw_button(px + pw - 96, py + 34, 96, 28, "Back", false, dark, mx, my);
            if (sc->revert_fb_status[0]) {
                gfx_clip_push(px, py + 66, pw, 20);
                gfx_draw_text(FONT_12_REG, px, py + 68, 0xFF16A34AU, sc->revert_fb_status);
                gfx_clip_pop();
            }
            int rows_per_page = 6;
            int list_y = py + 90;
            for (int r = 0; r < rows_per_page; r++) {
                int idx = sc->ver_page + r;
                if (idx >= sc->ver_count) break;
                const UpdVerOpt *vo = &sc->ver_opts[idx];
                int ry = list_y + r * 36;
                bool sel = (idx == sc->ver_idx);
                gfx_fill_round_rect(px, ry, pw, 32, 6, sel ? 0x330078D4U : (dark ? 0xFF1E293BU : 0xFFF1F5F9U));
                if (sel) gfx_stroke_round_rect(px, ry, pw, 32, 6, 0xFF0078D4U);
                int vd = state_days_to_eol(vo->version, vo->eol_date, NULL, 0);
                char rtxt[112];
                snprintf(rtxt, sizeof(rtxt), "%s  [%dd left, EOL %s]",
                         vo->label[0] ? vo->label : vo->version, vd, vo->eol_date);
                gfx_clip_push(px + 10, ry + 4, pw - 120, 24);
                gfx_draw_text(FONT_12_REG, px + 10, ry + 9, fg, rtxt);
                gfx_clip_pop();
                ui_draw_button(px + pw - 98, ry + 3, 92, 26, sel ? "Selected" : "Choose", sel, dark, mx, my);
            }
            int bvy = py + 314;
            ui_draw_button(px, bvy, 72, 30, "< Prev", false, dark, mx, my);
            ui_draw_button(px + 78, bvy, 72, 30, "Next >", false, dark, mx, my);
            char pglbl[48];
            snprintf(pglbl, sizeof(pglbl), "Showing %d-%d of %d supported",
                     sc->ver_count ? sc->ver_page + 1 : 0,
                     (sc->ver_page + rows_per_page < sc->ver_count) ? (sc->ver_page + rows_per_page) : sc->ver_count,
                     sc->ver_count);
            gfx_draw_text(FONT_12_REG, px + 160, bvy + 8, 0xFF64748BU, pglbl);

            if (sc->upd_msg[0]) {
                gfx_clip_push(px, bvy + 34, pw, 22);
                gfx_draw_text(FONT_12_REG, px, bvy + 36, 0xFF0078D4U, sc->upd_msg);
                gfx_clip_pop();
            }
            if (sc->upd_reboot_req) {
                ui_draw_button(px, bvy + 60, 260, 34, "Restart Now to Revert", true, dark, mx, my);
            } else if (sc->upd_available && sc->upd_pkg_url[0]) {
                ui_draw_button(px, bvy + 60, 260, 34, "Download & Install Selected", true, dark, mx, my);
            }
        }
    } else if (sc->tab == 7) {
        gfx_draw_text(FONT_22_BLD, px, py, fg, "Accounts, Login Passcode & Preferences");
        uint32_t card_bg = g_state.aero ? (dark ? 0xA81E293BU : 0xB8EFF6FFU) : (dark ? 0xFF1E293BU : 0xFFEFF4FAU);
        gfx_fill_round_rect(px, py + 38, pw, 114, 10, card_bg);
        gfx_stroke_round_rect(px, py + 38, pw, 114, 10, dark ? 0xFF334155U : 0xFFCBD5E1U);
        gfx_draw_text(FONT_12_REG, px + 14, py + 48, 0xFF64748BU, "Account Username:");
        gfx_draw_text(FONT_12_REG, px + 260, py + 48, 0xFF64748BU, "Computer Name:");
        ui_draw_input(&sc->user_in, px + 14, py + 68, 232, 34, dark);
        ui_draw_input(&sc->pc_in, px + 260, py + 68, pw - 394, 34, dark);
        ui_draw_button(px + pw - 122, py + 68, 108, 34, "Save Profile", true, dark, mx, my);
        gfx_draw_text(FONT_12_REG, px + 14, py + 114, g_state.has_pin ? 0xFF16A34AU : 0xFF64748BU,
                      g_state.has_pin ? "Lock Screen Security: Protected with Passcode / PIN" : "Lock Screen Security: No Passcode Set (Quick Sign-In)");

        gfx_fill_round_rect(px, py + 164, pw, 134, 10, card_bg);
        gfx_stroke_round_rect(px, py + 164, pw, 134, 10, dark ? 0xFF334155U : 0xFFCBD5E1U);
        gfx_draw_text(FONT_14_BLD, px + 14, py + 174, fg, "Login Screen Passcode (PIN)");
        ui_draw_input(&sc->pin_in, px + 14, py + 202, pw - 294, 34, dark);
        ui_draw_button(px + pw - 270, py + 202, 72, 34, sc->pin_in.password ? "Show" : "Hide", false, dark, mx, my);
        ui_draw_button(px + pw - 190, py + 202, 92, 34, "Set PIN", true, dark, mx, my);
        ui_draw_button(px + pw - 90, py + 202, 76, 34, "Clear", false, dark, mx, my);

        ui_draw_button(px + 14, py + 250, 178, 32, g_state.lock_on_boot ? "Boot Lock: ON" : "Boot Lock: OFF", g_state.lock_on_boot, dark, mx, my);
        static const char *AL_LBL[5] = { "Auto-Lock: Never", "Auto-Lock: 1 min", "Auto-Lock: 3 min", "Auto-Lock: 5 min", "Auto-Lock: 10 min" };
        int al_i = (g_state.auto_lock_min == 1) ? 1 : (g_state.auto_lock_min == 3 ? 2 : (g_state.auto_lock_min == 5 ? 3 : (g_state.auto_lock_min == 10 ? 4 : 0)));
        ui_draw_button(px + 202, py + 250, 166, 32, AL_LBL[al_i], g_state.auto_lock_min > 0, dark, mx, my);
        ui_draw_button(px + pw - 144, py + 250, 130, 32, "Lock Screen Now", false, dark, mx, my);

        ui_draw_button(px, py + 312, 230, 34, g_state.show_desktop_icons ? "Desktop Icons: Visible" : "Desktop Icons: Hidden", g_state.show_desktop_icons, dark, mx, my);
        ui_draw_button(px + 242, py + 312, 240, 34, g_state.notif_sounds ? "Notification Sounds: ON" : "Notification Sounds: OFF", g_state.notif_sounds, dark, mx, my);
        ui_draw_button(px, py + 356, 280, 34, "Connected Mail (Gmail / Outlook)", true, dark, mx, my);
        if (sc->acct_msg[0]) gfx_draw_text(FONT_14_REG, px, py + 398, 0xFF0078D4U, sc->acct_msg);
    }
}

static void settings_check_updates(SettingsCtx *sc) {
    snprintf(sc->upd_msg, sizeof(sc->upd_msg), "Checking GitHub update server (updates.json)...");
    sc->upd_available = false;
    sc->upd_sec_title[0] = '\0';
    sc->upd_nosp_url[0] = '\0';
    sc->upd_nosp_name[0] = '\0';
    sc->upd_kernel_url[0] = '\0';
    sc->upd_sec_month[0] = '\0';
    sc->upd_target_build[0] = '\0';
    settings_filter_ver_opts(sc);

    char custom_srv[128] = {0}, custom_upd[192] = {0};
    bool has_custom = state_has_custom_server(custom_srv, sizeof(custom_srv));
    if (has_custom) snprintf(custom_upd, sizeof(custom_upd), "%s/updates.json", custom_srv);
    const char *urls[3] = {
        has_custom ? custom_upd : "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/updates.json",
        "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/updates.json",
        "http://10.0.2.2:8095/updates.json"
    };
    uint8_t *dat = NULL; size_t len = 0; int st = 0; char err[128] = {0};
    for (int u = 0; u < 3; u++) {
        if (net_http_get(urls[u], &dat, &len, &st, NULL, NULL, err, sizeof(err)) && dat) break;
        free(dat); dat = NULL;
    }
    if (!dat) {
        snprintf(sc->upd_msg, sizeof(sc->upd_msg), "Update check error: %s", err);
        return;
    }
    const char *top_end = strstr((const char *)dat, "\"updates\"");
    if (!top_end) top_end = (const char *)dat + len;
    wifi_jstr((const char *)dat, top_end, "max_installable_build", sc->upd_max_build, sizeof(sc->upd_max_build));
    if (!sc->upd_max_build[0]) snprintf(sc->upd_max_build, sizeof(sc->upd_max_build), "27700");
    wifi_jstr((const char *)dat, top_end, "next_version", sc->req_next_ver, sizeof(sc->req_next_ver));
    wifi_jstr((const char *)dat, top_end, "min_ram", sc->req_min_ram, sizeof(sc->req_min_ram));
    wifi_jstr((const char *)dat, top_end, "min_cpu", sc->req_min_cpu, sizeof(sc->req_min_cpu));
    wifi_jstr((const char *)dat, top_end, "tpm_required", sc->req_tpm, sizeof(sc->req_tpm));
    {
        NovaRtcTime rt; state_local_time(&g_state, &rt);
        snprintf(g_state.last_upd_check, sizeof(g_state.last_upd_check),
                 "%04d-%02d-%02d %02d:%02d", rt.year, rt.month, rt.day, rt.hour, rt.minute);
        state_save(&g_state);
    }

    const char *iv_arr = strstr((const char *)dat, "\"installable_versions\"");
    if (iv_arr) {
        const char *iv_end = strchr(iv_arr, ']');
        const char *vc = strchr(iv_arr, '[');
        int parsed = 0;
        while (vc && iv_end && vc < iv_end && parsed < 48) {
            const char *ob = strchr(vc, '{');
            if (!ob || ob >= iv_end) break;
            const char *cb = strchr(ob, '}');
            if (!cb || cb >= iv_end) break;
            UpdVerOpt *o = &sc->ver_raw[parsed];
            memset(o, 0, sizeof(*o));
            wifi_jstr(ob, cb, "version", o->version, sizeof(o->version));
            wifi_jstr(ob, cb, "label", o->label, sizeof(o->label));
            wifi_jstr(ob, cb, "eol_date", o->eol_date, sizeof(o->eol_date));
            wifi_jstr(ob, cb, "max_target", o->max_target, sizeof(o->max_target));
            wifi_jstr(ob, cb, "package_id", o->pkg_id, sizeof(o->pkg_id));
            wifi_jstr(ob, cb, "download_url", o->dl_url, sizeof(o->dl_url));
            wifi_jstr(ob, cb, "kernel_url", o->kurl, sizeof(o->kurl));
            wifi_jstr(ob, cb, "kernel_url_x86", o->kurl_x86, sizeof(o->kurl_x86));
            wifi_jstr(ob, cb, "nosp_url", o->nurl, sizeof(o->nurl));
            wifi_jstr(ob, cb, "nosp_url_x86", o->nurl_x86, sizeof(o->nurl_x86));
            if (o->version[0]) parsed++;
            vc = cb + 1;
        }
        if (parsed > 0) sc->ver_raw_cnt = parsed;
        settings_filter_ver_opts(sc);
    }

    const char *want_beta = NULL;
    int cur_num = atoi(g_state.build);
    int max_num = atoi(sc->upd_max_build);
    if (!g_state.beta_opt_out && !g_state.stay_current_os) {
        if (sc->upd_beta_idx > 0 && sc->upd_beta_idx < 10) {
            want_beta = BETA_TARGET_BUILDS[sc->upd_beta_idx];
        } else if (g_state.beta_enrolled || strcmp(g_state.update_channel, "SR") == 0) {
            if (!is_103_ui() && cur_num >= 27000 && max_num > cur_num) {
                want_beta = sc->upd_max_build;
            } else if (is_103_ui() || strcmp(g_state.build, "27600") == 0 ||
                strcmp(g_state.build, "27600.1") == 0 || strcmp(g_state.build, "27600.2") == 0 ||
                strcmp(g_state.build, "27500") == 0 || strcmp(g_state.build, "27700") == 0 ||
                strncmp(g_state.build, "1.0", 3) == 0) {
                want_beta = sc->upd_max_build[0] ? sc->upd_max_build : "27800";
            }
        }
    }

    const char *cur = (const char *)dat;
    const char *arr = strstr(cur, "\"updates\"");
    if (arr) cur = arr;
    const char *arr_end = arr ? strchr(arr, ']') : NULL;
    while (cur && *cur && (!arr_end || cur < arr_end)) {
        const char *ob = strchr(cur, '{');
        if (!ob || (arr_end && ob >= arr_end)) break;
        const char *cb = strchr(ob, '}');
        if (!cb || (arr_end && cb >= arr_end)) break;
        char target[32], btarget[32], nbuild[32], pkg[64], title[96], patch[24], min_dt[24], exp_dt[24];
        char url[256], nurl[256], nurl32[256], nname[64], kurl[256], kurl32[256];
        wifi_jstr(ob, cb, "target_build", target, sizeof(target));
        wifi_jstr(ob, cb, "beta_target", btarget, sizeof(btarget));
        wifi_jstr(ob, cb, "next_build", nbuild, sizeof(nbuild));
        wifi_jstr(ob, cb, "package_id", pkg, sizeof(pkg));
        wifi_jstr(ob, cb, "title", title, sizeof(title));
        wifi_jstr(ob, cb, "security_month", patch, sizeof(patch));
        wifi_jstr(ob, cb, "min_apply_date", min_dt, sizeof(min_dt));
        wifi_jstr(ob, cb, "expires_on_eol", exp_dt, sizeof(exp_dt));
        wifi_jstr(ob, cb, "download_url", url, sizeof(url));
        wifi_jstr(ob, cb, "nosp_url", nurl, sizeof(nurl));
        wifi_jstr(ob, cb, "nosp_url_x86", nurl32, sizeof(nurl32));
        wifi_jstr(ob, cb, "nosp_filename", nname, sizeof(nname));
        wifi_jstr(ob, cb, "kernel_url", kurl, sizeof(kurl));
        wifi_jstr(ob, cb, "kernel_url_x86", kurl32, sizeof(kurl32));
        if (min_dt[0] && state_days_to_eol(g_state.build, min_dt, NULL, 0) > 0) {
            cur = cb + 1;
            continue;
        }
        if (exp_dt[0] && state_days_to_eol(g_state.build, exp_dt, NULL, 0) <= 0) {
            cur = cb + 1;
            continue;
        }
        bool hit = false;
        if (want_beta && want_beta[0]) {
            hit = (strcmp(btarget, want_beta) == 0);
        } else {
            hit = ((strcmp(target, g_state.build) == 0 && !btarget[0]) ||
                   (!is_minimal_dot1() && is_103_ui() && strcmp(g_state.build, "1.03.5000.1") != 0 &&
                    strcmp(target, "1.03.5000.2") == 0 && !btarget[0]));
        }
        if (hit) {
            snprintf(sc->upd_pkg_name, sizeof(sc->upd_pkg_name), "%s", pkg);
            snprintf(sc->upd_sec_title, sizeof(sc->upd_sec_title), "%s (%s)", title, pkg);
            snprintf(sc->upd_pkg_url, sizeof(sc->upd_pkg_url), "%s", url);
#ifdef __i386__
            snprintf(sc->upd_nosp_url, sizeof(sc->upd_nosp_url), "%s", nurl32[0] ? nurl32 : nurl);
            snprintf(sc->upd_kernel_url, sizeof(sc->upd_kernel_url), "%s", kurl32[0] ? kurl32 : kurl);
#else
            snprintf(sc->upd_nosp_url, sizeof(sc->upd_nosp_url), "%s", nurl);
            snprintf(sc->upd_kernel_url, sizeof(sc->upd_kernel_url), "%s", kurl);
#endif
            snprintf(sc->upd_nosp_name, sizeof(sc->upd_nosp_name), "%s", nname[0] ? nname : "Chrome.NOSP");
            snprintf(sc->upd_sec_month, sizeof(sc->upd_sec_month), "%s", patch[0] ? patch : "2026-12-P3");
            snprintf(sc->upd_target_build, sizeof(sc->upd_target_build), "%s",
                     nbuild[0] ? nbuild : (btarget[0] ? btarget : target));
            sc->upd_available = true;
            if (!want_beta && strcmp(g_state.last_update_pkg, pkg) == 0 &&
                strcmp(g_state.security_patch, sc->upd_sec_month) == 0) {
                snprintf(sc->upd_msg, sizeof(sc->upd_msg), "Up to date: %s installed (%s).", pkg, patch);
                sc->upd_available = false;
            } else {
                snprintf(sc->upd_msg, sizeof(sc->upd_msg), "Update ready to download for %s -> %s", g_state.build, pkg);
            }
            break;
        }
        cur = cb + 1;
    }
    if (!sc->upd_msg[0] || strncmp(sc->upd_msg, "Checking", 8) == 0) {
        if (!is_103_ui() && cur_num >= 27000 && max_num > cur_num && (g_state.stay_current_os || g_state.beta_opt_out)) {
            snprintf(sc->upd_msg, sizeof(sc->upd_msg),
                     "New Build %d is out! Turn OFF 'Keep Same OS' above to upgrade.", max_num);
        } else {
            snprintf(sc->upd_msg, sizeof(sc->upd_msg), "Server reached (HTTP %d). On latest %s.", st, g_state.build);
        }
    }
    free(dat);
}

static void settings_reboot_to_apply(void) {
    serial_printf("[UPDATE] Rebooting to apply update %s...\n", g_state.last_update_pkg);
    bool v103 = is_103_ui();
    for (int f = 0; f < 45; f++) {
        gfx_draw_boot_splash(v103, f,
            "Working on Nova OS updates (Do not turn off your computer)...",
            f < 15 ? "35% complete - Finalizing Chrome.NOSP & C:\\BOOT\\NOVAOS.ELF..."
                   : (f < 30 ? "78% complete - Updating boot configuration..."
                             : "100% complete - Restarting Nova OS..."));
        gfx_present();
        sleep_ms(30);
    }
    machine_reboot();
}

static void format_size_human(uint64_t bytes, char *out, size_t sz) {
    if (bytes >= (1024ULL * 1024ULL * 1024ULL)) {
        uint64_t gb100 = (bytes * 100ULL) / (1024ULL * 1024ULL * 1024ULL);
        snprintf(out, sz, "%llu.%02llu GB", (unsigned long long)(gb100 / 100ULL), (unsigned long long)(gb100 % 100ULL));
    } else if (bytes >= (1024ULL * 1024ULL)) {
        uint64_t mb10 = (bytes * 10ULL) / (1024ULL * 1024ULL);
        snprintf(out, sz, "%llu.%llu MB", (unsigned long long)(mb10 / 10ULL), (unsigned long long)(mb10 % 10ULL));
    } else if (bytes >= 1024ULL) {
        snprintf(out, sz, "%llu KB", (unsigned long long)(bytes / 1024ULL));
    } else {
        snprintf(out, sz, "%llu B", (unsigned long long)bytes);
    }
}

static void upd_dl_progress_cb(size_t got, size_t total, void *ud) {
    SettingsCtx *sc = (SettingsCtx *)ud;
    if (!sc) return;
    sc->dl_active = true;
    sc->dl_got = (uint64_t)got;
    sc->dl_total = (uint64_t)total;
    sc->dl_pct = (total > 0) ? (int)(((uint64_t)got * 100ULL) / (uint64_t)total) : 25;
    char sg[24], st[24];
    format_size_human(sc->dl_got, sg, sizeof(sg));
    if (total > 0) {
        format_size_human(sc->dl_total, st, sizeof(st));
        snprintf(sc->upd_msg, sizeof(sc->upd_msg), "Downloading %s: %s / %s (%d%%)", sc->upd_pkg_name, sg, st, sc->dl_pct);
    } else {
        snprintf(sc->upd_msg, sizeof(sc->upd_msg), "Downloading %s: %s...", sc->upd_pkg_name, sg);
    }
}

static bool upd_http_get_fallback(const char *url, uint8_t **out, size_t *out_len, int *out_st,
                                  NetProgressFn prog, void *ud, char *err, size_t esz) {
    char rurl[320];
    rurl[0] = '\0';
    const char *m = strstr(url, "nosp-repo/");
    if (!m) m = strstr(url, "nosp-repo-27500/");
    if (m) {
        const char *rel = strchr(m, '/');
        if (rel && rel[1]) snprintf(rurl, sizeof(rurl), "http://10.0.2.2:8095/%s", rel + 1);
    }
    for (int attempt = 0; attempt < 5; attempt++) {
        if (*out) { free(*out); *out = NULL; }
        if (net_http_get(url, out, out_len, out_st, prog, ud, err, esz) && *out) return true;
        if (rurl[0]) {
            if (*out) { free(*out); *out = NULL; }
            if (net_http_get(rurl, out, out_len, out_st, prog, ud, err, esz) && *out) return true;
        }
        sleep_ms(300);
    }
    return false;
}

static void settings_download_and_install(SettingsCtx *sc) {
    if (!sc->upd_available || !sc->upd_pkg_url[0]) return;
    sc->dl_active = true; sc->dl_got = 0; sc->dl_total = 0; sc->dl_pct = 5;
    snprintf(sc->upd_msg, sizeof(sc->upd_msg), "Downloading %s from Update Server...", sc->upd_pkg_name);
    uint8_t *dat = NULL; size_t len = 0; int st = 0; char err[128] = {0};
    if (!upd_http_get_fallback(sc->upd_pkg_url, &dat, &len, &st, upd_dl_progress_cb, sc, err, sizeof(err)) || !dat) {
        if (!sc->upd_kernel_url[0]) {
            sc->dl_active = false;
            snprintf(sc->upd_msg, sizeof(sc->upd_msg), "Update download failed: %s", err);
            return;
        }
    }
    vfs_mkdir_p("C:\\SYSTEM"); vfs_mkdir_p("C:\\Packages"); vfs_mkdir_p("C:\\Apps"); vfs_mkdir_p("C:\\BOOT");
    char nurl[256] = {0}, nurl32[256] = {0}, nname[64] = {0}, kurl[256] = {0}, kurl32[256] = {0};
    if (dat) {
        char upath[128]; snprintf(upath, sizeof(upath), "C:\\SYSTEM\\%s.json", sc->upd_pkg_name);
        vfs_write_file(upath, dat, len);
        wifi_jstr((const char *)dat, (const char *)dat + len, "nosp_url", nurl, sizeof(nurl));
        wifi_jstr((const char *)dat, (const char *)dat + len, "nosp_url_x86", nurl32, sizeof(nurl32));
        wifi_jstr((const char *)dat, (const char *)dat + len, "nosp_filename", nname, sizeof(nname));
        wifi_jstr((const char *)dat, (const char *)dat + len, "kernel_url", kurl, sizeof(kurl));
        wifi_jstr((const char *)dat, (const char *)dat + len, "kernel_url_x86", kurl32, sizeof(kurl32));
#ifdef __i386__
        if (nurl32[0]) snprintf(nurl, sizeof(nurl), "%s", nurl32);
        if (kurl32[0]) snprintf(kurl, sizeof(kurl), "%s", kurl32);
#endif
        free(dat);
    }
    if (!nurl[0] && sc->upd_nosp_url[0]) snprintf(nurl, sizeof(nurl), "%s", sc->upd_nosp_url);
    if (!nname[0] && sc->upd_nosp_name[0]) snprintf(nname, sizeof(nname), "%s", sc->upd_nosp_name);
    if (!kurl[0] && sc->upd_kernel_url[0]) snprintf(kurl, sizeof(kurl), "%s", sc->upd_kernel_url);

    bool nosp_ok = false, kern_ok = false;
    size_t total_dl = len;
    if (nurl[0]) {
        uint8_t *npkg = NULL; size_t nlen = 0; int nst = 0;
        if (upd_http_get_fallback(nurl, &npkg, &nlen, &nst, upd_dl_progress_cb, sc, err, sizeof(err)) && npkg) {
            char ppath[128]; snprintf(ppath, sizeof(ppath), "C:\\Packages\\%s", nname[0] ? nname : "Chrome.NOSP");
            vfs_write_file(ppath, npkg, nlen);
            char aid[32] = {0};
            if (nosp_unpack_to_apps(npkg, nlen, aid, sizeof(aid), err, sizeof(err))) {
                state_add_app(&g_state, aid);
                nosp_ok = true;
                total_dl += nlen;
            }
            free(npkg);
        }
    }
    if (kurl[0]) {
        uint8_t *kdat = NULL; size_t klen = 0; int kst = 0;
        if (upd_http_get_fallback(kurl, &kdat, &klen, &kst, upd_dl_progress_cb, sc, err, sizeof(err)) && kdat) {
            if (klen > 50000 && kdat[0] == 0x7F && kdat[1] == 'E' && kdat[2] == 'L' && kdat[3] == 'F') {
                vfs_write_file("C:\\BOOT\\NOVAOS.ELF.NEW", kdat, klen);
                kern_ok = vfs_write_file("C:\\BOOT\\NOVAOS.ELF", kdat, klen);
                if (kern_ok) total_dl += klen;
            }
            free(kdat);
        }
    }
    if (!nosp_ok && !kern_ok && (nurl[0] || kurl[0])) {
        sc->dl_active = false;
        snprintf(sc->upd_msg, sizeof(sc->upd_msg), "Payload download failed (%s) - retry!", err);
        return;
    }

    snprintf(g_state.last_update_pkg, sizeof(g_state.last_update_pkg), "%s", sc->upd_pkg_name);
    snprintf(g_state.security_patch, sizeof(g_state.security_patch), "%s",
             sc->upd_sec_month[0] ? sc->upd_sec_month : "2026-12-P5");
    if (strstr(kurl, "novaos-27") || strstr(kurl, "novaos_27") || strstr(kurl, "novaos32_27")) {
        snprintf(g_state.boot_spinner, sizeof(g_state.boot_spinner), "newbootspin.fnt");
    } else if (strncmp(sc->upd_target_build, "1.0", 3) == 0) {
        snprintf(g_state.boot_spinner, sizeof(g_state.boot_spinner), "oldbootspin.fnt");
    }
    if (sc->upd_target_build[0]) {
        snprintf(g_state.build, sizeof(g_state.build), "%s", sc->upd_target_build);
    }
    state_save(&g_state);
    sc->upd_available = false;
    sc->upd_reboot_req = true;
    sc->dl_active = false;
    sc->dl_pct = 100;
    char sz_str[24];
    format_size_human((uint64_t)total_dl, sz_str, sizeof(sz_str));
    serial_printf("[UPDATE] Downloaded %s (nosp=%d kernel=%d total=%s) - REBOOT REQUIRED\n",
                  sc->upd_pkg_name, nosp_ok ? 1 : 0, kern_ok ? 1 : 0, sz_str);
    snprintf(sc->upd_msg, sizeof(sc->upd_msg),
             "Downloaded %s (%s). Reboot required to finish!",
             sc->upd_pkg_name, sz_str);
    ui_show_toast("Reboot Required to Update", sc->upd_msg, 6000);
}

static void settings_apply_media_patch(SettingsCtx *sc) {
    const char *cands[4] = { "\\patches\\Chrome.NOSP", "\\patches\\KB202612-P2.NOSP", "\\Chrome.NOSP", "Chrome.NOSP" };
    NovaMediaKind mks[2] = { MEDIA_DVD, MEDIA_USB };
    uint8_t *npkg = NULL; size_t nlen = 0; char from_lbl[16] = "DVD";
    for (int m = 0; m < 2 && !npkg; m++) {
        for (int c = 0; c < 4 && !npkg; c++) {
            if (media_read_file(mks[m], cands[c], &npkg, &nlen) && npkg && nlen > 64) {
                snprintf(from_lbl, sizeof(from_lbl), "%s", m == 0 ? "DVD" : "USB");
            } else { free(npkg); npkg = NULL; }
        }
    }
    if (!npkg) {
        snprintf(sc->upd_msg, sizeof(sc->upd_msg), "No \\patches\\Chrome.NOSP found on DVD/USB.");
        return;
    }
    char aid[32] = {0}, err[96] = {0};
    vfs_mkdir_p("C:\\Packages"); vfs_mkdir_p("C:\\Apps"); vfs_mkdir_p("C:\\BOOT");
    vfs_write_file("C:\\Packages\\Chrome.NOSP", npkg, nlen);
    if (nosp_unpack_to_apps(npkg, nlen, aid, sizeof(aid), err, sizeof(err))) {
        state_add_app(&g_state, aid);
        uint8_t *kd = NULL; size_t kl = 0;
#ifdef __i386__
        const char *kpath_dvd = "\\boot\\novaos32.elf";
#else
        const char *kpath_dvd = "\\boot\\novaos.elf";
#endif
        if (media_read_file(MEDIA_DVD, kpath_dvd, &kd, &kl) && kd && kl > 500000) {
            vfs_write_file("C:\\BOOT\\NOVAOS.ELF", kd, kl);
        }
        free(kd);
        snprintf(g_state.last_update_pkg, sizeof(g_state.last_update_pkg), "UT27500-202612-P2");
        snprintf(g_state.security_patch, sizeof(g_state.security_patch), "2026-12-P2");
        state_save(&g_state);
        sc->upd_reboot_req = true;
        sc->upd_available = false;
        snprintf(sc->upd_msg, sizeof(sc->upd_msg), "Staged %s patch -> Restart Now to finish!", from_lbl);
        ui_show_toast("Reboot Required to Update", sc->upd_msg, 6000);
    } else {
        snprintf(sc->upd_msg, sizeof(sc->upd_msg), "Patch unpack failed: %s", err);
    }
    free(npkg);
}

static void settings_submit_revert_feedback(SettingsCtx *sc) {
    if (sc->revert_reason_in.len <= 0) {
        snprintf(sc->revert_fb_status, sizeof(sc->revert_fb_status), "Proceeding without message.");
        return;
    }
    char clean[512];
    size_t j = 0;
    for (int i = 0; i < sc->revert_reason_in.len && j + 2 < sizeof(clean); i++) {
        char c = sc->revert_reason_in.buf[i];
        if (c == '"' || c == '\\') clean[j++] = '\\';
        if (c >= 32) clean[j++] = c;
    }
    clean[j] = '\0';
    char json_body[640];
    int blen = snprintf(json_body, sizeof(json_body),
                        "{\"build\":\"%s\",\"user\":\"%s\",\"message\":\"%s\"}",
                        g_state.build, g_state.username, clean);
    const char *fb_urls[2] = {
        "http://10.0.2.2:8096/feedback",
        "http://10.0.2.2:8095/feedback"
    };
    bool sent = false;
    char err[96] = {0};
    int st = 0;
    for (int i = 0; i < 2 && !sent; i++) {
        if (net_http_post(fb_urls[i], json_body, (size_t)blen, "application/json", NULL, NULL, &st, err, sizeof(err))) {
            sent = true;
        }
    }
    serial_printf("[FEEDBACK] User message: %s (sent=%d)\n", clean, sent ? 1 : 0);
    if (sent) {
        snprintf(sc->revert_fb_status, sizeof(sc->revert_fb_status), "Feedback sent to PC server! Choose an older version:");
    } else {
        snprintf(sc->revert_fb_status, sizeof(sc->revert_fb_status), "Saved note locally (PC server offline). Choose version:");
    }
}

static void settings_event(NovaWin *w, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)bh;
    SettingsCtx *sc = (SettingsCtx *)w->user_data;
    if (ev->type == EV_KEY_DOWN) {
        if (sc->tab == 4) ui_input_handle_key(&sc->key_in, ev);
        else if (sc->tab == 7) {
            ui_input_handle_key(&sc->user_in, ev);
            ui_input_handle_key(&sc->pc_in, ev);
            ui_input_handle_key(&sc->pin_in, ev);
        }
        else if (sc->tab == 6 && sc->adv_mode == 1) {
            if (ev->ch == '\n') {
                settings_submit_revert_feedback(sc);
                sc->adv_mode = 2;
                settings_filter_ver_opts(sc);
                if (sc->ver_count > 6) sc->ver_page = 0;
            } else {
                ui_input_handle_key(&sc->revert_reason_in, ev);
            }
        }
        return;
    }
    if (ev->type == EV_MOUSE_WHEEL && sc->tab == 6 && sc->adv_mode == 2) {
        sc->ver_page -= ev->wheel * 2;
        if (sc->ver_page < 0) sc->ver_page = 0;
        if (sc->ver_count > 6 && sc->ver_page > sc->ver_count - 6) sc->ver_page = sc->ver_count - 6;
        return;
    }
    if (ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;

    settings_filter_ver_opts(sc);
    if (is_minimal_dot1()) {
        static const int min_ids[3] = {0, 5, 6};
        for (int s = 0; s < 3; s++) {
            if (pt_in_rect(ev->mx, ev->my, bx + 10, by + 14 + s * 40, 160, 34)) { sc->tab = min_ids[s]; return; }
        }
    } else {
        for (int i = 0; i < 8; i++) {
            if (pt_in_rect(ev->mx, ev->my, bx + 10, by + 14 + i * 40, 160, 34)) { sc->tab = i; return; }
        }
    }
    int px = bx + 200, py = by + 20, pw = bw - 220;
    if (sc->tab == 1) {
        if (pt_in_rect(ev->mx, ev->my, px, py + 72, 240, 34) && sc->mode_cnt > 0) {
            if (display_set_mode(sc->modes[0].w, sc->modes[0].h, &g_kboot_info)) {
                gfx_resize(&g_kboot_info);
                g_state.display_auto = true; state_save(&g_state);
            }
            return;
        }
        for (int i = 0; i < sc->mode_cnt && i < 6; i++) {
            int col = i % 2, row = i / 2;
            if (pt_in_rect(ev->mx, ev->my, px + col * 210, py + 122 + row * 44, 195, 36)) {
                if (display_set_mode(sc->modes[i].w, sc->modes[i].h, &g_kboot_info)) {
                    gfx_resize(&g_kboot_info);
                    g_state.display_auto = false;
                    g_state.disp_w = sc->modes[i].w; g_state.disp_h = sc->modes[i].h;
                    state_save(&g_state);
                }
                return;
            }
        }
    } else if (sc->tab == 2) {
        if (pt_in_rect(ev->mx, ev->my, px, py + 36, 155, 30)) {
            snprintf(g_state.theme, 16, "%s", strcmp(g_state.theme, "dark") == 0 ? "light" : "dark");
            state_save(&g_state);
        } else if (pt_in_rect(ev->mx, ev->my, px + 165, py + 36, 225, 30)) {
            g_state.aero_mode = (uint8_t)((g_state.aero_mode + 1) % 3);
            g_state.aero = (g_state.aero_mode > 0);
            state_save(&g_state);
        } else if (pt_in_rect(ev->mx, ev->my, px + 400, py + 36, 125, 30)) {
            ui_lock_screen();
        } else if (pt_in_rect(ev->mx, ev->my, px + 396, py + 130, 128, 28)) {
            g_state.lock_on_boot = !g_state.lock_on_boot;
            state_save(&g_state);
        } else if (!is_103_ui() && pt_in_rect(ev->mx, ev->my, px, py + 302, 250, 30)) {
            snprintf(g_state.boot_spinner, 32, "%s",
                     strstr(g_state.boot_spinner, "old") ? "newbootspin.fnt" : "oldbootspin.fnt");
            state_save(&g_state);
        } else if (pt_in_rect(ev->mx, ev->my, px + 260, py + 302, 130, 30)) {
            g_state.show_desktop_icons = !g_state.show_desktop_icons;
            state_save(&g_state);
        } else if (pt_in_rect(ev->mx, ev->my, px + 398, py + 302, 130, 30)) {
            g_state.notif_sounds = !g_state.notif_sounds;
            state_save(&g_state);
        } else if (pt_in_rect(ev->mx, ev->my, px, py + 338, 165, 28)) {
            static const uint8_t AL_STEPS[5] = {0, 1, 3, 5, 10};
            int nxt = 0;
            for (int i = 0; i < 5; i++) {
                if (AL_STEPS[i] == g_state.auto_lock_min) { nxt = (i + 1) % 5; break; }
            }
            g_state.auto_lock_min = AL_STEPS[nxt];
            state_save(&g_state);
        } else if (pt_in_rect(ev->mx, ev->my, px + 175, py + 338, 130, 28)) {
            g_state.theme_preset = 0;
            g_state.aero_mode = 2;
            g_state.aero = true;
            g_state.wallpaper_id = 6;
            g_state.accent_color = 0xFF0078D4U;
            snprintf(g_state.theme, 16, "light");
            state_save(&g_state);
        } else {
            for (int i = 0; i < 7; i++) {
                int col = i % 4, row = i / 4;
                if (pt_in_rect(ev->mx, ev->my, px + col * 132, py + 96 + row * 34, 124, 28)) {
                    g_state.theme_preset = (uint8_t)i;
                    g_state.accent_color = state_preset_accent(i);
                    snprintf(g_state.theme, 16, "%s", state_preset_is_dark(i) ? "dark" : "light");
                    state_save(&g_state);
                    return;
                }
            }
            for (int k = 0; k < 7; k++) {
                if (pt_in_rect(ev->mx, ev->my, px + 106 + k * 36, py + 164, 28, 26)) {
                    g_state.accent_color = ACCENT_SWATCHES[k];
                    state_save(&g_state);
                    return;
                }
            }
            for (int k = 0; k < 10; k++) {
                int col = k % 5, row = k / 5;
                if (pt_in_rect(ev->mx, ev->my, px + col * 108, py + 222 + row * 36, 102, 30)) {
                    g_state.wallpaper_id = (uint8_t)k;
                    state_save(&g_state);
                    return;
                }
            }
        }
    } else if (sc->tab == 3) {
        if (pt_in_rect(ev->mx, ev->my, px, py + 140, 195, 34)) {
            g_state.time_24h = !g_state.time_24h;
            state_save(&g_state);
        } else if (pt_in_rect(ev->mx, ev->my, px + 205, py + 140, 155, 34)) {
            g_state.time_show_sec = !g_state.time_show_sec;
            state_save(&g_state);
        } else if (pt_in_rect(ev->mx, ev->my, px + 370, py + 140, 160, 34)) {
            g_state.time_show_date = !g_state.time_show_date;
            state_save(&g_state);
        } else if (pt_in_rect(ev->mx, ev->my, px, py + 210, 260, 34)) {
            int next_idx = 0;
            for (int i = 0; i < 10; i++) {
                if (TIME_TZ_PRESETS[i] == g_state.tz_offset_min) { next_idx = (i + 1) % 10; break; }
            }
            g_state.tz_offset_min = TIME_TZ_PRESETS[next_idx];
            state_save(&g_state);
        } else if (pt_in_rect(ev->mx, ev->my, px + 270, py + 210, 125, 34)) {
            if (g_state.tz_offset_min > -720) g_state.tz_offset_min -= 30;
            state_save(&g_state);
        } else if (pt_in_rect(ev->mx, ev->my, px + 405, py + 210, 125, 34)) {
            if (g_state.tz_offset_min < 840) g_state.tz_offset_min += 30;
            state_save(&g_state);
        } else if (pt_in_rect(ev->mx, ev->my, px, py + 330, 230, 34)) {
            g_state.tz_offset_min = 0;
            g_state.time_manual_min = 0;
            state_save(&g_state);
        } else if (pt_in_rect(ev->mx, ev->my, px + 242, py + 330, 210, 34)) {
            ui_launch_app("clock", NULL);
        } else {
            for (int k = 0; k < 6; k++) {
                if (pt_in_rect(ev->mx, ev->my, px + k * 88, py + 280, 82, 34)) {
                    g_state.time_manual_min += TIME_ADJ_BTNS[k].delta_min;
                    state_save(&g_state);
                    break;
                }
            }
        }
    } else if (sc->tab == 4) {
        sc->key_in.focused = pt_in_rect(ev->mx, ev->my, px, py + 78, pw - 130, 36);
        if (pt_in_rect(ev->mx, ev->my, px + pw - 120, py + 78, 110, 36)) {
            int kv = state_validate_key(sc->key_in.buf);
            if (kv > 0) {
                g_state.activated = true;
                snprintf(g_state.activation_key, 48, "%s", sc->key_in.buf);
                snprintf(g_state.edition, 16, "%s", kv == 2 ? "Pro" : "Home");
                state_save(&g_state);
                snprintf(sc->msg, sizeof(sc->msg), "Activated %s!", g_state.edition);
            } else {
                snprintf(sc->msg, sizeof(sc->msg), "Invalid key!");
            }
        }
    } else if (sc->tab == 5) {
        if (pt_in_rect(ev->mx, ev->my, px + pw - 216, py - 2, 216, 30) ||
            pt_in_rect(ev->mx, ev->my, px + 14, py + 266 + 98, 290, 32)) {
            ui_launch_app("chrome", "novaos://system-requirements");
        } else if (pt_in_rect(ev->mx, ev->my, px, py + 40, 200, 36)) {
            settings_check_updates(sc);
        } else if (pt_in_rect(ev->mx, ev->my, px, py + 88, 266, 32)) {
            g_state.auto_check_updates = !g_state.auto_check_updates;
            state_save(&g_state);
        } else if (pt_in_rect(ev->mx, ev->my, px + 276, py + 88, pw - 276, 32)) {
            g_state.stay_current_os = !g_state.stay_current_os;
            if (g_state.stay_current_os) sc->upd_beta_idx = 0;
            state_save(&g_state);
            settings_check_updates(sc);
        } else if (sc->upd_reboot_req && pt_in_rect(ev->mx, ev->my, px, py + 218, 270, 36)) {
            settings_reboot_to_apply();
        } else if (sc->upd_available && sc->upd_pkg_url[0] && pt_in_rect(ev->mx, ev->my, px, py + 218, 270, 36)) {
            settings_download_and_install(sc);
        } else if (state_build_allows_custom_server(g_state.build) && pt_in_rect(ev->mx, ev->my, px + 280, py + 218, pw - 280, 36)) {
            const char *srv_url = "http://10.0.2.2:8099";
            vfs_mkdir("C:\\SYSTEM");
            vfs_write_file("C:\\SYSTEM\\CUSTOM_SERVER.INI", (const uint8_t *)srv_url, strlen(srv_url));
            snprintf(sc->upd_msg, sizeof(sc->upd_msg), "Connected to NovaServer (%s)", srv_url);
            settings_check_updates(sc);
        }
    } else if (sc->tab == 6) {
        if (sc->adv_mode == 0) {
            if (pt_in_rect(ev->mx, ev->my, px, py + 64, 152, 32)) {
                snprintf(g_state.update_channel, 8, "%s", strcmp(g_state.update_channel, "MR") == 0 ? "SR" : "MR");
                state_save(&g_state);
            } else if (pt_in_rect(ev->mx, ev->my, px + 160, py + 64, 178, 32)) {
                g_state.beta_opt_out = !g_state.beta_opt_out;
                g_state.stay_current_os = g_state.beta_opt_out;
                if (g_state.beta_opt_out) {
                    g_state.beta_enrolled = false; sc->upd_beta_idx = 0;
                    snprintf(g_state.update_channel, 8, "LTS");
                } else {
                    g_state.beta_enrolled = true;
                    snprintf(g_state.update_channel, 8, "SR");
                }
                state_save(&g_state);
                settings_check_updates(sc);
            } else if (pt_in_rect(ev->mx, ev->my, px + 346, py + 64, pw - 346, 32)) {
                sc->upd_beta_idx = (sc->upd_beta_idx + 1) % 10;
                if (sc->upd_beta_idx > 0) {
                    g_state.beta_enrolled = true; g_state.beta_opt_out = false; g_state.stay_current_os = false;
                    snprintf(g_state.update_channel, 8, "SR");
                    state_save(&g_state);
                }
                settings_check_updates(sc);
            } else if (pt_in_rect(ev->mx, ev->my, px, py + 106, 200, 32)) {
                settings_apply_media_patch(sc);
            } else if (pt_in_rect(ev->mx, ev->my, px + 210, py + 106, 230, 32)) {
                ui_launch_app("chrome", "novaos://system-requirements");
            } else if (pt_in_rect(ev->mx, ev->my, px + 16, py + 248, 230, 38)) {
                sc->adv_mode = 1;
                sc->revert_fb_status[0] = '\0';
                ui_input_set(&sc->revert_reason_in, "");
                sc->revert_reason_in.focused = true;
            }
        } else if (sc->adv_mode == 1) {
            sc->revert_reason_in.focused = pt_in_rect(ev->mx, ev->my, px + 16, py + 116, pw - 32, 38);
            if (pt_in_rect(ev->mx, ev->my, px + 16, py + 192, 130, 38)) {
                settings_submit_revert_feedback(sc);
                sc->adv_mode = 2;
                settings_filter_ver_opts(sc);
                sc->ver_page = 0;
            } else if (pt_in_rect(ev->mx, ev->my, px + 158, py + 192, 140, 38)) {
                sc->adv_mode = 0;
            }
        } else {
            if (pt_in_rect(ev->mx, ev->my, px + pw - 96, py + 34, 96, 28)) {
                sc->adv_mode = 0;
                return;
            }
            int list_y = py + 90;
            for (int r = 0; r < 6; r++) {
                int idx = sc->ver_page + r;
                if (idx >= sc->ver_count) break;
                int ry = list_y + r * 36;
                if (pt_in_rect(ev->mx, ev->my, px, ry, pw, 32)) {
                    sc->ver_idx = idx;
                    settings_stage_ver_opt(sc, idx);
                    return;
                }
            }
            int bvy = py + 314;
            if (pt_in_rect(ev->mx, ev->my, px, bvy, 72, 30)) {
                sc->ver_page -= 6;
                if (sc->ver_page < 0) sc->ver_page = 0;
            } else if (pt_in_rect(ev->mx, ev->my, px + 78, bvy, 72, 30)) {
                if (sc->ver_page + 6 < sc->ver_count) sc->ver_page += 6;
            } else if (sc->upd_reboot_req && pt_in_rect(ev->mx, ev->my, px, bvy + 60, 260, 34)) {
                settings_reboot_to_apply();
            } else if (sc->upd_available && sc->upd_pkg_url[0] && pt_in_rect(ev->mx, ev->my, px, bvy + 60, 260, 34)) {
                settings_download_and_install(sc);
            }
        }
    } else if (sc->tab == 7) {
        sc->user_in.focused = pt_in_rect(ev->mx, ev->my, px + 14, py + 68, 232, 34);
        sc->pc_in.focused   = pt_in_rect(ev->mx, ev->my, px + 260, py + 68, pw - 394, 34);
        sc->pin_in.focused  = pt_in_rect(ev->mx, ev->my, px + 14, py + 202, pw - 294, 34);
        if (pt_in_rect(ev->mx, ev->my, px + pw - 122, py + 68, 108, 34)) {
            snprintf(g_state.username, sizeof(g_state.username), "%s", sc->user_in.len ? sc->user_in.buf : "User");
            snprintf(g_state.pc_name, sizeof(g_state.pc_name), "%s", sc->pc_in.len ? sc->pc_in.buf : "NOVA-PC");
            state_save(&g_state);
            snprintf(sc->acct_msg, sizeof(sc->acct_msg), "Saved profile (%s @ %s).", g_state.username, g_state.pc_name);
        } else if (pt_in_rect(ev->mx, ev->my, px + pw - 270, py + 202, 72, 34)) {
            sc->pin_in.password = !sc->pin_in.password;
        } else if (pt_in_rect(ev->mx, ev->my, px + pw - 190, py + 202, 92, 34)) {
            if (sc->pin_in.len > 0) {
                g_state.has_pin = true;
                snprintf(g_state.pin, sizeof(g_state.pin), "%s", sc->pin_in.buf);
                g_state.lock_on_boot = true;
                state_save(&g_state);
                ui_input_set(&sc->pin_in, "");
                snprintf(sc->acct_msg, sizeof(sc->acct_msg), "Login Screen Passcode updated! Boot Lock enabled.");
            } else {
                snprintf(sc->acct_msg, sizeof(sc->acct_msg), "Type a Passcode first, or click Clear to remove PIN.");
            }
        } else if (pt_in_rect(ev->mx, ev->my, px + pw - 90, py + 202, 76, 34)) {
            g_state.has_pin = false;
            g_state.pin[0] = '\0';
            state_save(&g_state);
            ui_input_set(&sc->pin_in, "");
            snprintf(sc->acct_msg, sizeof(sc->acct_msg), "Login Screen Passcode removed.");
        } else if (pt_in_rect(ev->mx, ev->my, px + 14, py + 250, 178, 32)) {
            g_state.lock_on_boot = !g_state.lock_on_boot;
            state_save(&g_state);
        } else if (pt_in_rect(ev->mx, ev->my, px + 202, py + 250, 166, 32)) {
            static const uint8_t AL_SEQ[5] = { 0, 1, 3, 5, 10 };
            int nxt = 1;
            for (int k = 0; k < 5; k++) if (AL_SEQ[k] == g_state.auto_lock_min) { nxt = (k + 1) % 5; break; }
            g_state.auto_lock_min = AL_SEQ[nxt];
            state_save(&g_state);
        } else if (pt_in_rect(ev->mx, ev->my, px + pw - 144, py + 250, 130, 32)) {
            ui_lock_screen();
        } else if (pt_in_rect(ev->mx, ev->my, px, py + 312, 230, 34)) {
            g_state.show_desktop_icons = !g_state.show_desktop_icons;
            state_save(&g_state);
        } else if (pt_in_rect(ev->mx, ev->my, px + 242, py + 312, 240, 34)) {
            g_state.notif_sounds = !g_state.notif_sounds;
            state_save(&g_state);
        } else if (pt_in_rect(ev->mx, ev->my, px, py + 356, 280, 34)) {
            ui_launch_app("mail", NULL);
        }
    }
}

void app_open_settings(const char *tab) {
    SettingsCtx *sc = calloc(1, sizeof(*sc));
    sc->mode_cnt = display_list_modes(sc->modes, 8, sc->gpu_name, sizeof(sc->gpu_name));
    snprintf(sc->key_in.placeholder, sizeof(sc->key_in.placeholder), "NOVA2-XXXXX-XXXXX-XXXXX-XXXXX");
    ui_input_set(&sc->user_in, g_state.username[0] ? g_state.username : "User");
    ui_input_set(&sc->pc_in, g_state.pc_name[0] ? g_state.pc_name : "NOVA-PC");
    sc->pin_in.password = true;
    snprintf(sc->pin_in.placeholder, sizeof(sc->pin_in.placeholder), "New Passcode / PIN...");
    snprintf(sc->revert_reason_in.placeholder, sizeof(sc->revert_reason_in.placeholder),
             "Optional: describe why you are reverting (or leave blank)...");
    settings_filter_ver_opts(sc);
    if (is_minimal_dot1()) {
        sc->tab = (tab && strcmp(tab, "about") == 0) ? 0 : ((tab && strcmp(tab, "advanced") == 0) ? 6 : 5);
        if (sc->tab == 5 && net_state()->dhcp_ok) settings_check_updates(sc);
    } else if (tab && strcmp(tab, "screen") == 0) sc->tab = 1;
    else if (tab && (strcmp(tab, "personalization") == 0 || strcmp(tab, "pers") == 0)) sc->tab = 2;
    else if (tab && strcmp(tab, "time") == 0) sc->tab = 3;
    else if (tab && strcmp(tab, "activation") == 0) sc->tab = 4;
    else if (tab && strcmp(tab, "advanced") == 0) sc->tab = 6;
    else if (tab && (strcmp(tab, "accounts") == 0 || strcmp(tab, "pin") == 0 || strcmp(tab, "security") == 0)) sc->tab = 7;
    else if (tab && strcmp(tab, "update") == 0) {
        sc->tab = 5;
        if (net_state()->dhcp_ok) settings_check_updates(sc);
    }
    NovaWin *ex = ui_find_window("settings");
    if (ex) {
        SettingsCtx *exc = (SettingsCtx *)ex->user_data;
        exc->tab = sc->tab;
        if (sc->tab == 5 && net_state()->dhcp_ok) settings_check_updates(exc);
        free(sc);
        ui_focus_window(ex);
        return;
    }
    ui_create_window("settings", state_app_name(&g_state, "settings", "Settings"), 760, 490, sc, settings_render, settings_event, free_ud);
}

/* ============================================================================
 * 4. NOVA APP STORE (Real Server .NOSP Package Downloader & Installer)
 * ============================================================================ */
typedef struct {
    char id[32];
    char name[48];
    char filename[48];
    char version[24];
    char size_str[24];
    char desc[96];
    char url[256];
} StoreItem;

typedef struct {
    StoreItem      items[40];
    int            count;
    RemoteWifiDrv *drvs;
    int            drv_cnt;
    int            cat; /* 0=Apps (.NOSP), 1=WiFi Drivers (1000+) */
    int            scroll;
    UiInput        search;
    bool           online;
    char           status[160];
} StoreCtx;

/* Simple JSON field extractor for catalog.json entries */
static void extract_jstr(const char *obj, const char *end, const char *key, char *out, size_t osz) {
    wifi_jstr(obj, end, key, out, osz);
}

static void store_fetch(StoreCtx *sc) {
    if (sc->cat == 1) {
        if (!sc->drvs) sc->drvs = calloc(1100, sizeof(RemoteWifiDrv));
        sc->drv_cnt = 0; sc->online = false;
        const char *urls[2] = {
            "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/wifi_drivers.json",
            "http://10.0.2.2:8095/wifi_drivers.json"
        };
        uint8_t *dat = NULL; size_t len = 0; int st = 0; char err[128] = {0};
        for (int u = 0; u < 2; u++) {
            if (net_http_get(urls[u], &dat, &len, &st, NULL, NULL, err, sizeof(err)) && dat) break;
            free(dat); dat = NULL;
        }
        if (!dat) { snprintf(sc->status, sizeof(sc->status), "WiFi driver repo offline (%s)", err); return; }
        const char *cur = (const char *)dat;
        const char *arr = strstr(cur, "\"drivers\"");
        if (arr) cur = arr;
        while (sc->drv_cnt < 1100 && sc->drvs) {
            const char *ob = strchr(cur, '{'); if (!ob) break;
            const char *cb = strchr(ob, '}'); if (!cb) break;
            RemoteWifiDrv *d = &sc->drvs[sc->drv_cnt];
            memset(d, 0, sizeof(*d));
            extract_jstr(ob, cb, "id", d->id, sizeof(d->id));
            extract_jstr(ob, cb, "name", d->name, sizeof(d->name));
            extract_jstr(ob, cb, "filename", d->filename, sizeof(d->filename));
            extract_jstr(ob, cb, "vendor", d->vendor, sizeof(d->vendor));
            extract_jstr(ob, cb, "pci_id", d->pci_id, sizeof(d->pci_id));
            extract_jstr(ob, cb, "std", d->std_band, sizeof(d->std_band));
            extract_jstr(ob, cb, "url", d->url, sizeof(d->url));
            if (d->id[0] && d->url[0]) sc->drv_cnt++;
            cur = cb + 1;
        }
        free(dat);
        sc->online = (sc->drv_cnt > 0);
        snprintf(sc->status, sizeof(sc->status), "Connected to GitHub WiFi Driver Repo (%d .NOSP drivers)", sc->drv_cnt);
        return;
    }

    sc->count = 0; sc->online = false;
    uint8_t *dat = NULL; size_t len = 0; int st = 0; char err[128] = {0};
    const char *urls[2] = {
        "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/catalog.json",
        "http://10.0.2.2:8095/catalog27500.json"
    };
    const char *src_name = "";
    for (int u = 0; u < 2; u++) {
        if (net_http_get(urls[u], &dat, &len, &st, NULL, NULL, err, sizeof(err)) && dat) {
            src_name = (u == 0) ? "GitHub nosp-repo-27500" : "10.0.2.2:8095";
            break;
        }
        free(dat); dat = NULL;
    }
    if (!dat) {
        snprintf(sc->status, sizeof(sc->status), "Server offline (%s) - press Refresh when online.", err);
        return;
    }
    const char *cur = (const char *)dat;
    const char *arr = strstr(cur, "\"packages\"");
    if (arr) cur = arr;
    while (sc->count < 40) {
        const char *ob = strchr(cur, '{');
        if (!ob) break;
        const char *cb = strchr(ob, '}');
        if (!cb) break;
        StoreItem *it = &sc->items[sc->count];
        memset(it, 0, sizeof(*it));
        extract_jstr(ob, cb, "id", it->id, sizeof(it->id));
        extract_jstr(ob, cb, "name", it->name, sizeof(it->name));
        extract_jstr(ob, cb, "filename", it->filename, sizeof(it->filename));
        extract_jstr(ob, cb, "version", it->version, sizeof(it->version));
        extract_jstr(ob, cb, "size", it->size_str, sizeof(it->size_str));
        extract_jstr(ob, cb, "description", it->desc, sizeof(it->desc));
        extract_jstr(ob, cb, "download_url", it->url, sizeof(it->url));
        if (it->id[0] && it->filename[0] && it->url[0]) sc->count++;
        cur = cb + 1;
    }
    free(dat);
    sc->online = (sc->count > 0);
    snprintf(sc->status, sizeof(sc->status), "Connected to %s (%d .NOSP packages)", src_name, sc->count);
    serial_printf("[STORE] %s\n", sc->status);
}

static bool store_is_closed(char *eol_out, size_t esz, int *dleft_out) {
    char eol_dt[16] = {0};
    int dleft = state_days_to_eol(g_state.build, NULL, eol_dt, sizeof(eol_dt));
    if (eol_out && esz > 0) snprintf(eol_out, esz, "%s", eol_dt);
    if (dleft_out) *dleft_out = dleft;
    if (state_is_eeol_dead(&g_state)) return !g_state.appshop_revived;
    return false;
}

static void store_render(NovaWin *w, int bx, int by, int bw, int bh) {
    StoreCtx *sc = (StoreCtx *)w->user_data;
    bool dark = (strcmp(g_state.theme, "dark") == 0);
    uint32_t fg = dark ? 0xFFF1F5F9U : 0xFF0F172AU;
    int mx = 0, my = 0, mb = 0; input_get_mouse(&mx, &my, &mb);

    char eol_dt[16] = {0}; int dleft = 0;
    if (store_is_closed(eol_dt, sizeof(eol_dt), &dleft)) {
        bool eeol_dead = state_is_eeol_dead(&g_state);
        gfx_draw_text(FONT_22_BLD, bx + 24, by + 24, 0xFFDC2626U,
                      eeol_dead ? "Extended Support (EEOL) Ended — Servers Shut Off" : "App Shop Closed (End of Support)");
        gfx_fill_round_rect(bx + 24, by + 72, bw - 48, 220, 12, dark ? 0xFF1E293BU : 0xFFFEF2F2U);
        gfx_stroke_round_rect(bx + 24, by + 72, bw - 48, 220, 12, 0xFFFCA5A5U);
        char l1[128], l2[128];
        snprintf(l1, sizeof(l1), "Support for Nova OS %s ended on %s (%d days past EOL).",
                 g_state.build, eol_dt, -dleft);
        snprintf(l2, sizeof(l2), "The final security update has been released and App Shop is closed for this build.");
        gfx_draw_text(FONT_14_BLD, bx + 42, by + 94, fg, l1);
        gfx_draw_text(FONT_14_REG, bx + 42, by + 124, fg, l2);
        gfx_draw_text(FONT_14_REG, bx + 42, by + 162, 0xFF64748BU, "• Install the final security update under Settings -> Update.");
        gfx_draw_text(FONT_14_REG, bx + 42, by + 190, 0xFF0078D4U, "• Or revive App Shop in Terminal:  open \"appshop.nosp\" - revive");
        gfx_draw_text(FONT_12_REG, bx + 42, by + 224, 0xFF64748BU, "Console helpers:  open \"appshop.nosp\" - status  |  eol -status  |  eol -update");
        ui_draw_button(bx + 24, by + 314, 240, 38, "Check Final Security Update", true, dark, mx, my);
        ui_draw_button(bx + 278, by + 314, 220, 38, "Open Terminal Console", false, dark, mx, my);
        return;
    }

    gfx_draw_text(FONT_22_BLD, bx + 18, by + 12, fg, "Nova App Store (.NOSP)");
    if (dleft < 0 && g_state.appshop_revived) {
        gfx_draw_text(FONT_12_REG, bx + 266, by + 18, 0xFF16A34AU, "[Revived via Console]");
    }
    ui_draw_button(bx + bw - 294, by + 12, 118, 28, "Apps (.NOSP)", sc->cat == 0, dark, mx, my);
    ui_draw_button(bx + bw - 168, by + 12, 150, 28, "WiFi Drivers (1000+)", sc->cat == 1, dark, mx, my);

    ui_draw_input(&sc->search, bx + 18, by + 50, bw - 210, 32, dark);
    ui_draw_button(bx + bw - 184, by + 50, 32, 32, "^", false, dark, mx, my);
    ui_draw_button(bx + bw - 148, by + 50, 32, 32, "v", false, dark, mx, my);
    ui_draw_button(bx + bw - 110, by + 50, 92, 32, "Refresh", false, dark, mx, my);
    gfx_draw_text(FONT_12_REG, bx + 18, by + 88, sc->online ? 0xFF16A34AU : 0xFFDC2626U, sc->status);

    int ly = by + 112;
    int vis = 0;
    gfx_clip_push(bx + 10, ly, bw - 20, bh - 122);
    if (sc->cat == 1) {
        for (int i = 0; i < sc->drv_cnt && sc->drvs; i++) {
            const RemoteWifiDrv *d = &sc->drvs[i];
            if (!drv_matches(d, 0, &sc->search)) continue;
            if (vis < sc->scroll) { vis++; continue; }
            int ry = ly + (vis - sc->scroll) * 52;
            if (ry > by + bh - 30) break;
            gfx_fill_round_rect(bx + 16, ry, bw - 34, 44, 8, dark ? 0xFF1E293BU : 0xFFF8FAFCU);
            const NovaImg *ic = gfx_icon_28("wifi");
            if (ic) gfx_draw_img(ic, bx + 26, ry + 8);
            char tl[96], sl[96];
            snprintf(tl, sizeof(tl), "%s (%s)", d->name, d->filename);
            snprintf(sl, sizeof(sl), "PCI %s • %s • %s", d->pci_id, d->vendor, d->std_band);
            gfx_draw_text(FONT_14_BLD, bx + 64, ry + 5, fg, tl);
            gfx_draw_text(FONT_12_REG, bx + 64, ry + 24, 0xFF64748BU, sl);
            ui_draw_button(bx + bw - 122, ry + 7, 96, 30, "Install .NOSP", true, dark, mx, my);
            vis++;
        }
    } else {
        for (int i = 0; i < sc->count; i++) {
            StoreItem *it = &sc->items[i];
            if (sc->search.len > 0) {
                bool m = false;
                for (int k = 0; it->name[k]; k++)
                    if (strncasecmp(it->name + k, sc->search.buf, (size_t)sc->search.len) == 0) { m = true; break; }
                for (int k = 0; !m && it->id[k]; k++)
                    if (strncasecmp(it->id + k, sc->search.buf, (size_t)sc->search.len) == 0) { m = true; break; }
                if (!m) continue;
            }
            if (vis < sc->scroll) { vis++; continue; }
            int ry = ly + (vis - sc->scroll) * 56;
            if (ry > by + bh - 30) break;

            gfx_fill_round_rect(bx + 16, ry, bw - 34, 48, 8, dark ? 0xFF1E293BU : 0xFFF8FAFCU);
            const NovaImg *ic = gfx_icon_28(it->id);
            if (ic) gfx_draw_img(ic, bx + 26, ry + 10);

            char tline[96];
            snprintf(tline, sizeof(tline), "%s (%s • %s)", it->name, it->filename, it->size_str[0] ? it->size_str : "ELF");
            gfx_draw_text(FONT_14_BLD, bx + 64, ry + 6, fg, tline);
            gfx_clip_push(bx + 64, ry + 26, bw - 260, 18);
            gfx_draw_text(FONT_12_REG, bx + 64, ry + 26, 0xFF64748BU, it->desc);
            gfx_clip_pop();

            bool inst = state_has_app(&g_state, it->id);
            if (inst) {
                ui_draw_button(bx + bw - 188, ry + 9, 74, 30, state_tr(&g_state, "store_open"), true, dark, mx, my);
                ui_draw_button(bx + bw - 106, ry + 9, 82, 30, state_tr(&g_state, "store_uninst"), false, dark, mx, my);
            } else {
                ui_draw_button(bx + bw - 116, ry + 9, 90, 30, state_tr(&g_state, "store_install"), true, dark, mx, my);
            }
            vis++;
        }
    }
    gfx_clip_pop();
}

static void store_event(NovaWin *w, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    StoreCtx *sc = (StoreCtx *)w->user_data;
    if (ev->type == EV_KEY_DOWN) { ui_input_handle_key(&sc->search, ev); sc->scroll = 0; return; }
    if (ev->type == EV_MOUSE_WHEEL) {
        sc->scroll -= ev->wheel * 2;
        if (sc->scroll < 0) sc->scroll = 0;
        return;
    }
    if (ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;
    if (store_is_closed(NULL, 0, NULL)) {
        if (pt_in_rect(ev->mx, ev->my, bx + 24, by + 314, 240, 38)) {
            ui_launch_app("settings", "update");
        } else if (pt_in_rect(ev->mx, ev->my, bx + 278, by + 314, 220, 38)) {
            ui_launch_app("terminal", NULL);
        }
        return;
    }
    if (pt_in_rect(ev->mx, ev->my, bx + bw - 294, by + 12, 118, 28)) {
        sc->cat = 0; sc->scroll = 0; store_fetch(sc); return;
    }
    if (pt_in_rect(ev->mx, ev->my, bx + bw - 168, by + 12, 150, 28)) {
        sc->cat = 1; sc->scroll = 0;
        if (sc->drv_cnt == 0) store_fetch(sc);
        else snprintf(sc->status, sizeof(sc->status), "Connected to GitHub WiFi Driver Repo (%d .NOSP drivers)", sc->drv_cnt);
        return;
    }

    sc->search.focused = pt_in_rect(ev->mx, ev->my, bx + 18, by + 50, bw - 210, 32);
    if (pt_in_rect(ev->mx, ev->my, bx + bw - 184, by + 50, 32, 32)) {
        if (sc->scroll > 0) sc->scroll--;
        return;
    }
    if (pt_in_rect(ev->mx, ev->my, bx + bw - 148, by + 50, 32, 32)) {
        sc->scroll += (sc->cat == 1 ? 5 : 1);
        return;
    }
    if (pt_in_rect(ev->mx, ev->my, bx + bw - 110, by + 50, 92, 32)) { store_fetch(sc); return; }

    int ly = by + 112, vis = 0;
    if (sc->cat == 1) {
        for (int i = 0; i < sc->drv_cnt && sc->drvs; i++) {
            const RemoteWifiDrv *d = &sc->drvs[i];
            if (!drv_matches(d, 0, &sc->search)) continue;
            if (vis < sc->scroll) { vis++; continue; }
            int ry = ly + (vis - sc->scroll) * 52;
            if (ry > by + bh - 30) break;
            if (pt_in_rect(ev->mx, ev->my, bx + bw - 122, ry + 7, 96, 30)) {
                snprintf(sc->status, sizeof(sc->status), "Downloading driver %s...", d->filename);
                uint8_t *pkg = NULL; size_t plen = 0; int st = 0; char err[96] = {0}, did[48] = {0};
                if (!net_http_get(d->url, &pkg, &plen, &st, NULL, NULL, err, sizeof(err))) {
                    snprintf(sc->status, sizeof(sc->status), "Download failed: %s", err);
                    return;
                }
                if (wifi_install_driver_nosp(pkg, plen, d->filename, did, sizeof(did), err, sizeof(err))) {
                    snprintf(sc->status, sizeof(sc->status), "Installed WiFi Driver %s -> C:\\Drivers\\%s.elf", d->filename, did);
                } else {
                    snprintf(sc->status, sizeof(sc->status), "Driver unpack error: %s", err);
                }
                free(pkg);
                return;
            }
            vis++;
        }
        return;
    }
    for (int i = 0; i < sc->count; i++) {
        StoreItem *it = &sc->items[i];
        if (sc->search.len > 0) {
            bool m = false;
            for (int k = 0; it->name[k]; k++)
                if (strncasecmp(it->name + k, sc->search.buf, (size_t)sc->search.len) == 0) { m = true; break; }
            for (int k = 0; !m && it->id[k]; k++)
                if (strncasecmp(it->id + k, sc->search.buf, (size_t)sc->search.len) == 0) { m = true; break; }
            if (!m) continue;
        }
        if (vis < sc->scroll) { vis++; continue; }
        int ry = ly + (vis - sc->scroll) * 56;
        if (ry > by + bh - 30) break;

        bool inst = state_has_app(&g_state, it->id);
        if (inst) {
            if (pt_in_rect(ev->mx, ev->my, bx + bw - 188, ry + 9, 74, 30)) {
                if (!nosp_launch_elf(it->id, NULL)) {
                    snprintf(sc->status, sizeof(sc->status), "Fetching %s to launch...", it->filename);
                    uint8_t *pkg = NULL; size_t plen = 0; int st = 0; char err[128] = {0}, aid[32] = {0};
                    if (net_http_get(it->url, &pkg, &plen, &st, NULL, NULL, err, sizeof(err))) {
                        vfs_mkdir_p("C:\\Packages"); vfs_mkdir_p("C:\\Apps");
                        char ppath[128]; snprintf(ppath, sizeof(ppath), "C:\\Packages\\%s", it->filename);
                        vfs_write_file(ppath, pkg, plen);
                        if (nosp_unpack_to_apps(pkg, plen, aid, sizeof(aid), err, sizeof(err))) {
                            ui_launch_app(it->id, NULL);
                        } else {
                            snprintf(sc->status, sizeof(sc->status), "Unpack error: %s", err);
                        }
                        free(pkg);
                    } else {
                        snprintf(sc->status, sizeof(sc->status), "Download failed: %s", err);
                    }
                }
                return;
            }
            if (pt_in_rect(ev->mx, ev->my, bx + bw - 106, ry + 9, 82, 30)) {
                state_remove_app(&g_state, it->id);
                state_save(&g_state);
                char p[128];
                snprintf(p, sizeof(p), "C:\\Apps\\%s.elf", it->id); vfs_delete(p);
                snprintf(p, sizeof(p), "C:\\Packages\\%s", it->filename); vfs_delete(p);
                snprintf(sc->status, sizeof(sc->status), "Uninstalled %s.", it->filename);
                return;
            }
        } else {
            if (pt_in_rect(ev->mx, ev->my, bx + bw - 116, ry + 9, 90, 30)) {
                snprintf(sc->status, sizeof(sc->status), "Downloading %s from server...", it->filename);
                uint8_t *pkg = NULL; size_t plen = 0; int st = 0; char err[128] = {0};
                if (!net_http_get(it->url, &pkg, &plen, &st, NULL, NULL, err, sizeof(err))) {
                    snprintf(sc->status, sizeof(sc->status), "Download failed: %s", err);
                    return;
                }
                vfs_mkdir_p("C:\\Packages"); vfs_mkdir_p("C:\\Apps");
                char ppath[128]; snprintf(ppath, sizeof(ppath), "C:\\Packages\\%s", it->filename);
                vfs_write_file(ppath, pkg, plen);
                char aid[32] = {0};
                if (nosp_unpack_to_apps(pkg, plen, aid, sizeof(aid), err, sizeof(err))) {
                    state_add_app(&g_state, it->id);
                    state_save(&g_state);
                    serial_printf("[STORE] Installed %s -> C:\\Apps\\%s.elf\n", it->filename, it->id);
                    snprintf(sc->status, sizeof(sc->status), "Installed %s (%u B) -> C:\\Apps\\%s.elf",
                             it->filename, (unsigned)plen, it->id);
                } else {
                    snprintf(sc->status, sizeof(sc->status), "Unpack failed: %s", err);
                }
                free(pkg);
                return;
            }
        }
        vis++;
    }
}

static void store_close(NovaWin *w) {
    StoreCtx *sc = (StoreCtx *)w->user_data;
    if (sc) { free(sc->drvs); free(sc); }
    w->user_data = NULL;
}

void app_open_appstore(void) {
    NovaWin *ex = ui_find_window("appstore");
    if (ex) {
        StoreCtx *exc = (StoreCtx *)ex->user_data;
        if (exc && !exc->online && !store_is_closed(NULL, 0, NULL)) store_fetch(exc);
        ui_focus_window(ex);
        return;
    }
    StoreCtx *sc = calloc(1, sizeof(*sc));
    snprintf(sc->search.placeholder, sizeof(sc->search.placeholder), "Search apps or WiFi drivers...");
    if (!store_is_closed(NULL, 0, NULL)) store_fetch(sc);
    ui_create_window("appstore", "App Store", 780, 530, sc, store_render, store_event, store_close);
}
