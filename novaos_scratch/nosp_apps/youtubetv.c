#include "nosp_sdk.h"

#define SHIELD_TV_UA "Mozilla/5.0 (Linux; Android; SHIELD Android TV) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/118.0.5993.70 Safari/537.36"
#define YTV_URL      "https://www.youtube.com/tv"
#define YTV_CFG_PATH "C:\\SYSTEM\\YTV_RELAY.TXT"
#define YTV_MAX_TILES 12
#define YTV_MAX_CARDS 8

typedef struct {
    int       y, h;
    uint32_t *argb;
    int       img_w, img_h;
} YtvTile;

typedef struct {
    char      vid[16];
    char      title[96];
    uint32_t *thumb;
    int       tw, th;
} YtvCard;

typedef struct {
    bool     live_ok;
    bool     direct_ok;
    bool     watch_mode;
    bool     loading;
    bool     stream_on;
    uint64_t last_frame_ms;
    uint64_t last_audio_ms;
    uint64_t fps_tick_ms;
    int      frame_cnt;
    int      fps_disp;
    int      page_w, page_h;
    int      vw, vh;
    int      scroll;
    int      tile_cnt;
    YtvTile  tiles[YTV_MAX_TILES];
    int      card_cnt;
    YtvCard  cards[YTV_MAX_CARDS];
    int      watch_idx;
    uint32_t *watch_img;
    int      watch_w, watch_h;
    int      focus_box; /* 0=none, 1=search, 2=relay */
    int      nav_idx;   /* 0=Home, 1=Music, 2=Gaming, 3=News, 4=Search */
    char     relay_host[64];
    char     search_q[96];
    char     status[160];
} YouTubeTVApp;

static YouTubeTVApp *g_ytv = NULL;

static void ytv_free_tiles(YouTubeTVApp *y) {
    for (int i = 0; i < y->tile_cnt; i++) {
        if (y->tiles[i].argb) { g_api->free_fn(y->tiles[i].argb); y->tiles[i].argb = NULL; }
    }
    y->tile_cnt = 0;
}

static void ytv_free_cards(YouTubeTVApp *y) {
    for (int i = 0; i < y->card_cnt; i++) {
        if (y->cards[i].thumb) { g_api->free_fn(y->cards[i].thumb); y->cards[i].thumb = NULL; }
    }
    y->card_cnt = 0;
    if (y->watch_img) { g_api->free_fn(y->watch_img); y->watch_img = NULL; }
    y->watch_w = y->watch_h = 0;
}

static uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint16_t rd_le16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static void url_enc(const char *s, char *out, size_t max) {
    static const char hex[] = "0123456789ABCDEF";
    size_t k = 0;
    for (size_t i = 0; s[i] && k + 4 < max; i++) {
        unsigned char c = (unsigned char)s[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            out[k++] = (char)c;
        } else if (c == ' ') {
            out[k++] = '+';
        } else {
            out[k++] = '%';
            out[k++] = hex[(c >> 4) & 0xF];
            out[k++] = hex[c & 0xF];
        }
    }
    out[k] = '\0';
}

static const char *find_sub(const char *hay, size_t hlen, const char *needle) {
    size_t nlen = s_len(needle);
    if (nlen == 0 || hlen < nlen) return NULL;
    for (size_t i = 0; i + nlen <= hlen; i++) {
        if (hay[i] == needle[0] && memcmp(hay + i, needle, nlen) == 0) return hay + i;
    }
    return NULL;
}

static void ytv_load_relay_cfg(YouTubeTVApp *y) {
    s_copy(y->relay_host, "10.0.2.2:8095", sizeof(y->relay_host));
    if (!g_api->vfs_read_fn) return;
    uint8_t *d = NULL; size_t sz = 0;
    if (g_api->vfs_read_fn(YTV_CFG_PATH, &d, &sz) && d) {
        size_t k = 0;
        for (size_t i = 0; i < sz && k + 1 < sizeof(y->relay_host); i++) {
            char c = (char)d[i];
            if (c == '\r' || c == '\n' || c == ' ') break;
            if (c >= 0x21 && c < 0x7F) y->relay_host[k++] = c;
        }
        if (k > 0) y->relay_host[k] = '\0';
        g_api->free_fn(d);
    }
}

