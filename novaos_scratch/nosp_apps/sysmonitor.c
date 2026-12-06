#include "nosp_sdk.h"

static void sysm_render(void *win, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    bool dk = g_api->is_dark_fn();
    uint32_t fg = dk ? C_TXT_DK : C_TXT_LT;
    g_api->draw_text_fn(F22_BLD, bx + 20, by + 16, fg, "System Monitor (Bare-Metal)");

    char line[96], nb[24];
    uint64_t up = g_api->timer_ms_fn() / 1000ULL;
    i_toa((int64_t)up, nb, sizeof(nb));
    s_copy(line, "Kernel Uptime: ", sizeof(line)); s_cat(line, nb, sizeof(line)); s_cat(line, " seconds", sizeof(line));
    g_api->draw_text_fn(F14_BLD, bx + 20, by + 64, C_ACCENT, line);
    g_api->draw_text_fn(F14_REG, bx + 20, by + 92, fg, "Kernel: Nova OS 2.00 Beta 6 Build 27500 (x86_64 ELF)");

    int dy = by + 132;
    g_api->draw_text_fn(F14_BLD, bx + 20, dy, fg, "Detected Storage Devices:"); dy += 26;
    for (int i = 0; i < 4; i++) {
        char di[96]; g_api->disk_info_fn(i, di, sizeof(di));
        if (di[0]) {
            g_api->fill_rrect_fn(bx + 20, dy, bw - 40, 32, 6, dk ? 0xFF1E293BU : 0xFFEFF4FAU);
            g_api->draw_text_fn(F12_REG, bx + 30, dy + 8, fg, di);
            dy += 38;
        }
    }
    VfsEntry *ents = (VfsEntry *)g_api->malloc_fn(sizeof(VfsEntry) * 24);
    int n = g_api->vfs_list_fn("C:\\Apps", ents, 24);
    i_toa(n, nb, sizeof(nb));
    s_copy(line, "Installed ELF64 .NOSP binaries in C:\\Apps: ", sizeof(line)); s_cat(line, nb, sizeof(line));
    g_api->draw_text_fn(F14_BLD, bx + 20, dy + 14, fg, line);
    g_api->free_fn(ents);
}
void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg; g_api = api;
    api->win_create_fn("sysmonitor", "System Monitor (.NOSP)", 560, 400, NULL, sysm_render, NULL, NULL);
}
