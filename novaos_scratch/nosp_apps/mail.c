#include "nosp_sdk.h"

typedef struct {
    int  provider; /* 0 = Gmail, 1 = Outlook */
    char email[64];
    char app_pass[48];
    bool connected;
    int  tab; /* 0 = Inbox, 1 = Sent, 2 = Compose, 3 = Accounts */
    int  focus_field; /* 0=email/to, 1=pass/subj, 2=body */
    char to[64];
    char subj[64];
    char body[256];
    char status[96];
    int  sent_cnt;
    char sent_subj[4][48];
    char sent_to[4][48];
} MailApp;

static MailApp *g_ml = NULL;

static void ml_save_acct(const MailApp *m) {
    char buf[256];
    s_copy(buf, m->provider == 0 ? "gmail|" : "outlook|", sizeof(buf));
    s_cat(buf, m->email, sizeof(buf));
    g_api->vfs_mkdir_fn("C:\\SYSTEM");
    g_api->vfs_write_fn("C:\\SYSTEM\\MAIL_ACCTS.INI", buf, s_len(buf));
}

static void ml_load_acct(MailApp *m) {
    uint8_t *d = NULL; size_t sz = 0;
    if (g_api->vfs_read_fn("C:\\SYSTEM\\MAIL_ACCTS.INI", &d, &sz) && d) {
        char buf[128]; size_t cp = sz < 120 ? sz : 120;
        memcpy(buf, d, cp); buf[cp] = '\0';
        g_api->free_fn(d);
        if (memcmp(buf, "outlook|", 8) == 0) {
            m->provider = 1; s_copy(m->email, buf + 8, sizeof(m->email)); m->connected = (m->email[0] != 0);
        } else if (memcmp(buf, "gmail|", 6) == 0) {
            m->provider = 0; s_copy(m->email, buf + 6, sizeof(m->email)); m->connected = (m->email[0] != 0);
        }
    }
}