static void ytv_save_relay_cfg(YouTubeTVApp *y) {
    if (g_api->vfs_write_fn && y->relay_host[0]) {
        g_api->vfs_write_fn(YTV_CFG_PATH, y->relay_host, s_len(y->relay_host));
    }
}

static bool ytv_parse_nweb(YouTubeTVApp *y, const uint8_t *blob, size_t len) {
    if (!g_api->decode_jpg_fn || !blob || len < 32 || memcmp(blob, "NWEB", 4) != 0) return false;
    ytv_free_tiles(y);
    uint32_t pw  = rd_le32(blob + 4);
    uint32_t ph  = rd_le32(blob + 8);
    uint32_t tl  = rd_le32(blob + 12);
    uint32_t ul  = rd_le32(blob + 16);
    uint32_t avl = rd_le32(blob + 24);
    size_t pos = 28 + tl + ul + avl;
    if (pos + 4 > len) return false;
    uint32_t hcnt = rd_le32(blob + pos);
    pos += 4;
    for (uint32_t i = 0; i < hcnt && pos + 24 <= len; i++) {
        uint16_t ll = rd_le16(blob + pos + 18);
        uint32_t hl = rd_le32(blob + pos + 20);
        pos += 24;
        if (pos + ll + hl > len) return false;
        pos += ll + hl;
    }
    if (pos + 4 > len) return false;
    uint32_t nt = rd_le32(blob + pos);
    pos += 4;
    y->page_w = (int)pw;
    y->page_h = (int)ph;
    for (uint32_t t = 0; t < nt && t < YTV_MAX_TILES; t++) {
        if (pos + 12 > len) break;
        uint32_t ty = rd_le32(blob + pos);
        uint32_t th = rd_le32(blob + pos + 4);
        uint32_t jlen = rd_le32(blob + pos + 8);
        pos += 12;
        if (pos + jlen > len) break;
        int iw = 0, ih = 0;
        uint32_t *argb = g_api->decode_jpg_fn(blob + pos, jlen, &iw, &ih);
        pos += jlen;
        if (argb) {
            YtvTile *wt = &y->tiles[y->tile_cnt++];
            wt->y = (int)ty; wt->h = (int)th;
            wt->argb = argb; wt->img_w = iw; wt->img_h = ih;
        }
    }
    return y->tile_cnt > 0;
}

static bool is_vid_char(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
}

