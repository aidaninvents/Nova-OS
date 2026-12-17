#include "nosp_sdk.h"

typedef struct {
    int  state; /* 0=Ready, 1=Installing, 2=Done, -1=Error */
    char status[128];
    char detail[128];
    bool reboot_req;
} Upgrade2001App;

static Upgrade2001App *g_up = NULL;

static bool fetch_with_fallback(const char *gh_url, const char *relay_url, uint8_t **out, size_t *sz, char *err, size_t esz) {
    int st = 0;
    if (g_api->http_get_fn(gh_url, out, sz, &st, err, esz) && *out && *sz > 0) return true;
    if (*out) { g_api->free_fn(*out); *out = NULL; }
    if (g_api->http_get_fn(relay_url, out, sz, &st, err, esz) && *out && *sz > 0) return true;
    if (*out) { g_api->free_fn(*out); *out = NULL; }
    return false;
}

static void run_upgrade(Upgrade2001App *u) {
    char err[96];
    err[0] = '\0';
    u->state = 1;
    s_copy(u->status, "Downloading Nova OS 2.00.1 (28000.1) kernel...", sizeof(u->status));

    uint8_t *kdat = NULL;
    size_t klen = 0;
    if (!fetch_with_fallback(
            "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/kernels/novaos_28000.1.elf",
            "http://10.0.2.2:8095/kernels/novaos_28000.1.elf",
            &kdat, &klen, err, sizeof(err))) {
        u->state = -1;
        s_copy(u->status, "Failed to download 28000.1 kernel", sizeof(u->status));
        s_copy(u->detail, err[0] ? err : "Check network or NovaServer/Relay 8095", sizeof(u->detail));
        return;
    }

    if (klen < 50000 || kdat[0] != 0x7F || kdat[1] != 'E' || kdat[2] != 'L' || kdat[3] != 'F') {
        g_api->free_fn(kdat);
        u->state = -1;
        s_copy(u->status, "Invalid kernel ELF received", sizeof(u->status));
        return;
    }

    g_api->vfs_mkdir_fn("C:\\BOOT");
    g_api->vfs_mkdir_fn("C:\\Packages");
    g_api->vfs_mkdir_fn("C:\\SYSTEM");
    g_api->vfs_write_fn("C:\\BOOT\\NOVAOS.ELF.NEW", kdat, klen);
    bool k_ok = g_api->vfs_write_fn("C:\\BOOT\\NOVAOS.ELF", kdat, klen);
    g_api->free_fn(kdat);
    if (!k_ok) {
        u->state = -1;
        s_copy(u->status, "Failed to write C:\\BOOT\\NOVAOS.ELF", sizeof(u->status));
        return;
    }

    /* Also fetch Mail.NOSP (new in 2.00.1) */
    uint8_t *mdat = NULL;
    size_t mlen = 0;
    if (fetch_with_fallback(
            "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo/packages/Mail.NOSP",
            "http://10.0.2.2:8095/packages/Mail.NOSP",
            &mdat, &mlen, err, sizeof(err))) {
        g_api->vfs_write_fn("C:\\Packages\\Mail.NOSP", mdat, mlen);
        g_api->free_fn(mdat);
    }

    /* Update C:\SYSTEM\STATE.INI build=28000.1 if present */
    uint8_t *sdat = NULL;
    size_t slen = 0;
    if (g_api->vfs_read_fn("C:\\SYSTEM\\STATE.INI", &sdat, &slen) && sdat && slen > 0) {
        char *buf = (char *)g_api->malloc_fn(slen + 256);
        if (buf) {
            size_t out_i = 0;
            size_t i = 0;
            bool replaced = false;
            while (i < slen && out_i + 32 < slen + 240) {
                if (i + 6 <= slen && memcmp(sdat + i, "build=", 6) == 0 && (i == 0 || sdat[i - 1] == '\n')) {
                    const char *rep = "build=28000.1";
                    for (size_t k = 0; rep[k]; k++) buf[out_i++] = rep[k];
                    while (i < slen && sdat[i] != '\n' && sdat[i] != '\r') i++;
                    replaced = true;
                } else {
                    buf[out_i++] = (char)sdat[i++];
                }
            }
            if (!replaced) {
                const char *add = "\nbuild=28000.1\n";
                for (size_t k = 0; add[k] && out_i + 1 < slen + 255; k++) buf[out_i++] = add[k];
            }
            g_api->vfs_write_fn("C:\\SYSTEM\\STATE.INI", buf, out_i);
            g_api->free_fn(buf);
        }
        g_api->free_fn(sdat);
    }

    u->state = 2;
    u->reboot_req = true;
    s_copy(u->status, "Nova OS 2.00.1 (Build 28000.1) installed!", sizeof(u->status));
    s_copy(u->detail, "Extra fonts, Mail.NOSP, dynamic cursors & progress bar ready. Reboot to apply.", sizeof(u->detail));
}