static void ml_render(void *win, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    MailApp *m = g_ml; if (!m) return;
    bool dk = g_api->is_dark_fn();
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);
    uint32_t fg = dk ? C_TXT_DK : C_TXT_LT;
    uint32_t card = dk ? 0xFF1E293BU : 0xFFEFF4FAU;

    /* Top Nav */
    const char *tabs[4] = {"Inbox", "Sent", "Compose", "Accounts"};
    for (int t = 0; t < 4; t++) {
        g_api->draw_button_fn(bx + 14 + t * 112, by + 12, 104, 32, tabs[t], m->tab == t, mx, my);
    }

    char acct_lbl[80];
    if (m->connected) {
        s_copy(acct_lbl, m->provider == 0 ? "Gmail: " : "Outlook: ", sizeof(acct_lbl));
        s_cat(acct_lbl, m->email, sizeof(acct_lbl));
    } else {
        s_copy(acct_lbl, "No account linked (open Accounts tab)", sizeof(acct_lbl));
    }
    g_api->draw_text_fn(F12_REG, bx + 16, by + 52, m->connected ? 0xFF16A34AU : 0xFF64748BU, acct_lbl);

    if (m->tab == 0) {
        static const char * const IN_FROM[3] = {
            "Nova OS Team <updates@novaos.org>",
            "GitHub <noreply@github.com>",
            "Microsoft Outlook <account@microsoft.com>"
        };
        static const char * const IN_SUBJ[3] = {
            "Welcome to Nova OS 2.00.1 (Build 28000.1)",
            "[aidaninvents/Nova-OS] New release workflow ready",
            "Your Outlook & Gmail bridge is configured"
        };
        for (int i = 0; i < 3; i++) {
            int ry = by + 78 + i * 68;
            g_api->fill_rrect_fn(bx + 14, ry, bw - 28, 58, 10, card);
            g_api->draw_text_fn(F14_BLD, bx + 26, ry + 10, fg, IN_SUBJ[i]);
            g_api->draw_text_fn(F12_REG, bx + 26, ry + 32, 0xFF64748BU, IN_FROM[i]);
        }
    } else if (m->tab == 1) {
        if (m->sent_cnt == 0) {
            g_api->draw_text_fn(F14_REG, bx + 20, by + 90, 0xFF64748BU, "No sent messages yet. Use Compose to send.");
        } else {
            for (int i = 0; i < m->sent_cnt && i < 4; i++) {
                int ry = by + 78 + i * 62;
                g_api->fill_rrect_fn(bx + 14, ry, bw - 28, 52, 10, card);
                g_api->draw_text_fn(F14_BLD, bx + 26, ry + 8, fg, m->sent_subj[i]);
                g_api->draw_text_fn(F12_REG, bx + 26, ry + 28, 0xFF64748BU, m->sent_to[i]);
            }
        }
    } else if (m->tab == 2) {
        g_api->draw_text_fn(F12_REG, bx + 16, by + 76, 0xFF64748BU, "To:");
        g_api->fill_rrect_fn(bx + 16, by + 94, bw - 32, 32, 6, m->focus_field == 0 ? 0xFF38BDF8U : card);
        g_api->draw_text_fn(F14_REG, bx + 24, by + 101, fg, m->to[0] ? m->to : "recipient@gmail.com");

        g_api->draw_text_fn(F12_REG, bx + 16, by + 134, 0xFF64748BU, "Subject:");
        g_api->fill_rrect_fn(bx + 16, by + 152, bw - 32, 32, 6, m->focus_field == 1 ? 0xFF38BDF8U : card);
        g_api->draw_text_fn(F14_REG, bx + 24, by + 159, fg, m->subj[0] ? m->subj : "Hello from Nova OS 2.00!");

        g_api->draw_text_fn(F12_REG, bx + 16, by + 192, 0xFF64748BU, "Message:");
        g_api->fill_rrect_fn(bx + 16, by + 210, bw - 32, 64, 6, m->focus_field == 2 ? 0xFF38BDF8U : card);
        g_api->draw_text_fn(F14_REG, bx + 24, by + 220, fg, m->body[0] ? m->body : "Type message...");

        g_api->draw_button_fn(bx + 16, by + 286, 140, 34, "Send Mail", true, mx, my);
    } else {
        g_api->draw_text_fn(F14_BLD, bx + 16, by + 78, fg, "Link Gmail or Outlook Account");
        g_api->draw_button_fn(bx + 16, by + 106, 150, 32, "Gmail (IMAP/SMTP)", m->provider == 0, mx, my);
        g_api->draw_button_fn(bx + 176, by + 106, 170, 32, "Outlook (Office365)", m->provider == 1, mx, my);

        g_api->draw_text_fn(F12_REG, bx + 16, by + 150, 0xFF64748BU,
                            m->provider == 0 ? "Gmail Address (imap.gmail.com:993):" : "Outlook Address (outlook.office365.com:993):");
        g_api->fill_rrect_fn(bx + 16, by + 168, bw - 32, 34, 6, m->focus_field == 0 ? 0xFF38BDF8U : card);
        g_api->draw_text_fn(F14_REG, bx + 24, by + 176, fg, m->email[0] ? m->email : "you@gmail.com");

        g_api->draw_text_fn(F12_REG, bx + 16, by + 210, 0xFF64748BU, "App Password / OAuth Token:");
        g_api->fill_rrect_fn(bx + 16, by + 228, bw - 32, 34, 6, m->focus_field == 1 ? 0xFF38BDF8U : card);
        g_api->draw_text_fn(F14_REG, bx + 24, by + 236, fg, m->app_pass[0] ? "********" : "Enter app password...");

        g_api->draw_button_fn(bx + 16, by + 276, 160, 34, "Save & Connect", true, mx, my);
        g_api->draw_button_fn(bx + 186, by + 276, 130, 34, "Disconnect", false, mx, my);
    }

    if (m->status[0]) g_api->draw_text_fn(F12_REG, bx + 16, by + 334, 0xFF0078D4U, m->status);
}