static void ytv_search_direct(YouTubeTVApp *y, const char *query) {
    y->loading = true;
    y->watch_mode = false;
    y->live_ok = false;
    ytv_free_cards(y);
    s_copy(y->status, "Direct HTTPS: Searching YouTube...", sizeof(y->status));

    char eq[160], url[256];
    url_enc(query && query[0] ? query : "blender open movie", eq, sizeof(eq));
    s_copy(url, "https://www.youtube.com/results?search_query=", sizeof(url));
    s_cat(url, eq, sizeof(url));

    uint8_t *html = NULL; size_t hlen = 0; int st = 0; char err[96]; err[0] = '\0';
    if (!g_api->http_get_fn(url, &html, &hlen, &st, err, sizeof(err)) || !html) {
        y->direct_ok = false;
        s_copy(y->status, err[0] ? err : "No internet / relay unreachable", sizeof(y->status));
        if (html) g_api->free_fn(html);
        y->loading = false;
        return;
    }

    const char *cur = (const char *)html;
    const char *end = (const char *)html + hlen;
    const char *tag_vid = "\"videoRenderer\":{\"videoId\":\"";
    const char *tag_ttl = "\"title\":{\"runs\":[{\"text\":\"";
    while (cur < end && y->card_cnt < YTV_MAX_CARDS) {
        const char *p = find_sub(cur, (size_t)(end - cur), tag_vid);
        if (!p) break;
        p += s_len(tag_vid);
        if (p + 11 >= end) break;
        char vid[16]; bool ok_id = true;
        for (int i = 0; i < 11; i++) {
            vid[i] = p[i];
            if (!is_vid_char(vid[i])) { ok_id = false; break; }
        }
        vid[11] = '\0';
        cur = p + 11;
        if (!ok_id) continue;

        bool dup = false;
        for (int i = 0; i < y->card_cnt; i++) {
            if (s_cmp(y->cards[i].vid, vid) == 0) { dup = true; break; }
        }
        if (dup) continue;

        YtvCard *c = &y->cards[y->card_cnt];
        m_set(c, 0, sizeof(*c));
        s_copy(c->vid, vid, sizeof(c->vid));
        s_copy(c->title, vid, sizeof(c->title));

        size_t rem = (size_t)(end - cur);
        if (rem > 4096) rem = 4096;
        const char *tp = find_sub(cur, rem, tag_ttl);
        if (tp) {
            tp += s_len(tag_ttl);
            size_t k = 0;
            while (tp < end && *tp != '"' && k + 1 < sizeof(c->title)) {
                if (tp[0] == '\\' && tp + 1 < end) {
                    if (tp[1] == 'u' && tp + 5 < end && memcmp(tp, "\\u0026", 6) == 0) {
                        c->title[k++] = '&'; tp += 6; continue;
                    }
                    c->title[k++] = tp[1]; tp += 2; continue;
                }
                c->title[k++] = *tp++;
            }
            c->title[k] = '\0';
        }

        /* Fetch real YouTube JPEG thumbnail over direct BearSSL HTTPS */
        char turl[96];
        s_copy(turl, "https://i.ytimg.com/vi/", sizeof(turl));
        s_cat(turl, vid, sizeof(turl));
        s_cat(turl, "/mqdefault.jpg", sizeof(turl));
        uint8_t *jpg = NULL; size_t jlen = 0; int tst = 0; char terr[48];
        if (g_api->http_get_fn(turl, &jpg, &jlen, &tst, terr, sizeof(terr)) && jpg) {
            if (tst == 200 && jlen > 100 && g_api->decode_jpg_fn) {
                int iw = 0, ih = 0;
                uint32_t *argb = g_api->decode_jpg_fn(jpg, jlen, &iw, &ih);
                if (argb && iw > 0 && ih > 0 && g_api->scale_argb_fn) {
                    uint32_t *sc = g_api->scale_argb_fn(argb, iw, ih, 210, 118);
                    if (sc) { g_api->free_fn(argb); argb = sc; iw = 210; ih = 118; }
                }
                c->thumb = argb; c->tw = iw; c->th = ih;
            }
            g_api->free_fn(jpg);
        }
        y->card_cnt++;
    }
    g_api->free_fn(html);

    y->direct_ok = (y->card_cnt > 0);
    if (y->direct_ok) {
        s_copy(y->status, "Direct HTTPS (Bare-Metal YouTube) - Click video or set LAN Relay", sizeof(y->status));
    } else {
        s_copy(y->status, "Direct HTTPS: No videos parsed (set LAN Relay IP:8095 for full TV)", sizeof(y->status));
    }
    y->loading = false;
}

static void ytv_open_watch_direct(YouTubeTVApp *y, int idx) {
    if (idx < 0 || idx >= y->card_cnt) return;
    y->watch_idx = idx;
    y->watch_mode = true;
    if (y->watch_img) { g_api->free_fn(y->watch_img); y->watch_img = NULL; }
    char turl[96];
    s_copy(turl, "https://i.ytimg.com/vi/", sizeof(turl));
    s_cat(turl, y->cards[idx].vid, sizeof(turl));
    s_cat(turl, "/hqdefault.jpg", sizeof(turl));
    uint8_t *jpg = NULL; size_t jlen = 0; int st = 0; char err[48];
    if (g_api->http_get_fn(turl, &jpg, &jlen, &st, err, sizeof(err)) && jpg) {
        if (st == 200 && jlen > 100 && g_api->decode_jpg_fn) {
            int iw = 0, ih = 0;
            uint32_t *argb = g_api->decode_jpg_fn(jpg, jlen, &iw, &ih);
            if (argb && iw > 0 && ih > 0 && g_api->scale_argb_fn) {
                uint32_t *sc = g_api->scale_argb_fn(argb, iw, ih, 480, 360);
                if (sc) { g_api->free_fn(argb); argb = sc; iw = 480; ih = 360; }
            }
            y->watch_img = argb; y->watch_w = iw; y->watch_h = ih;
        }
        g_api->free_fn(jpg);
    }
}

