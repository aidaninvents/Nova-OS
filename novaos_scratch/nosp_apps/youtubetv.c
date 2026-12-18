#include "nosp_sdk.h"

#define SHIELD_TV_UA "Mozilla/5.0 (Linux; Android; SHIELD Android TV) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/118.0.5993.70 Safari/537.36"
#define YTV_URL      "https://www.youtube.com/tv"
#define YTV_MAX_TILES 12

typedef struct {
    int       y, h;
    uint32_t *argb;
    int       img_w, img_h;
} YtvTile;

typedef struct {
    bool     live_ok;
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
    int      http_status;
    size_t   raw_bytes;
    char     status[160];
    char     raw_preview[1024];
} YouTubeTVApp;

static YouTubeTVApp *g_ytv = NULL;

static void ytv_free_tiles(YouTubeTVApp *y) {
    for (int i = 0; i < y->tile_cnt; i++) {
        if (y->tiles[i].argb) { g_api->free_fn(y->tiles[i].argb); y->tiles[i].argb = NULL; }
    }
    y->tile_cnt = 0;
}

static uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void url_enc(const char *s, char *out, size_t max) {
    static const char hex[] = "0123456789ABCDEF";
    size_t k = 0;
    for (size_t i = 0; s[i] && k + 4 < max; i++) {
        unsigned char c = (unsigned char)s[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            out[k++] = (char)c;
        } else {
            out[k++] = '%';
            out[k++] = hex[(c >> 4) & 0xF];
            out[k++] = hex[c & 0xF];
        }
    }
    out[k] = '\0';
}

static uint16_t rd_le16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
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

static void ytv_load_real(YouTubeTVApp *y) {
    y->loading = true;
    y->scroll = 0;
    s_copy(y->status, "Loading https://www.youtube.com/tv (SHIELD Android TV UA)...", sizeof(y->status));

    char eu[128], eua[320], ep[560];
    url_enc(YTV_URL, eu, sizeof(eu));
    url_enc(SHIELD_TV_UA, eua, sizeof(eua));
    s_copy(ep, "http://10.0.2.2:8095/web_open?url=", sizeof(ep));
    s_cat(ep, eu, sizeof(ep));
    s_cat(ep, "&w=928&nocache=1&ua=", sizeof(ep));
    s_cat(ep, eua, sizeof(ep));

    uint8_t *blob = NULL; size_t blen = 0; int st = 0; char err[96]; err[0] = '\0';
    if (g_api->http_get_fn(ep, &blob, &blen, &st, err, sizeof(err)) && blob) {
        if (st == 200 && ytv_parse_nweb(y, blob, blen)) {
            y->live_ok = true;
            y->stream_on = true;
            y->last_frame_ms = g_api->timer_ms_fn();
            y->fps_tick_ms = y->last_frame_ms;
            y->frame_cnt = 0;
            y->http_status = 200;
            y->loading = false;
            s_copy(y->status, "Live: https://www.youtube.com/tv (SHIELD Android TV)", sizeof(y->status));
            g_api->free_fn(blob);
            return;
        }
        g_api->free_fn(blob);
    }

    /* Direct BearSSL HTTPS fetch if no host relay is running */
    y->live_ok = false;
    uint8_t *raw = NULL; size_t rlen = 0; st = 0; err[0] = '\0';
    if (g_api->http_get_fn(YTV_URL, &raw, &rlen, &st, err, sizeof(err)) && raw) {
        y->http_status = st;
        y->raw_bytes = rlen;
        size_t copy_n = rlen < sizeof(y->raw_preview) - 1 ? rlen : sizeof(y->raw_preview) - 1;
        for (size_t i = 0; i < copy_n; i++) {
            unsigned char c = raw[i];
            y->raw_preview[i] = (c >= 0x20 && c < 0x7F) || c == '\n' ? (char)c : ' ';
        }
        y->raw_preview[copy_n] = '\0';
        g_api->free_fn(raw);
        char nb[16];
        s_copy(y->status, "Direct HTTPS HTTP ", sizeof(y->status));
        i_toa(st, nb, sizeof(nb)); s_cat(y->status, nb, sizeof(y->status));
        s_cat(y->status, " (", sizeof(y->status));
        i_toa((int64_t)(rlen / 1024), nb, sizeof(nb)); s_cat(y->status, nb, sizeof(y->status));
        s_cat(y->status, " KB) - Full TV SPA requires JS/WebGL engine (10.0.2.2:8095)", sizeof(y->status));
    } else {
        s_copy(y->status, err[0] ? err : "Failed to reach https://www.youtube.com/tv", sizeof(y->status));
        if (raw) g_api->free_fn(raw);
    }
    y->loading = false;
}

