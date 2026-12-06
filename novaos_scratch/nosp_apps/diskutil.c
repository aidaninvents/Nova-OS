#include "nosp_sdk.h"

static void du_render(void *win, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    bool dk = g_api->is_dark_fn();
    uint32_t fg = dk ? C_TXT_DK : C_TXT_LT;
    g_api->draw_text_fn(F22_BLD, bx + 20, by + 14, fg, "Disk & FAT32 Volume Manager");
    int y = by + 58;
    for (int i = 0; i < 4; i++) {
        char di[96]; g_api->disk_info_fn(i, di, sizeof(di));
        if (di[0]) {
            g_api->fill_rrect_fn(bx + 20, y, bw - 40, 34, 6, dk ? 0xFF1E293BU : 0xFFEFF4FAU);
            g_api->draw_text_fn(F14_REG, bx + 30, y + 8, fg, di);
            y += 42;
        }
    }
    g_api->draw_text_fn(F14_BLD, bx + 20, y + 10, C_ACCENT, "Root Directory C:\\ Contents:");
    y += 38;
    VfsEntry *ents = (VfsEntry *)g_api->malloc_fn(sizeof(VfsEntry) * 16);
    int n = g_api->vfs_list_fn("C:\\", ents, 16);
    for (int i = 0; i < n && i < 8; i++) {
        char line[160]; s_copy(line, ents[i].is_dir ? "[DIR]  " : "[FILE] ", sizeof(line));
        s_cat(line, ents[i].name, sizeof(line));
        g_api->draw_text_fn(F12_REG, bx + 26, y, fg, line);
        y += 20;
    }
    g_api->free_fn(ents);
}
void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg; g_api = api;
    api->win_create_fn("diskutil", "Disk Manager (.NOSP)", 560, 440, NULL, du_render, NULL, NULL);
}