static void ytv_load_real(YouTubeTVApp *y) {
    y->loading = true;
    y->scroll = 0;
    y->watch_mode = false;
    s_copy(y->status, "Connecting to relay ", sizeof(y->status));
    s_cat(y->status, y->relay_host, sizeof(y->status));

    char eu[128], eua[320], ep[620];
    url_enc(YTV_URL, eu, sizeof(eu));
    url_enc(SHIELD_TV_UA, eua, sizeof(eua));
    s_copy(ep, "http://", sizeof(ep));
    s_cat(ep, y->relay_host, sizeof(ep));
    s_cat(ep, "/web_open?url=", sizeof(ep));
    s_cat(ep, eu, sizeof(ep));
    s_cat(ep, "&w=928&nocache=1&ua=", sizeof(ep));
    s_cat(ep, eua, sizeof(ep));

    uint8_t *blob = NULL; size_t blen = 0; int st = 0; char err[96]; err[0] = '\0';
    if (g_api->http_get_fn(ep, &blob, &blen, &st, err, sizeof(err)) && blob) {
        if (st == 200 && ytv_parse_nweb(y, blob, blen)) {
            y->live_ok = true;
            y->direct_ok = false;
            y->stream_on = true;
            y->last_frame_ms = g_api->timer_ms_fn();
            y->fps_tick_ms = y->last_frame_ms;
            y->frame_cnt = 0;
            y->loading = false;
            s_copy(y->status, "Live: youtube.com/tv (SHIELD TV)", sizeof(y->status));
            g_api->free_fn(blob);
            return;
        }
        g_api->free_fn(blob);
    }

    /* Relay unavailable -> automatic bare-metal direct BearSSL HTTPS mode */
    ytv_search_direct(y, y->search_q);
}

static void ytv_poll_frame(YouTubeTVApp *y, int vw, int vh) {
    char ep[128];
    s_copy(ep, "http://", sizeof(ep));
    s_cat(ep, y->relay_host, sizeof(ep));
    s_cat(ep, "/web_frame?w=400", sizeof(ep));
    uint8_t *jpg = NULL; size_t jlen = 0; int st = 0; char err[64];
    if (g_api->http_get_fn(ep, &jpg, &jlen, &st, err, sizeof(err)) && jpg) {
        if (st == 200 && jlen > 100 && g_api->decode_jpg_fn) {
            int iw = 0, ih = 0;
            uint32_t *argb = g_api->decode_jpg_fn(jpg, jlen, &iw, &ih);
            if (argb) {
                uint32_t *draw_buf = argb;
                int dw = iw, dh = ih;
                if (iw > 0 && ih > 0 && vw > 0 && vh > 0 && g_api->scale_argb_fn) {
                    int sw = vw, sh = (ih * vw) / iw;
                    if (sh > vh) { sh = vh; sw = (iw * vh) / ih; }
                    if (sw > 0 && sh > 0 && (sw != iw || sh != ih)) {
                        uint32_t *sc = g_api->scale_argb_fn(argb, iw, ih, sw, sh);
                        if (sc) { g_api->free_fn(argb); draw_buf = sc; dw = sw; dh = sh; }
                    }
                }
                ytv_free_tiles(y);
                y->tiles[0].y = 0; y->tiles[0].h = dh;
                y->tiles[0].argb = draw_buf; y->tiles[0].img_w = dw; y->tiles[0].img_h = dh;
                y->tile_cnt = 1;
                y->page_w = dw; y->page_h = dh;
                y->frame_cnt++;
            }
        }
        g_api->free_fn(jpg);
    }
}