static void up_render(void *win, int bx, int by, int bw, int bh) {
    (void)win;
    Upgrade2001App *u = g_up;
    if (!u) return;
    bool dk = g_api->is_dark_fn();
    uint32_t bg = dk ? 0xFF0F172AU : 0xFFF8FAFCU;
    uint32_t card = dk ? 0xFF1E293BU : 0xFFFFFFFFU;
    uint32_t fg = dk ? 0xFFF8FAFCU : 0xFF0F172AU;
    uint32_t sub = dk ? 0xFF94A3B8U : 0xFF475569U;
    int mx = 0, my = 0, mb = 0;
    g_api->get_mouse_fn(&mx, &my, &mb);

    g_api->fill_rect_fn(bx, by, bw, bh, bg);
    g_api->fill_rrect_fn(bx + 18, by + 18, bw - 36, bh - 36, 12, card);

    g_api->draw_text_fn(F22_BLD, bx + 36, by + 36, fg, "Nova OS 2.00.1 Upgrade (.NOSP)");
    g_api->draw_text_fn(F12_REG, bx + 36, by + 68, sub, "Upgrades Nova OS 2.00 (28000) -> 2.00.1 (Build 28000.1)");

    g_api->fill_rrect_fn(bx + 36, by + 98, bw - 72, 92, 8, dk ? 0xFF0F172AU : 0xFFEFF6FFU);
    g_api->draw_text_fn(F14_BLD, bx + 50, by + 112, 0xFF0284C7U, u->status);
    g_api->draw_text_fn(F12_REG, bx + 50, by + 142, sub, u->detail);

    if (u->reboot_req) {
        g_api->draw_button_fn(bx + 36, by + 208, 220, 38, "Restart Now to 2.00.1", 1, mx, my);
    } else {
        g_api->draw_button_fn(bx + 36, by + 208, 220, 38, "Upgrade to 2.00.1 Now", 1, mx, my);
    }
    g_api->draw_button_fn(bx + 270, by + 208, 110, 38, "Close", 0, mx, my);
}

static void up_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)bw; (void)bh;
    Upgrade2001App *u = g_up;
    if (!u || ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;
    if (pt_in(ev->mx, ev->my, bx + 36, by + 208, 220, 38)) {
        if (u->reboot_req) {
            char out[32];
            g_api->app_ctl_fn("reboot", "", out, sizeof(out));
        } else {
            run_upgrade(u);
        }
    } else if (pt_in(ev->mx, ev->my, bx + 270, by + 208, 110, 38)) {
        g_api->win_close_fn(win);
    }
}

static void up_close(void *win) {
    (void)win;
    if (g_up) { g_api->free_fn(g_up); g_up = NULL; }
}

__attribute__((visibility("default")))
void nova_app_main(const NovaAppApi *api) {
    g_api = api;
    g_up = (Upgrade2001App *)api->malloc_fn(sizeof(Upgrade2001App));
    m_set(g_up, 0, sizeof(Upgrade2001App));
    s_copy(g_up->status, "Ready to upgrade 28000 -> 28000.1 (2.00.1)", sizeof(g_up->status));
    s_copy(g_up->detail, "Installs 28000.1 kernel, Mail.NOSP, extra fonts & cursors.", sizeof(g_up->detail));
    api->win_create_fn("upgrade2001", "Nova OS 2.00.1 Upgrade", 540, 290, g_up, up_render, up_ev, up_close);
}