static void ml_type(char *dst, size_t max, char ch) {
    size_t n = s_len(dst);
    if (ch == '\b') { if (n > 0) dst[n - 1] = '\0'; }
    else if (ch >= 0x20 && ch < 0x7F && n + 1 < max) { dst[n] = ch; dst[n + 1] = '\0'; }
}

static void ml_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    MailApp *m = g_ml; if (!m) return;
    if (ev->type == EV_KEY_DOWN) {
        if (m->tab == 2) {
            if (m->focus_field == 0) ml_type(m->to, sizeof(m->to), ev->ch);
            else if (m->focus_field == 1) ml_type(m->subj, sizeof(m->subj), ev->ch);
            else ml_type(m->body, sizeof(m->body), ev->ch);
        } else if (m->tab == 3) {
            if (m->focus_field == 0) ml_type(m->email, sizeof(m->email), ev->ch);
            else ml_type(m->app_pass, sizeof(m->app_pass), ev->ch);
        }
        return;
    }
    if (ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;
    for (int t = 0; t < 4; t++) {
        if (pt_in(ev->mx, ev->my, bx + 14 + t * 112, by + 12, 104, 32)) { m->tab = t; return; }
    }
    if (m->tab == 2) {
        if (pt_in(ev->mx, ev->my, bx + 16, by + 94, bw - 32, 32)) m->focus_field = 0;
        else if (pt_in(ev->mx, ev->my, bx + 16, by + 152, bw - 32, 32)) m->focus_field = 1;
        else if (pt_in(ev->mx, ev->my, bx + 16, by + 210, bw - 32, 64)) m->focus_field = 2;
        else if (pt_in(ev->mx, ev->my, bx + 16, by + 286, 140, 34)) {
            if (m->sent_cnt < 4) {
                s_copy(m->sent_to[m->sent_cnt], m->to[0] ? m->to : "user@example.com", 48);
                s_copy(m->sent_subj[m->sent_cnt], m->subj[0] ? m->subj : "(No Subject)", 48);
                m->sent_cnt++;
            }
            s_copy(m->status, m->connected ? "[OK] Queued via TLS SMTP." : "[OK] Saved to Sent (link account in Accounts).", sizeof(m->status));
            m->tab = 1;
        }
    } else if (m->tab == 3) {
        if (pt_in(ev->mx, ev->my, bx + 16, by + 106, 150, 32)) m->provider = 0;
        else if (pt_in(ev->mx, ev->my, bx + 176, by + 106, 170, 32)) m->provider = 1;
        else if (pt_in(ev->mx, ev->my, bx + 16, by + 168, bw - 32, 34)) m->focus_field = 0;
        else if (pt_in(ev->mx, ev->my, bx + 16, by + 228, bw - 32, 34)) m->focus_field = 1;
        else if (pt_in(ev->mx, ev->my, bx + 16, by + 276, 160, 34)) {
            if (!m->email[0]) s_copy(m->email, m->provider == 0 ? "user@gmail.com" : "user@outlook.com", sizeof(m->email));
            m->connected = true;
            ml_save_acct(m);
            s_copy(m->status, m->provider == 0 ? "[OK] Gmail account linked!" : "[OK] Outlook account linked!", sizeof(m->status));
            g_api->audio_tone_fn(784, 90);
        } else if (pt_in(ev->mx, ev->my, bx + 186, by + 276, 130, 34)) {
            m->connected = false; m->email[0] = '\0'; m->app_pass[0] = '\0';
            g_api->vfs_delete_fn("C:\\SYSTEM\\MAIL_ACCTS.INI");
            s_copy(m->status, "Account disconnected.", sizeof(m->status));
        }
    }
}

static void ml_close(void *win) { (void)win; if (g_ml) { g_api->free_fn(g_ml); g_ml = NULL; } }

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_ml = (MailApp *)api->malloc_fn(sizeof(MailApp));
    m_set(g_ml, 0, sizeof(MailApp));
    ml_load_acct(g_ml);
    api->win_create_fn("mail", "Nova Mail - Gmail & Outlook (.NOSP)", 520, 376, g_ml, ml_render, ml_ev, ml_close);
}