static void ytv_render(void *win, int bx, int by, int bw, int bh) {
    (void)win;
    YouTubeTVApp *y = g_ytv; if (!y) return;
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);

    int vx = bx, vy = by + 36, vw = bw, vh = bh - 36;
    y->vw = vw; y->vh = vh;

    uint64_t now = g_api->timer_ms_fn();
    if (y->live_ok && y->stream_on && (now - y->last_frame_ms >= 16ULL)) {
        y->last_frame_ms = now;
        ytv_poll_frame(y, vw, vh);
        if (g_api->audio_play_fn && (now - y->last_audio_ms >= 3900ULL)) {
            y->last_audio_ms = now;
            char aep[128];
            s_copy(aep, "http://", sizeof(aep));
            s_cat(aep, y->relay_host, sizeof(aep));
            s_cat(aep, "/web_yt_pcm?secs=4", sizeof(aep));
            uint8_t *pcm = NULL; size_t plen = 0; int ast = 0; char aerr[64];
            if (g_api->http_get_fn(aep, &pcm, &plen, &ast, aerr, sizeof(aerr)) && pcm) {
                if (ast == 200 && plen >= 1024) {
                    g_api->audio_play_fn((const int16_t *)pcm, plen / 2, 22050, 1);
                }
                g_api->free_fn(pcm);
            }
        }
        if (now - y->fps_tick_ms >= 1000ULL) {
            y->fps_disp = y->frame_cnt;
            y->frame_cnt = 0;
            y->fps_tick_ms = now;
            char nb[16];
            s_copy(y->status, "Live: youtube.com/tv (", sizeof(y->status));
            i_toa(y->fps_disp, nb, sizeof(nb)); s_cat(y->status, nb, sizeof(y->status));
            s_cat(y->status, " FPS - SHIELD TV)", sizeof(y->status));
        }
    }

    g_api->fill_rect_fn(bx, by, bw, bh, 0xFF0F0F0FU);
    g_api->fill_rect_fn(bx, by, bw, 36, 0xFF181818U);
    g_api->draw_button_fn(bx + 8,   by + 4, 64, 28, "Reload", true, mx, my);
    g_api->draw_button_fn(bx + 76,  by + 4, 48, 28, "Back",   false, mx, my);
    g_api->draw_button_fn(bx + 128, by + 4, 38, 28, "OK",     false, mx, my);
    g_api->draw_button_fn(bx + 170, by + 4, 70, 28, y->stream_on ? "Live: ON" : "Live: OFF", y->stream_on, mx, my);

    /* Search box + Go */
    g_api->fill_rrect_fn(bx + 248, by + 4, 180, 28, 4, y->focus_box == 1 ? 0xFF2A3548U : 0xFF222222U);
    g_api->draw_text_fn(F12_REG, bx + 254, by + 11, 0xFFE2E8F0U, y->search_q[0] ? y->search_q : "Search YouTube...");
    g_api->draw_button_fn(bx + 432, by + 4, 36, 28, "Go", false, mx, my);

    /* Relay IP box + Set */
    g_api->fill_rrect_fn(bx + 476, by + 4, 150, 28, 4, y->focus_box == 2 ? 0xFF2A3548U : 0xFF222222U);
    g_api->draw_text_fn(F12_REG, bx + 482, by + 11, 0xFF94A3B8U, y->relay_host);
    g_api->draw_button_fn(bx + 630, by + 4, 42, 28, "Set", false, mx, my);

    g_api->draw_text_fn(F12_REG, bx + 680, by + 11, 0xFFCBD5E1U, y->status);

    g_api->clip_push_fn(vx, vy, vw, vh);
    if (y->live_ok && y->tile_cnt > 0) {
        int wx = vx + (vw - y->page_w) / 2;
        if (wx < vx) wx = vx;
        for (int t = 0; t < y->tile_cnt; t++) {
            const YtvTile *wt = &y->tiles[t];
            int dy = vy + wt->y - y->scroll;
            if (dy + wt->img_h < vy || dy > vy + vh) continue;
            if (wt->argb) g_api->draw_argb_fn(wx, dy, wt->img_w, wt->img_h, wt->argb);
        }
    } else if (y->direct_ok && y->watch_mode && y->watch_idx >= 0 && y->watch_idx < y->card_cnt) {
        const YtvCard *c = &y->cards[y->watch_idx];
        int ix = vx + (vw - (y->watch_w > 0 ? y->watch_w : 480)) / 2;
        if (y->watch_img) g_api->draw_argb_fn(ix, vy + 20, y->watch_w, y->watch_h, y->watch_img);
        g_api->draw_text_fn(F14_BLD, vx + 24, vy + 400, 0xFFFFFFFFU, c->title);
        g_api->draw_text_fn(F12_REG, vx + 24, vy + 424, 0xFF94A3B8U, "Bare-Metal HTTPS Mode: H.264/AAC playback requires a LAN Relay IP:8095 in the box above.");
    } else if (y->direct_ok && y->card_cnt > 0) {
        /* YouTube TV-style Left Navigation Rail */
        static const char *NAV_LBL[5] = { "Home", "Music", "Gaming", "News", "Search" };
        int rw = 84;
        g_api->fill_rect_fn(vx, vy, rw, vh, 0xFF141414U);
        for (int n = 0; n < 5; n++) {
            int ny = vy + 18 + n * 48;
            bool act = (y->nav_idx == n);
            g_api->fill_rrect_fn(vx + 8, ny, rw - 16, 36, 18, act ? 0xFFF1F5F9U : 0xFF1E1E1EU);
            g_api->draw_text_fn(F12_BLD, vx + 18, ny + 11, act ? 0xFF0F0F0FU : 0xFFCBD5E1U, NAV_LBL[n]);
        }
        /* Hero Featured Card + 16:9 Shelf */
        int gx = vx + rw + 16, gw = vw - rw - 32;
        if (y->card_cnt > 0) {
            const YtvCard *h = &y->cards[0];
            int hy = vy + 14 - y->scroll;
            g_api->fill_rrect_fn(gx, hy, gw, 148, 10, 0xFF1B1B1BU);
            if (h->thumb) g_api->draw_argb_fn(gx + 12, hy + 15, h->tw, h->th, h->thumb);
            g_api->draw_text_fn(F14_BLD, gx + 236, hy + 24, 0xFFFFFFFFU, h->title);
            g_api->draw_text_fn(F12_REG, gx + 236, hy + 52, 0xFF94A3B8U, h->vid);
            g_api->fill_rrect_fn(gx + 236, hy + 86, 118, 32, 16, 0xFFDC2626U);
            g_api->draw_text_fn(F12_BLD, gx + 258, hy + 95, 0xFFFFFFFFU, "Open Video");
        }
        int cols = gw >= 720 ? 3 : 2;
        int cw = 224, ch = 178, gap = 14;
        int y0 = vy + 176;
        for (int i = 1; i < y->card_cnt; i++) {
            int idx = i - 1;
            int col = idx % cols, row = idx / cols;
            int cx = gx + col * (cw + gap), cy = y0 + row * (ch + gap) - y->scroll;
            if (cy + ch < vy || cy > vy + vh) continue;
            g_api->fill_rrect_fn(cx, cy, cw, ch, 8, 0xFF1E1E1EU);
            if (y->cards[i].thumb) g_api->draw_argb_fn(cx + 7, cy + 7, y->cards[i].tw, y->cards[i].th, y->cards[i].thumb);
            char lbl[34]; s_copy(lbl, y->cards[i].title, sizeof(lbl));
            g_api->draw_text_fn(F12_REG, cx + 8, cy + 134, 0xFFF1F5F9U, lbl);
            g_api->draw_text_fn(F12_REG, cx + 8, cy + 154, 0xFF64748BU, y->cards[i].vid);
        }
    } else {
        g_api->draw_text_fn(F14_BLD, bx + 20, vy + 24, 0xFFFFFFFFU, "https://www.youtube.com/tv");
        g_api->draw_text_fn(F12_REG, bx + 20, vy + 50, 0xFF94A3B8U, y->status);
    }
    g_api->clip_pop_fn();
}