static void ytv_poll_frame(YouTubeTVApp *y, int vw, int vh) {
    uint8_t *jpg = NULL; size_t jlen = 0; int st = 0; char err[64];
    if (g_api->http_get_fn("http://10.0.2.2:8095/web_frame?w=400", &jpg, &jlen, &st, err, sizeof(err)) && jpg) {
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
            uint8_t *pcm = NULL; size_t plen = 0; int ast = 0; char aerr[64];
            if (g_api->http_get_fn("http://10.0.2.2:8095/web_yt_pcm?secs=4", &pcm, &plen, &ast, aerr, sizeof(aerr)) && pcm) {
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
    /* Minimal top bar: Reload + D-Pad remote keys + Live Stream toggle + status */
    g_api->fill_rect_fn(bx, by, bw, 36, 0xFF181818U);
    g_api->draw_button_fn(bx + 8,   by + 4, 68, 28, "Reload", true, mx, my);
    g_api->draw_button_fn(bx + 82,  by + 4, 52, 28, "Back",   false, mx, my);
    g_api->draw_button_fn(bx + 138, by + 4, 44, 28, "OK",     false, mx, my);
    g_api->draw_button_fn(bx + 188, by + 4, 76, 28, y->stream_on ? "Live: ON" : "Live: OFF", y->stream_on, mx, my);
    g_api->draw_text_fn(F12_REG, bx + 272, by + 11, 0xFFE2E8F0U, y->status);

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
    } else {
        g_api->draw_text_fn(F14_BLD, bx + 20, vy + 24, 0xFFFFFFFFU, "https://www.youtube.com/tv");
        g_api->draw_text_fn(F12_REG, bx + 20, vy + 50, 0xFF94A3B8U, y->status);
        g_api->draw_text_fn(F12_REG, bx + 20, vy + 74, 0xFF64748BU, "User-Agent: " SHIELD_TV_UA);
    }
    g_api->clip_pop_fn();
}

static void ytv_send_key(YouTubeTVApp *y, const char *key) {
    char ep[160];
    s_copy(ep, "http://10.0.2.2:8095/web_key?key=", sizeof(ep));
    s_cat(ep, key, sizeof(ep));
    s_cat(ep, "&w=928", sizeof(ep));
    uint8_t *blob = NULL; size_t blen = 0; int st = 0; char err[64];
    if (g_api->http_get_fn(ep, &blob, &blen, &st, err, sizeof(err)) && blob) {
        if (st == 200) ytv_parse_nweb(y, blob, blen);
        g_api->free_fn(blob);
    }
}

static void ytv_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win;
    YouTubeTVApp *y = g_ytv; if (!y) return;
    if (ev->type == EV_KEY_DOWN && y->live_ok) {
        if (ev->ch == '\n' || ev->ch == '\r') { ytv_send_key(y, "Enter"); return; }
        if (ev->ch == 27 || ev->ch == '\b') { ytv_send_key(y, "Escape"); return; }
        if (ev->scancode == 0x48) { ytv_send_key(y, "ArrowUp"); return; }
        if (ev->scancode == 0x50) { ytv_send_key(y, "ArrowDown"); return; }
        if (ev->scancode == 0x4B) { ytv_send_key(y, "ArrowLeft"); return; }
        if (ev->scancode == 0x4D) { ytv_send_key(y, "ArrowRight"); return; }
        return;
    }
    if (ev->type == EV_MOUSE_WHEEL) {
        y->scroll -= ev->wheel * 48;
        if (y->scroll < 0) y->scroll = 0;
        if (y->page_h > bh - 36 && y->scroll > y->page_h - (bh - 36)) y->scroll = y->page_h - (bh - 36);
        return;
    }
    if (ev->type == EV_MOUSE_DOWN && ev->btn == 1) {
        if (pt_in(ev->mx, ev->my, bx + 8, by + 4, 68, 28)) {
            ytv_load_real(y);
            return;
        }
        if (pt_in(ev->mx, ev->my, bx + 82, by + 4, 52, 28) && y->live_ok) {
            ytv_send_key(y, "Escape");
            return;
        }
        if (pt_in(ev->mx, ev->my, bx + 138, by + 4, 44, 28) && y->live_ok) {
            ytv_send_key(y, "Enter");
            return;
        }
        if (pt_in(ev->mx, ev->my, bx + 188, by + 4, 76, 28) && y->live_ok) {
            y->stream_on = !y->stream_on;
            return;
        }
        if (y->live_ok && ev->my >= by + 36) {
            int wx = bx + (bw - y->page_w) / 2;
            if (wx < bx) wx = bx;
            int px = ev->mx - wx;
            int py = (ev->my - (by + 36)) + y->scroll;
            if (px >= 0 && py >= 0 && y->page_w > 0 && y->page_h > 0) {
                int rx = (px * 928) / y->page_w;
                int ry = (py * 522) / y->page_h;
                char ep[160], nb[16];
                s_copy(ep, "http://10.0.2.2:8095/web_click?x=", sizeof(ep));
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
        }
    }
}

static void ytv_close(void *win) {
    (void)win;
    if (g_ytv) {
        ytv_free_tiles(g_ytv);
        g_api->free_fn(g_ytv);
        g_ytv = NULL;
    }
}

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_ytv = (YouTubeTVApp *)api->malloc_fn(sizeof(YouTubeTVApp));
    m_set(g_ytv, 0, sizeof(YouTubeTVApp));
    ytv_load_real(g_ytv);
    api->win_create_fn("youtubetv", "YouTube TV (youtube.com/tv)", 940, 600, g_ytv, ytv_render, ytv_ev, ytv_close);
}