static void ytv_send_key(YouTubeTVApp *y, const char *key) {
    char ep[200];
    s_copy(ep, "http://", sizeof(ep));
    s_cat(ep, y->relay_host, sizeof(ep));
    s_cat(ep, "/web_key?key=", sizeof(ep));
    s_cat(ep, key, sizeof(ep));
    s_cat(ep, "&w=928", sizeof(ep));
    uint8_t *blob = NULL; size_t blen = 0; int st = 0; char err[64];
    if (g_api->http_get_fn(ep, &blob, &blen, &st, err, sizeof(err)) && blob) {
        if (st == 200) ytv_parse_nweb(y, blob, blen);
        g_api->free_fn(blob);
    }
}

static void ytv_edit_box(char *buf, size_t max, const NovaEvent *ev) {
    size_t l = s_len(buf);
    if (ev->ch == '\b') {
        if (l > 0) buf[l - 1] = '\0';
    } else if (ev->ch >= 0x20 && ev->ch < 0x7F && l + 1 < max) {
        buf[l] = (char)ev->ch;
        buf[l + 1] = '\0';
    }
}

static void ytv_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bw;
    YouTubeTVApp *y = g_ytv; if (!y) return;
    if (ev->type == EV_KEY_DOWN) {
        if (y->focus_box == 1) {
            if (ev->ch == '\n' || ev->ch == '\r') { ytv_search_direct(y, y->search_q); return; }
            ytv_edit_box(y->search_q, sizeof(y->search_q), ev);
            return;
        }
        if (y->focus_box == 2) {
            if (ev->ch == '\n' || ev->ch == '\r') { ytv_save_relay_cfg(y); ytv_load_real(y); return; }
            ytv_edit_box(y->relay_host, sizeof(y->relay_host), ev);
            return;
        }
        if (y->live_ok) {
            if (ev->ch == '\n' || ev->ch == '\r') { ytv_send_key(y, "Enter"); return; }
            if (ev->ch == 27 || ev->ch == '\b') { ytv_send_key(y, "Escape"); return; }
            if (ev->scancode == 0x48) { ytv_send_key(y, "ArrowUp"); return; }
            if (ev->scancode == 0x50) { ytv_send_key(y, "ArrowDown"); return; }
            if (ev->scancode == 0x4B) { ytv_send_key(y, "ArrowLeft"); return; }
            if (ev->scancode == 0x4D) { ytv_send_key(y, "ArrowRight"); return; }
        }
        return;
    }
    if (ev->type == EV_MOUSE_WHEEL) {
        y->scroll -= ev->wheel * 48;
        if (y->scroll < 0) y->scroll = 0;
        if (y->page_h > bh - 36 && y->scroll > y->page_h - (bh - 36)) y->scroll = y->page_h - (bh - 36);
        return;
    }
    if (ev->type == EV_MOUSE_DOWN && ev->btn == 1) {
        y->focus_box = 0;
        if (pt_in(ev->mx, ev->my, bx + 8, by + 4, 64, 28)) { ytv_load_real(y); return; }
        if (pt_in(ev->mx, ev->my, bx + 76, by + 4, 48, 28)) {
            if (y->watch_mode) { y->watch_mode = false; return; }
            if (y->live_ok) ytv_send_key(y, "Escape");
            return;
        }
        if (pt_in(ev->mx, ev->my, bx + 128, by + 4, 38, 28) && y->live_ok) { ytv_send_key(y, "Enter"); return; }
        if (pt_in(ev->mx, ev->my, bx + 170, by + 4, 70, 28) && y->live_ok) { y->stream_on = !y->stream_on; return; }
        if (pt_in(ev->mx, ev->my, bx + 248, by + 4, 180, 28)) { y->focus_box = 1; return; }
        if (pt_in(ev->mx, ev->my, bx + 432, by + 4, 36, 28)) { ytv_search_direct(y, y->search_q); return; }
        if (pt_in(ev->mx, ev->my, bx + 476, by + 4, 150, 28)) { y->focus_box = 2; return; }
        if (pt_in(ev->mx, ev->my, bx + 630, by + 4, 42, 28)) { ytv_save_relay_cfg(y); ytv_load_real(y); return; }

        if (y->live_ok && ev->my >= by + 36) {
            int wx = bx + (bw - y->page_w) / 2;
            if (wx < bx) wx = bx;
            int px = ev->mx - wx;
            int py = (ev->my - (by + 36)) + y->scroll;
            if (px >= 0 && py >= 0 && y->page_w > 0 && y->page_h > 0) {
                int rx = (px * 928) / y->page_w;
                int ry = (py * 522) / y->page_h;
                char ep[200], nb[16];
                s_copy(ep, "http://", sizeof(ep));
                s_cat(ep, y->relay_host, sizeof(ep));
                s_cat(ep, "/web_click?x=", sizeof(ep));
                i_toa(rx, nb, sizeof(nb)); s_cat(ep, nb, sizeof(ep));
                s_cat(ep, "&y=", sizeof(ep));
                i_toa(ry, nb, sizeof(nb)); s_cat(ep, nb, sizeof(ep));
                s_cat(ep, "&w=928", sizeof(ep));
                uint8_t *blob = NULL; size_t blen = 0; int st = 0; char err[64];
                if (g_api->http_get_fn(ep, &blob, &blen, &st, err, sizeof(err)) && blob) {
                    if (st == 200) ytv_parse_nweb(y, blob, blen);
                    g_api->free_fn(blob);
                }
            }
        } else if (y->direct_ok && !y->watch_mode && ev->my >= by + 36) {
            static const char *NAV_Q[4] = { "blender open movie", "trending music videos", "gaming trailers 4k", "world news live" };
            int rw = 84;
            if (ev->mx < bx + rw) {
                for (int n = 0; n < 5; n++) {
                    int ny = by + 36 + 18 + n * 48;
                    if (pt_in(ev->mx, ev->my, bx + 8, ny, rw - 16, 36)) {
                        y->nav_idx = n;
                        if (n == 4) { y->focus_box = 1; return; }
                        s_copy(y->search_q, NAV_Q[n], sizeof(y->search_q));
                        ytv_search_direct(y, y->search_q);
                        return;
                    }
                }
            }
            int gx = bx + rw + 16, gw = bw - rw - 32;
            int hy = by + 36 + 14 - y->scroll;
            if (y->card_cnt > 0 && pt_in(ev->mx, ev->my, gx, hy, gw, 148)) {
                ytv_open_watch_direct(y, 0);
                return;
            }
            int cols = gw >= 720 ? 3 : 2;
            int cw = 224, ch = 178, gap = 14;
            int y0 = by + 36 + 176;
            for (int i = 1; i < y->card_cnt; i++) {
                int idx = i - 1;
                int col = idx % cols, row = idx / cols;
                int cx = gx + col * (cw + gap), cy = y0 + row * (ch + gap) - y->scroll;
                if (pt_in(ev->mx, ev->my, cx, cy, cw, ch)) {
                    ytv_open_watch_direct(y, i);
                    return;
                }
            }
        }
    }
}

static void ytv_close(void *win) {
    (void)win;
    if (g_ytv) {
        ytv_free_tiles(g_ytv);
        ytv_free_cards(g_ytv);
        g_api->free_fn(g_ytv);
        g_ytv = NULL;
    }
}

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_ytv = (YouTubeTVApp *)api->malloc_fn(sizeof(YouTubeTVApp));
    m_set(g_ytv, 0, sizeof(YouTubeTVApp));
    s_copy(g_ytv->search_q, "blender open movie", sizeof(g_ytv->search_q));
    ytv_load_relay_cfg(g_ytv);
    ytv_load_real(g_ytv);
    api->win_create_fn("youtubetv", "YouTube TV (youtube.com/tv)", 980, 620, g_ytv, ytv_render, ytv_ev, ytv_close);
}
