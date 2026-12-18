#include "nosp_sdk.h"

/* ============================================================================
 * Nova Chrome 131 (.NOSP PIE ELF64)
 *   1. Full-Video Higher-Resolution YouTube Player (20 FPS, up to 720x405 HD):
 *        - Streams EVERY frame & synchronized 22050 Hz PCM audio slice of ANY
 *          YouTube video seamlessly in sliding chunks via relay (10.0.2.2:8095),
 *          with full-duration seek bar & BearSSL TLS standalone fallback.
 *   2. Real Arbitrary Website Browser Engine:
 *        - Live Chromium/Edge CDP tile renderer (NWEB) with exact CSS X/Y layout,
 *          clickable elements, interactive form inputs & JavaScript support.
 *        - Native HTML/CSS box+inline layout engine (real x, y, w, h, centered
 *          blocks, horizontal nav/table rows, interactive <form> inputs).
 * ============================================================================ */

#define MAX_DOM         256
#define MAX_YT_VIDS      16
#define MAX_FRAMES      100
#define YT_BATCH_FRAMES  60
#define MAX_WEB_TILES    12
#define MAX_WEB_HITS    120

typedef struct {
    char url[320];
    char title[48];
    int  scroll;
} ChromeTab;

typedef struct {
    int       kind;
    char      text[192];
    char      href[256];
    char      extra[96];     /* channel / meta / placeholder / form_name */
    char      action[160];   /* form action URL */
    char      val[128];      /* live input value */
    char      elem_id[48];   /* DOM element id="..." for JS getElementById */
    char      onclick_js[160]; /* inline onclick="..." JS handler */
    uint32_t *argb;
    int       img_w, img_h;
    int       x, y, w, h;    /* genuine computed layout box relative to doc top-left */
    uint8_t   align;         /* 0=left, 1=center, 2=right */
    uint8_t   inline_grp;    /* >0 places consecutive items horizontally across X */
    bool      focused;
    uint32_t  fg, bg;
    int       col;
} DomNode;

typedef struct {
    char      video_id[20];
    char      title[120];
    char      channel[64];
    char      meta[64];
    uint32_t *thumb;
    int       tw, th;
} YtVideo;

typedef struct {
    int       y, h;
    uint32_t *argb;
    int       img_w, img_h;
} WebTile;

typedef struct {
    int     x, y, w, h;
    uint8_t kind;            /* 1=link, 2=input, 3=button */
    char    label[84];
    char    href[240];
} WebHit;

typedef struct {
    bool    active;
    int     page_w;
    int     page_h;
    WebTile tiles[MAX_WEB_TILES];
    int     tile_cnt;
    WebHit  hits[MAX_WEB_HITS];
    int     hit_cnt;
    bool    active_is_input;
    char    active_val[128];
} WebPage;

enum DomKind {
    DOM_H1 = 1,
    DOM_H2,
    DOM_P,
    DOM_LINK,
    DOM_IMG,
    DOM_INPUT,
    DOM_BUTTON,
    DOM_HR,
    DOM_YT_HERO,
    DOM_YT_SEARCH_BAR,
    DOM_YT_CARD,
    DOM_YT_PLAYER
};

typedef struct {
    bool      active;
    char      video_id[20];
    char      title[128];
    char      channel[64];
    char      views[48];
    char      desc[384];
    bool      playing;
    bool      muted;
    bool      relay_mode;
    bool      hq_mode;       /* true = 720x405 HD, false = 640x360 */
    uint32_t *frames[MAX_FRAMES];
    int       fw[MAX_FRAMES], fh[MAX_FRAMES];
    int       frame_cnt;
    int       cur_frame;
    uint64_t  last_tick_ms;
    uint64_t  frame_tick_ms;
    uint64_t  audio_tick_ms;
    int       play_sec;
    int       dur_sec;
    int       batch_start;
    int       total_vframes;
    int       fps;
    bool      relay_avail;
    uint32_t *scaled_cache;
    int       cached_frame;
    int       cached_w;
    int       cached_h;
    int16_t  *pcm_buf;
    size_t    pcm_frames;
    int       pcm_secs;
} YtPlayer;

typedef struct {
    char     url[320];
    int      url_len;
    bool     url_focus;
    char     page_search[128];
    int      page_search_len;
    bool     page_search_focus;
    char     title[96];
    char     status[192];
    int      http_status;
    int      scroll;
    int      doc_height;
    bool     loading;
    int      load_pct;
    uint64_t load_bar_until;
    char     load_stage[64];
    bool     show_dom_mode;
    bool     nav_push_hist;
    uint8_t  nav_phase;      /* 0=idle, 1=paint 20% & fetch, 2=paint 70% & layout */
    uint8_t *staged_raw;
    size_t   staged_rlen;
    int      staged_http;
    bool     is_youtube;
    bool     use_live_web;
    bool     js_enabled;
    void    *js_ctx;
    int      js_exec_cnt;
    char     js_log[384];
    char     ext_scripts[4][240];
    int      ext_script_cnt;
    DomNode  dom[MAX_DOM];
    int      dom_cnt;
    int      focus_dom_idx;
    YtVideo  yt_vids[MAX_YT_VIDS];
    int      yt_cnt;
    YtPlayer player;
    WebPage  web;
    bool     lh_active;
    char     hist[8][320];
    int      hist_cnt;
    char     fwd_hist[8][320];
    int      fwd_cnt;
    char     pending_nav[320];
    int      defer_cnt;
    uint64_t nav_poll_ms;
    bool     menu_open;
    bool     devtools_open;
    bool     disable_cache;
    int      throttle_mode; /* 0=No throttling, 1=Fast 3G, 2=Slow 3G */
    bool     ua_custom;
    char     custom_ua[220];
    ChromeTab tabs[4];
    int      tab_cnt;
    int      active_tab;
    bool     console_open;
    char     console_cmd[160];
    bool     console_focus;
    bool     find_open;
    char     find_q[64];
    bool     find_focus;
    char     last_html[4096];
    int      search_engine; /* 0=Google, 1=DuckDuckGo, 2=Bing, 3=Brave */
} ChromeApp;

static const char * const SE_NAMES[4]  = { "Google", "DuckDuckGo", "Bing", "Brave" };
static const char * const SE_HOMES[4]  = { "https://www.google.com/", "https://duckduckgo.com/", "https://www.bing.com/", "https://search.brave.com/" };
static const char * const SE_SEARCH[4] = { "https://www.google.com/search?q=", "https://duckduckgo.com/?q=", "https://www.bing.com/search?q=", "https://search.brave.com/search?q=" };

static void chrome_load_se_cfg(ChromeApp *app) {
    app->search_engine = 0;
    if (!g_api || !g_api->vfs_read_fn) return;
    uint8_t *d = NULL; size_t sz = 0;
    if (g_api->vfs_read_fn("C:\\SYSTEM\\CHROME_SE.TXT", &d, &sz) && d) {
        if (sz > 0 && d[0] >= '0' && d[0] <= '3') app->search_engine = d[0] - '0';
        g_api->free_fn(d);
    }
}

static void chrome_cycle_se(ChromeApp *app) {
    app->search_engine = (app->search_engine + 1) % 4;
    if (g_api && g_api->vfs_write_fn) {
        char c = (char)('0' + app->search_engine);
        g_api->vfs_write_fn("C:\\SYSTEM\\CHROME_SE.TXT", &c, 1);
    }
    s_copy(app->status, "Search Engine: ", sizeof(app->status));
    s_cat(app->status, SE_NAMES[app->search_engine], sizeof(app->status));
}

static void chrome_navigate(ChromeApp *app, const char *target, bool push_hist);

static void chrome_tab_sync_cur(ChromeApp *app) {
    if (!app || app->active_tab < 0 || app->active_tab >= app->tab_cnt) return;
    s_copy(app->tabs[app->active_tab].url, app->url, sizeof(app->tabs[app->active_tab].url));
    s_copy(app->tabs[app->active_tab].title, app->title[0] ? app->title : "New Tab", sizeof(app->tabs[app->active_tab].title));
    app->tabs[app->active_tab].scroll = app->scroll;
}

static void chrome_tab_switch(ChromeApp *app, int idx) {
    if (!app || idx < 0 || idx >= app->tab_cnt || idx == app->active_tab) return;
    chrome_tab_sync_cur(app);
    app->active_tab = idx;
    chrome_navigate(app, app->tabs[idx].url, false);
}

static void chrome_tab_new(ChromeApp *app, const char *url) {
    if (!app || app->tab_cnt >= 4) return;
    chrome_tab_sync_cur(app);
    int idx = app->tab_cnt++;
    s_copy(app->tabs[idx].url, (url && *url) ? url : "chrome://newtab", sizeof(app->tabs[idx].url));
    s_copy(app->tabs[idx].title, "New Tab", sizeof(app->tabs[idx].title));
    app->tabs[idx].scroll = 0;
    app->active_tab = idx;
    chrome_navigate(app, app->tabs[idx].url, false);
}

static void chrome_tab_close(ChromeApp *app, int idx) {
    if (!app || app->tab_cnt <= 1 || idx < 0 || idx >= app->tab_cnt) return;
    for (int i = idx; i + 1 < app->tab_cnt; i++) app->tabs[i] = app->tabs[i + 1];
    app->tab_cnt--;
    if (app->active_tab >= app->tab_cnt) app->active_tab = app->tab_cnt - 1;
    chrome_navigate(app, app->tabs[app->active_tab].url, false);
}

static void chrome_bookmark_save(ChromeApp *app) {
    if (!app || !g_api || !g_api->vfs_write_fn) return;
    uint8_t *old = NULL; size_t osz = 0;
    char buf[1024]; buf[0] = '\0';
    if (g_api->vfs_read_fn && g_api->vfs_read_fn("C:\\SYSTEM\\CHROME_BM.TXT", &old, &osz) && old) {
        size_t cp = osz < 800 ? osz : 800;
        m_cpy(buf, old, cp); buf[cp] = '\0';
        g_api->free_fn(old);
    }
    s_cat(buf, app->title[0] ? app->title : "Page", sizeof(buf));
    s_cat(buf, "|", sizeof(buf));
    s_cat(buf, app->url, sizeof(buf));
    s_cat(buf, "\n", sizeof(buf));
    g_api->vfs_write_fn("C:\\SYSTEM\\CHROME_BM.TXT", buf, s_len(buf));
    s_copy(app->status, "Bookmarked to C:\\SYSTEM\\CHROME_BM.TXT", sizeof(app->status));
}

/* ---------- Minimal libc-free helpers (0 external symbols) ---------- */
static char ch_lo(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }

static bool s_starts_ci(const char *s, const char *p) {
    while (*p) {
        if (!*s || ch_lo(*s) != ch_lo(*p)) return false;
        s++; p++;
    }
    return true;
}

static const char *s_find(const char *hay, const char *ndl) {
    if (!hay || !ndl || !*ndl) return hay;
    for (; *hay; hay++) {
        const char *a = hay, *b = ndl;
        while (*a && *b && *a == *b) { a++; b++; }
        if (!*b) return hay;
    }
    return NULL;
}

static const char *s_find_ci(const char *hay, const char *ndl) {
    if (!hay || !ndl || !*ndl) return hay;
    for (; *hay; hay++) {
        const char *a = hay, *b = ndl;
        while (*a && *b && ch_lo(*a) == ch_lo(*b)) { a++; b++; }
        if (!*b) return hay;
    }
    return NULL;
}

static uint32_t rd_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static int32_t rd_i32_le(const uint8_t *p) { return (int32_t)rd_u32_le(p); }
static uint16_t rd_u16_le(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }

static void url_encode(const char *src, char *dst, size_t max) {
    static const char hex[] = "0123456789ABCDEF";
    size_t j = 0;
    for (size_t i = 0; src[i] && j + 4 < max; i++) {
        unsigned char c = (unsigned char)src[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.') {
            dst[j++] = (char)c;
        } else if (c == ' ') {
            dst[j++] = '+';
        } else {
            dst[j++] = '%';
            dst[j++] = hex[(c >> 4) & 0xF];
            dst[j++] = hex[c & 0xF];
        }
    }
    dst[j] = '\0';
}

static void unescape_entities(const char *src, char *dst, size_t max) {
    size_t j = 0;
    for (size_t i = 0; src[i] && j + 1 < max; ) {
        if (src[i] == '&') {
            if (s_starts_ci(src + i, "&amp;")) { dst[j++] = '&'; i += 5; continue; }
            if (s_starts_ci(src + i, "&lt;")) { dst[j++] = '<'; i += 4; continue; }
            if (s_starts_ci(src + i, "&gt;")) { dst[j++] = '>'; i += 4; continue; }
            if (s_starts_ci(src + i, "&quot;")) { dst[j++] = '"'; i += 6; continue; }
            if (s_starts_ci(src + i, "&#39;") || s_starts_ci(src + i, "&apos;")) {
                dst[j++] = '\''; i += (src[i + 1] == '#') ? 5 : 6; continue;
            }
            if (s_starts_ci(src + i, "&nbsp;")) { dst[j++] = ' '; i += 6; continue; }
        }
        if (src[i] == '\\' && src[i + 1] == 'u') {
            if (src[i + 2] == '0' && src[i + 3] == '0' && src[i + 4] == '2' && src[i + 5] == '6') {
                dst[j++] = '&'; i += 6; continue;
            }
        }
        char c = src[i++];
        if (c == '\r' || c == '\n' || c == '\t') c = ' ';
        if (c == ' ' && j > 0 && dst[j - 1] == ' ') continue;
        dst[j++] = c;
    }
    while (j > 0 && dst[j - 1] == ' ') j--;
    dst[j] = '\0';
}

static void extract_origin(const char *url, char *origin, size_t max) {
    origin[0] = '\0';
    const char *sl = s_find(url, "://");
    if (!sl) return;
    const char *p = sl + 3;
    while (*p && *p != '/' && *p != '?') p++;
    size_t l = (size_t)(p - url);
    if (l >= max) l = max - 1;
    m_cpy(origin, url, l);
    origin[l] = '\0';
}

static void resolve_url(const char *base, const char *ref, char *out, size_t max) {
    if (!ref || !*ref) { s_copy(out, base, max); return; }
    if (s_starts_ci(ref, "http://") || s_starts_ci(ref, "https://")) {
        s_copy(out, ref, max);
        return;
    }
    if (ref[0] == '/' && ref[1] == '/') {
        s_copy(out, "https:", max);
        s_cat(out, ref, max);
        return;
    }
    char origin[160];
    extract_origin(base, origin, sizeof(origin));
    if (!origin[0]) { s_copy(out, ref, max); return; }
    if (ref[0] == '/') {
        s_copy(out, origin, max);
        s_cat(out, ref, max);
        return;
    }
    s_copy(out, base, max);
    size_t bl = s_len(out);
    while (bl > 0 && out[bl - 1] != '/') bl--;
    if (bl > 8) out[bl] = '\0';
    else { s_copy(out, origin, max); s_cat(out, "/", max); }
    s_cat(out, ref, max);
}

/* ---------- JPEG Download + Hardware Scaling ---------- */
static uint32_t *fetch_and_scale_jpg(const char *url, int target_w, int target_h, int *ow, int *oh) {
    if (!url || !*url || !g_api->decode_jpg_fn || !g_api->scale_argb_fn) return NULL;
    uint8_t *raw = NULL; size_t rlen = 0; int st = 0; char err[64] = {0};
    if (!g_api->http_get_fn(url, &raw, &rlen, &st, err, sizeof(err)) || !raw || rlen < 16) {
        if (raw) g_api->free_fn(raw);
        return NULL;
    }
    int sw = 0, sh = 0;
    uint32_t *dec = g_api->decode_jpg_fn(raw, rlen, &sw, &sh);
    g_api->free_fn(raw);
    if (!dec || sw <= 0 || sh <= 0) return NULL;

    int dw = target_w, dh = target_h;
    if (dw <= 0 && dh <= 0) { dw = sw; dh = sh; }
    else if (dh <= 0) { dh = (sh * dw) / sw; if (dh < 1) dh = 1; }
    if (dw == sw && dh == sh) {
        *ow = sw; *oh = sh;
        return dec;
    }
    uint32_t *scaled = g_api->scale_argb_fn(dec, sw, sh, dw, dh);
    g_api->free_fn(dec);
    if (!scaled) return NULL;
    *ow = dw; *oh = dh;
    return scaled;
}

static void clear_player_frames(ChromeApp *app) {
    for (int i = 0; i < MAX_FRAMES; i++) {
        if (app->player.frames[i]) {
            g_api->free_fn(app->player.frames[i]);
            app->player.frames[i] = NULL;
        }
        app->player.fw[i] = 0;
        app->player.fh[i] = 0;
    }
    if (app->player.scaled_cache) {
        g_api->free_fn(app->player.scaled_cache);
        app->player.scaled_cache = NULL;
    }
    app->player.cached_frame = -1;
    app->player.cached_w = 0;
    app->player.cached_h = 0;
    app->player.frame_cnt = 0;
    app->player.cur_frame = 0;
}

static void clear_web_page(ChromeApp *app) {
    for (int i = 0; i < MAX_WEB_TILES; i++) {
        if (app->web.tiles[i].argb) {
            g_api->free_fn(app->web.tiles[i].argb);
            app->web.tiles[i].argb = NULL;
        }
    }
    m_set(&app->web, 0, sizeof(app->web));
}

static void clear_dom(ChromeApp *app) {
    for (int i = 0; i < app->dom_cnt; i++) {
        if (app->dom[i].argb) {
            g_api->free_fn(app->dom[i].argb);
            app->dom[i].argb = NULL;
        }
    }
    for (int i = 0; i < app->yt_cnt; i++) {
        if (app->yt_vids[i].thumb) {
            g_api->free_fn(app->yt_vids[i].thumb);
            app->yt_vids[i].thumb = NULL;
        }
    }
    clear_player_frames(app);
    clear_web_page(app);
    app->lh_active = false;
    m_set(app->dom, 0, sizeof(app->dom));
    m_set(app->yt_vids, 0, sizeof(app->yt_vids));
    app->dom_cnt = 0;
    app->yt_cnt = 0;
    app->focus_dom_idx = -1;
    app->player.active = false;
    app->player.playing = false;
    app->scroll = 0;
}

static int add_dom(ChromeApp *app, int kind, const char *text, const char *href, const char *extra, int col) {
    if (app->dom_cnt >= MAX_DOM) return -1;
    int idx = app->dom_cnt++;
    DomNode *dn = &app->dom[idx];
    m_set(dn, 0, sizeof(*dn));
    dn->kind = kind;
    if (text) s_copy(dn->text, text, sizeof(dn->text));
    if (href) s_copy(dn->href, href, sizeof(dn->href));
    if (extra) s_copy(dn->extra, extra, sizeof(dn->extra));
    dn->col = col;
    return idx;
}

/* ---------- Live Web Engine (NWEB over 10.0.2.2:8095 Chromium CDP) ---------- */
static bool web_parse_nweb(ChromeApp *app, const uint8_t *blob, size_t blen) {
    if (!g_api->decode_jpg_fn || !blob || blen < 32 ||
        blob[0] != 'N' || blob[1] != 'W' || blob[2] != 'E' || blob[3] != 'B') {
        return false;
    }
    uint32_t pw = rd_u32_le(blob + 4);
    uint32_t ph = rd_u32_le(blob + 8);
    uint32_t tl = rd_u32_le(blob + 12);
    uint32_t ul = rd_u32_le(blob + 16);
    uint16_t inp = rd_u16_le(blob + 20);
    uint32_t avl = rd_u32_le(blob + 24);
    size_t pos = 28;
    if (pos + tl + ul + avl + 4 > blen) return false;

    clear_web_page(app);
    app->web.active = true;
    app->web.page_w = (int)pw;
    app->web.page_h = (int)ph;
    app->web.active_is_input = (inp != 0);

    size_t ctl = tl < sizeof(app->title) - 1 ? tl : sizeof(app->title) - 1;
    if (ctl > 0) { m_cpy(app->title, blob + pos, ctl); app->title[ctl] = '\0'; }
    pos += tl;

    if (ul > 0 && ul < sizeof(app->url) - 1) {
        m_cpy(app->url, blob + pos, ul);
        app->url[ul] = '\0';
        app->url_len = (int)s_len(app->url);
    }
    pos += ul;

    size_t cav = avl < sizeof(app->web.active_val) - 1 ? avl : sizeof(app->web.active_val) - 1;
    if (cav > 0) { m_cpy(app->web.active_val, blob + pos, cav); app->web.active_val[cav] = '\0'; }
    pos += avl;

    uint32_t hcnt = rd_u32_le(blob + pos); pos += 4;
    if (hcnt > MAX_WEB_HITS) hcnt = MAX_WEB_HITS;
    for (uint32_t i = 0; i < hcnt && pos + 24 <= blen; i++) {
        WebHit *wh = &app->web.hits[app->web.hit_cnt];
        wh->x = rd_i32_le(blob + pos);
        wh->y = rd_i32_le(blob + pos + 4);
        wh->w = rd_i32_le(blob + pos + 8);
        wh->h = rd_i32_le(blob + pos + 12);
        wh->kind = (uint8_t)rd_u16_le(blob + pos + 16);
        uint16_t ll = rd_u16_le(blob + pos + 18);
        uint32_t hl = rd_u32_le(blob + pos + 20);
        pos += 24;
        if (pos + ll + hl > blen) break;
        size_t cll = ll < sizeof(wh->label) - 1 ? ll : sizeof(wh->label) - 1;
        if (cll > 0) m_cpy(wh->label, blob + pos, cll);
        wh->label[cll] = '\0';
        pos += ll;
        size_t chl = hl < sizeof(wh->href) - 1 ? hl : sizeof(wh->href) - 1;
        if (chl > 0) m_cpy(wh->href, blob + pos, chl);
        wh->href[chl] = '\0';
        pos += hl;
        app->web.hit_cnt++;
    }

    if (pos + 4 > blen) return false;
    uint32_t tcnt = rd_u32_le(blob + pos); pos += 4;
    if (tcnt > MAX_WEB_TILES) tcnt = MAX_WEB_TILES;
    for (uint32_t i = 0; i < tcnt && pos + 12 <= blen; i++) {
        uint32_t ty = rd_u32_le(blob + pos);
        uint32_t th = rd_u32_le(blob + pos + 4);
        uint32_t jl = rd_u32_le(blob + pos + 8);
        pos += 12;
        if (jl == 0 || pos + jl > blen) break;
        int iw = 0, ih = 0;
        uint32_t *pix = g_api->decode_jpg_fn(blob + pos, jl, &iw, &ih);
        pos += jl;
        if (pix && iw > 0 && ih > 0) {
            WebTile *wt = &app->web.tiles[app->web.tile_cnt++];
            wt->y = (int)ty;
            wt->h = (int)th;
            wt->argb = pix;
            wt->img_w = iw;
            wt->img_h = ih;
        } else if (pix) {
            g_api->free_fn(pix);
        }
    }
    app->doc_height = (int)ph + 40;
    app->http_status = 200;
    char num[16]; i_toa(app->web.hit_cnt, num, sizeof(num));
    s_copy(app->status, "Chromium Live Layout • ", sizeof(app->status));
    s_cat(app->status, num, sizeof(app->status));
    s_cat(app->status, " clickable elements", sizeof(app->status));
    return app->web.tile_cnt > 0;
}

static bool chrome_download_file(ChromeApp *app, const char *url, const char *hint_name);

static bool web_fetch_relay(ChromeApp *app, const char *endpoint) {
    if (!g_api->http_get_fn) return false;
    uint8_t *blob = NULL; size_t blen = 0; int st = 0; char err[64];
    if (!g_api->http_get_fn(endpoint, &blob, &blen, &st, err, sizeof(err)) || !blob) return false;
    if (st == 200 && blen >= 12 &&
        blob[0] == 'N' && blob[1] == 'W' && blob[2] == 'D' && blob[3] == 'L') {
        uint32_t fnl = rd_u32_le(blob + 4);
        uint32_t ul  = rd_u32_le(blob + 8);
        if (12 + (size_t)fnl + (size_t)ul <= blen) {
            char fn[192], du[512];
            size_t cfn = fnl < sizeof(fn) - 1 ? fnl : sizeof(fn) - 1;
            size_t cu  = ul  < sizeof(du) - 1 ? ul  : sizeof(du) - 1;
            if (cfn > 0) m_cpy(fn, blob + 12, cfn);
            fn[cfn] = '\0';
            if (cu > 0) m_cpy(du, blob + 12 + fnl, cu);
            du[cu] = '\0';
            g_api->free_fn(blob);
            if (du[0]) chrome_download_file(app, du, fn[0] ? fn : NULL);
            return true;
        }
    }
    bool ok = (st == 200) && web_parse_nweb(app, blob, blen);
    g_api->free_fn(blob);
    return ok;
}

static uint64_t g_relay_dead_until = 0;
static char g_relay_base[32] = "http://10.0.2.2:8095";

static bool web_open_live(ChromeApp *app, const char *url) {
    uint64_t now = g_api ? g_api->timer_ms_fn() : 0;
    if (g_relay_dead_until && now < g_relay_dead_until) return false;
    char eu[512], eua[320], ep[1024];
    url_encode(url, eu, sizeof(eu));
    s_copy(ep, g_relay_base, sizeof(ep));
    s_cat(ep, "/web_open?url=", sizeof(ep));
    s_cat(ep, eu, sizeof(ep));
    s_cat(ep, "&w=928", sizeof(ep));
    if (app->disable_cache) s_cat(ep, "&nocache=1", sizeof(ep));
    if (app->throttle_mode == 1) s_cat(ep, "&throttle=fast3g", sizeof(ep));
    else if (app->throttle_mode == 2) s_cat(ep, "&throttle=slow3g", sizeof(ep));
    if (app->ua_custom && app->custom_ua[0]) {
        url_encode(app->custom_ua, eua, sizeof(eua));
        s_cat(ep, "&ua=", sizeof(ep));
        s_cat(ep, eua, sizeof(ep));
    }
    if (web_fetch_relay(app, ep)) {
        g_relay_dead_until = 0;
        return true;
    }
    /* Back off 30s on real hardware / absent relay so direct HTTPS+HTML5 loads immediately */
    g_relay_dead_until = now + 30000ULL;
    return false;
}

/* ---------- YouTube JSON & Watch Parser (BearSSL HTTPS + Full Relay Streaming) ---------- */
static bool extract_json_str_after(const char *start, const char *end, const char *key, char *out, size_t max) {
    out[0] = '\0';
    const char *p = s_find(start, key);
    if (!p || (end && p >= end)) return false;
    p += s_len(key);
    while (*p && *p != ':' && (!end || p < end)) p++;
    if (*p != ':') return false;
    p++;
    while (*p == ' ' || *p == '\t') p++;
    if (*p != '"') return false;
    p++;
    char raw[256]; size_t k = 0;
    while (*p && *p != '"' && k + 1 < sizeof(raw)) {
        if (*p == '\\' && p[1]) {
            if (p[1] == '"' || p[1] == '\\' || p[1] == '/') { raw[k++] = p[1]; p += 2; continue; }
        }
        raw[k++] = *p++;
    }
    raw[k] = '\0';
    unescape_entities(raw, out, max);
    return out[0] != '\0';
}

static bool extract_yt_video_id(const char *url, char *vid, size_t max) {
    vid[0] = '\0';
    const char *p = s_find_ci(url, "v=");
    if (!p) p = s_find_ci(url, "youtu.be/");
    if (p) {
        p += (p[0] == 'v') ? 2 : 9;
        size_t i = 0;
        while (*p && *p != '&' && *p != '?' && *p != '/' && *p != '#' && i + 1 < max) {
            vid[i++] = *p++;
        }
        vid[i] = '\0';
        return s_len(vid) >= 6;
    }
    return false;
}

static void yt_parse_feed_json(ChromeApp *app, const char *html) {
    const char *cur = html;
    int thumb_cnt = 0;
    bool thumb_offline = false;
    while (app->yt_cnt < MAX_YT_VIDS) {
        const char *vr = s_find(cur, "\"videoRenderer\":{\"videoId\":\"");
        if (!vr) break;
        const char *id_p = vr + s_len("\"videoRenderer\":{\"videoId\":\"");
        char vid[20]; int k = 0;
        while (*id_p && *id_p != '"' && k < 18) vid[k++] = *id_p++;
        vid[k] = '\0';
        if (k < 6) { cur = id_p + 1; continue; }

        bool dup = false;
        for (int i = 0; i < app->yt_cnt; i++) {
            if (s_cmp(app->yt_vids[i].video_id, vid) == 0) { dup = true; break; }
        }
        if (dup) { cur = id_p + 1; continue; }

        const char *lim = id_p + 2400;
        YtVideo *v = &app->yt_vids[app->yt_cnt];
        m_set(v, 0, sizeof(*v));
        s_copy(v->video_id, vid, sizeof(v->video_id));

        const char *tp = s_find(id_p, "\"title\"");
        if (tp && tp < lim) {
            if (!extract_json_str_after(tp, lim, "\"text\"", v->title, sizeof(v->title)))
                extract_json_str_after(tp, lim, "\"simpleText\"", v->title, sizeof(v->title));
        }
        if (!v->title[0]) s_copy(v->title, "YouTube Video", sizeof(v->title));

        const char *op = s_find(id_p, "\"ownerText\"");
        if (!op || op >= lim) op = s_find(id_p, "\"longBylineText\"");
        if (op && op < lim) extract_json_str_after(op, lim, "\"text\"", v->channel, sizeof(v->channel));
        if (!v->channel[0]) s_copy(v->channel, "YouTube Creator", sizeof(v->channel));

        char dur[24] = {0}, vw[36] = {0};
        const char *lp = s_find(id_p, "\"lengthText\"");
        if (lp && lp < lim) extract_json_str_after(lp, lim, "\"simpleText\"", dur, sizeof(dur));
        const char *vp = s_find(id_p, "\"shortViewCountText\"");
        if (!vp || vp >= lim) vp = s_find(id_p, "\"viewCountText\"");
        if (vp && vp < lim) extract_json_str_after(vp, lim, "\"simpleText\"", vw, sizeof(vw));
        s_copy(v->meta, dur[0] ? dur : "HD", sizeof(v->meta));
        if (vw[0]) { s_cat(v->meta, "  •  ", sizeof(v->meta)); s_cat(v->meta, vw, sizeof(v->meta)); }

        if (!thumb_offline && thumb_cnt < 4) {
            char turl[128];
            s_copy(turl, "https://i.ytimg.com/vi/", sizeof(turl));
            s_cat(turl, vid, sizeof(turl));
            s_cat(turl, "/mqdefault.jpg", sizeof(turl));
            v->thumb = fetch_and_scale_jpg(turl, 240, 135, &v->tw, &v->th);
            if (!v->thumb) thumb_offline = true;
            thumb_cnt++;
        }

        app->yt_cnt++;
        cur = id_p + 120;
    }
}

static void yt_add_curated_links_if_empty(ChromeApp *app, bool fetch_thumbs) {
    if (app->yt_cnt > 0) return;
    static const char *ids[4] = { "aqz-KE-bpKQ", "dQw4w9WgXcQ", "jNQXAC9IVRw", "M7lc1UVf-VE" };
    static const char *tits[4] = {
        "Big Buck Bunny 60fps 4K - Blender Open Movie",
        "Rick Astley - Never Gonna Give You Up (4K Video)",
        "Me at the zoo (First YouTube Video)",
        "YouTube Developers Live: Embedded Player"
    };
    static const char *chs[4] = { "Blender Foundation", "Rick Astley", "jawed", "Google for Developers" };
    static const char *mts[4] = { "10:35 • 21M views", "3:33 • 1.5B views", "0:19 • 340M views", "22:24 • 9M views" };
    bool thumb_offline = !fetch_thumbs;
    for (int i = 0; i < 4; i++) {
        YtVideo *v = &app->yt_vids[app->yt_cnt++];
        m_set(v, 0, sizeof(*v));
        s_copy(v->video_id, ids[i], sizeof(v->video_id));
        s_copy(v->title, tits[i], sizeof(v->title));
        s_copy(v->channel, chs[i], sizeof(v->channel));
        s_copy(v->meta, mts[i], sizeof(v->meta));
        if (!thumb_offline) {
            char turl[128];
            s_copy(turl, "https://i.ytimg.com/vi/", sizeof(turl));
            s_cat(turl, v->video_id, sizeof(turl));
            s_cat(turl, "/mqdefault.jpg", sizeof(turl));
            v->thumb = fetch_and_scale_jpg(turl, 240, 135, &v->tw, &v->th);
            if (!v->thumb) thumb_offline = true;
        }
    }
}

static void layout_dom(ChromeApp *app, int bw);

static void yt_build_home_dom(ChromeApp *app, bool fetch_thumbs) {
    s_copy(app->title, "YouTube - Nova Chrome", sizeof(app->title));
    yt_add_curated_links_if_empty(app, fetch_thumbs);
    add_dom(app, DOM_YT_HERO, "YouTube on Nova OS", "", "", 0);
    add_dom(app, DOM_YT_SEARCH_BAR, app->page_search, "", "Search YouTube videos...", 0);
    add_dom(app, DOM_LINK, "Sync Live YouTube Feed (HTTPS)", "https://www.youtube.com/?live=1", "", 0);
    add_dom(app, DOM_H2, "Recommended & Live Videos (Click any video to Watch in HD)", "", "", 0);
    for (int i = 0; i < app->yt_cnt; i++) {
        YtVideo *v = &app->yt_vids[i];
        char href[96];
        s_copy(href, "https://www.youtube.com/watch?v=", sizeof(href));
        s_cat(href, v->video_id, sizeof(href));
        int idx = add_dom(app, DOM_YT_CARD, v->title, href, v->meta, (i % 2) + 1);
        if (idx >= 0) {
            s_copy(app->dom[idx].extra, v->channel, sizeof(app->dom[idx].extra));
            if (v->meta[0]) { s_cat(app->dom[idx].extra, " • ", sizeof(app->dom[idx].extra)); s_cat(app->dom[idx].extra, v->meta, sizeof(app->dom[idx].extra)); }
            app->dom[idx].argb = v->thumb;
            app->dom[idx].img_w = v->tw;
            app->dom[idx].img_h = v->th;
            v->thumb = NULL;
        }
    }
    app->http_status = 200;
    s_copy(app->status, "Ready • Instant YouTube Home (click video or Sync Live)", sizeof(app->status));
    layout_dom(app, 928);
}

static void yt_load_pcm_at(ChromeApp *app, int start_sec, int secs) {
    if (!g_api->http_get_fn) return;
    if (app->player.pcm_buf) {
        g_api->free_fn(app->player.pcm_buf);
        app->player.pcm_buf = NULL;
        app->player.pcm_frames = 0;
    }
    if (secs < 2) secs = 2;
    if (secs > 12) secs = 12;
    app->player.pcm_secs = secs;
    char purl[240], n1[16], n2[16];
    i_toa(start_sec, n1, sizeof(n1));
    i_toa(secs, n2, sizeof(n2));
    if (app->player.relay_mode) {
        s_copy(purl, "http://10.0.2.2:8095/yt_pcm?v=", sizeof(purl));
        s_cat(purl, app->player.video_id, sizeof(purl));
        s_cat(purl, "&start_sec=", sizeof(purl));
        s_cat(purl, n1, sizeof(purl));
        s_cat(purl, "&secs=", sizeof(purl));
        s_cat(purl, n2, sizeof(purl));
    } else {
        s_copy(purl, "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo-27500/yt/", sizeof(purl));
        s_cat(purl, app->player.video_id, sizeof(purl));
        s_cat(purl, ".pcm", sizeof(purl));
    }
    uint8_t *pcm = NULL; size_t plen = 0; int st = 0; char err[64];
    if (g_api->http_get_fn(purl, &pcm, &plen, &st, err, sizeof(err)) && pcm) {
        if (st == 200 && plen >= 1024) {
            app->player.pcm_buf = (int16_t *)pcm;
            app->player.pcm_frames = plen / 2;
            return;
        }
        g_api->free_fn(pcm);
    }
}

static void yt_play_cached_pcm(ChromeApp *app) {
    app->player.audio_tick_ms = g_api->timer_ms_fn();
    if (!g_api->audio_play_fn || app->player.muted) return;
    if (app->player.pcm_buf && app->player.pcm_frames >= 1024) {
        g_api->audio_play_fn(app->player.pcm_buf, app->player.pcm_frames, 22050, 1);
    }
}

static bool yt_parse_nvfr_blob(ChromeApp *app, const uint8_t *blob, size_t blen, int start, bool is_relay) {
    if (!g_api->decode_jpg_fn || !blob || blen < 24 ||
        blob[0] != 'N' || blob[1] != 'V' || blob[2] != 'F' || blob[3] != 'R') {
        return false;
    }
    uint32_t total = rd_u32_le(blob + 4);
    uint32_t dur   = rd_u32_le(blob + 8);
    uint32_t fps   = rd_u32_le(blob + 12);
    uint32_t batch = rd_u32_le(blob + 16);
    if (batch == 0) return false;
    if (batch > MAX_FRAMES) batch = MAX_FRAMES;

    clear_player_frames(app);
    size_t pos = 20;
    for (uint32_t i = 0; i < batch && pos + 4 <= blen; i++) {
        uint32_t jlen = rd_u32_le(blob + pos);
        pos += 4;
        if (jlen == 0 || pos + jlen > blen) break;
        int jw = 0, jh = 0;
        uint32_t *pix = g_api->decode_jpg_fn(blob + pos, (size_t)jlen, &jw, &jh);
        pos += jlen;
        if (pix && jw > 0 && jh > 0) {
            app->player.frames[app->player.frame_cnt] = pix;
            app->player.fw[app->player.frame_cnt] = jw;
            app->player.fh[app->player.frame_cnt] = jh;
            app->player.frame_cnt++;
        } else if (pix) {
            g_api->free_fn(pix);
        }
    }
    if (app->player.frame_cnt <= 0) return false;

    app->player.relay_mode = is_relay;
    app->player.relay_avail = is_relay;
    app->player.batch_start = start;
    app->player.total_vframes = (int)total;
    app->player.fps = (fps >= 5 && fps <= 60) ? (int)fps : 20;
    if (dur > 2 && dur < 36000) app->player.dur_sec = (int)dur;
    app->player.cur_frame = 0;
    app->player.cached_frame = -1;
    app->player.frame_tick_ms = g_api->timer_ms_fn();
    return true;
}

static bool yt_load_relay_pack(ChromeApp *app, int start, int count) {
    if (!g_api->http_get_fn || !g_api->decode_jpg_fn) return false;
    if (count > MAX_FRAMES) count = MAX_FRAMES;
    int rw = app->player.hq_mode ? 720 : 640;
    int rh = app->player.hq_mode ? 405 : 360;
    char rurl[220], n1[16], n2[16], nw[16], nh[16];
    i_toa(start, n1, sizeof(n1));
    i_toa(count, n2, sizeof(n2));
    i_toa(rw, nw, sizeof(nw));
    i_toa(rh, nh, sizeof(nh));
    s_copy(rurl, "http://10.0.2.2:8095/yt_pack?v=", sizeof(rurl));
    s_cat(rurl, app->player.video_id, sizeof(rurl));
    s_cat(rurl, "&start=", sizeof(rurl));
    s_cat(rurl, n1, sizeof(rurl));
    s_cat(rurl, "&count=", sizeof(rurl));
    s_cat(rurl, n2, sizeof(rurl));
    s_cat(rurl, "&fps=20&w=", sizeof(rurl));
    s_cat(rurl, nw, sizeof(rurl));
    s_cat(rurl, "&h=", sizeof(rurl));
    s_cat(rurl, nh, sizeof(rurl));

    uint8_t *blob = NULL; size_t blen = 0; int st = 0; char err[96];
    if (!g_api->http_get_fn(rurl, &blob, &blen, &st, err, sizeof(err)) || !blob) return false;
    bool ok = (st == 200) && yt_parse_nvfr_blob(app, blob, blen, start, true);
    g_api->free_fn(blob);
    return ok;
}

static bool yt_load_hosted_nvfr(ChromeApp *app, const char *vid) {
    if (!g_api->http_get_fn) return false;
    const char *use_vid = vid;
    for (int attempt = 0; attempt < 2; attempt++) {
        char nurl[220];
        s_copy(nurl, "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo-27500/yt/", sizeof(nurl));
        s_cat(nurl, use_vid, sizeof(nurl));
        s_cat(nurl, ".nvfr", sizeof(nurl));
        uint8_t *blob = NULL; size_t blen = 0; int st = 0; char err[96];
        if (g_api->http_get_fn(nurl, &blob, &blen, &st, err, sizeof(err)) && blob) {
            bool ok = (st == 200) && yt_parse_nvfr_blob(app, blob, blen, 0, false);
            g_api->free_fn(blob);
            if (ok) return true;
        } else if (blob) {
            g_api->free_fn(blob);
        }
        if (s_cmp(vid, "YE7VzlLtp-4") == 0) use_vid = "aqz-KE-bpKQ";
        else break;
    }
    return false;
}

static void yt_load_standalone_frames(ChromeApp *app, const char *vid) {
    if (yt_load_hosted_nvfr(app, vid)) {
        yt_load_pcm_at(app, 0, 9);
        yt_play_cached_pcm(app);
        return;
    }
    static const char *fnames[7] = {
        "/maxresdefault.jpg", "/sddefault.jpg", "/hqdefault.jpg", "/1.jpg", "/2.jpg", "/3.jpg", "/mqdefault.jpg"
    };
    int kw = 640, kh = 360;
    clear_player_frames(app);
    for (int f = 0; f < 7 && app->player.frame_cnt < MAX_FRAMES; f++) {
        char furl[128];
        s_copy(furl, "https://i.ytimg.com/vi/", sizeof(furl));
        s_cat(furl, vid, sizeof(furl));
        s_cat(furl, fnames[f], sizeof(furl));
        int fw = 0, fh = 0;
        uint32_t *fr = fetch_and_scale_jpg(furl, kw, kh, &fw, &fh);
        if (fr && fw == kw && fh == kh) {
            app->player.frames[app->player.frame_cnt] = fr;
            app->player.fw[app->player.frame_cnt] = kw;
            app->player.fh[app->player.frame_cnt] = kh;
            app->player.frame_cnt++;
        } else if (fr) {
            g_api->free_fn(fr);
        }
    }
    app->player.fps = 2;
    app->player.relay_mode = false;
    app->player.cached_frame = -1;
}

static void yt_load_watch(ChromeApp *app, const char *vid, const char *html) {
    app->player.active = true;
    s_copy(app->player.video_id, vid, sizeof(app->player.video_id));
    app->player.playing = true;
    app->player.muted = false;
    app->player.hq_mode = true; /* Default to 720x405 HD! */
    app->player.play_sec = 0;
    app->player.dur_sec = 180;
    app->player.fps = 20;
    app->player.batch_start = 0;
    app->player.total_vframes = 0;
    app->player.relay_avail = false;
    app->player.cached_frame = -1;
    app->player.last_tick_ms = g_api->timer_ms_fn();
    app->player.frame_tick_ms = app->player.last_tick_ms;
    app->player.audio_tick_ms = 0;

    const char *t1 = s_find_ci(html, "<title>");
    const char *t2 = t1 ? s_find_ci(t1 + 7, "</title>") : NULL;
    if (t1 && t2 && t2 > t1 + 7) {
        char rawt[160]; size_t l = (size_t)(t2 - (t1 + 7));
        if (l >= sizeof(rawt)) l = sizeof(rawt) - 1;
        m_cpy(rawt, t1 + 7, l); rawt[l] = '\0';
        unescape_entities(rawt, app->player.title, sizeof(app->player.title));
    }
    if (!app->player.title[0]) {
        s_copy(app->player.title, "YouTube Watch - ", sizeof(app->player.title));
        s_cat(app->player.title, vid, sizeof(app->player.title));
    }
    s_copy(app->title, app->player.title, sizeof(app->title));

    if (!extract_json_str_after(html, NULL, "\"author\"", app->player.channel, sizeof(app->player.channel))) {
        s_copy(app->player.channel, "YouTube Verified Channel", sizeof(app->player.channel));
    }
    char len_s[16] = {0};
    if (extract_json_str_after(html, NULL, "\"lengthSeconds\"", len_s, sizeof(len_s))) {
        int ds = s_atoi(len_s);
        if (ds > 2 && ds < 36000) app->player.dur_sec = ds;
    }

    /* Probe Relay 8095 -> init video metadata first, then download first 7s 720x405 HD NVFR + Audio */
    bool got_relay = false;
    if (g_api->http_get_fn) {
        uint8_t *hd = NULL; size_t hl = 0; int hst = 0; char herr[64];
        if (g_api->http_get_fn("http://10.0.2.2:8095/health", &hd, &hl, &hst, herr, sizeof(herr)) && hd) {
            g_api->free_fn(hd);
            if (hst == 200) {
                app->player.relay_avail = true;
                char iurl[160];
                s_copy(iurl, "http://10.0.2.2:8095/yt_init?v=", sizeof(iurl));
                s_cat(iurl, vid, sizeof(iurl));
                s_cat(iurl, "&fps=20", sizeof(iurl));
                uint8_t *im = NULL; size_t il = 0; int ist = 0;
                if (g_api->http_get_fn(iurl, &im, &il, &ist, herr, sizeof(herr)) && im) {
                    if (ist == 200) {
                        extract_json_str_after((const char *)im, (const char *)im + il, "\"title\"", app->player.title, sizeof(app->player.title));
                        extract_json_str_after((const char *)im, (const char *)im + il, "\"author\"", app->player.channel, sizeof(app->player.channel));
                        s_copy(app->title, app->player.title, sizeof(app->title));
                    }
                    g_api->free_fn(im);
                }
                got_relay = yt_load_relay_pack(app, 0, YT_BATCH_FRAMES);
                if (got_relay) {
                    int cs = (app->player.frame_cnt / (app->player.fps > 0 ? app->player.fps : 20)) + 1;
                    yt_load_pcm_at(app, 0, cs);
                    yt_play_cached_pcm(app);
                }
            }
        }
    }
    if (!got_relay) {
        yt_load_standalone_frames(app, vid);
    }

    yt_parse_feed_json(app, html);
    yt_add_curated_links_if_empty(app, true);

    add_dom(app, DOM_YT_HERO, "YouTube Player", "", "", 0);
    add_dom(app, DOM_YT_SEARCH_BAR, app->page_search, "", "Search YouTube...", 0);
    add_dom(app, DOM_YT_PLAYER, app->player.title, vid, app->player.channel, 0);
    add_dom(app, DOM_H2, "Up Next on YouTube", "", "", 0);
    for (int i = 0; i < app->yt_cnt; i++) {
        YtVideo *v = &app->yt_vids[i];
        char href[96];
        s_copy(href, "https://www.youtube.com/watch?v=", sizeof(href));
        s_cat(href, v->video_id, sizeof(href));
        int idx = add_dom(app, DOM_YT_CARD, v->title, href, v->meta, (i % 2) + 1);
        if (idx >= 0) {
            s_copy(app->dom[idx].extra, v->channel, sizeof(app->dom[idx].extra));
            if (v->meta[0]) { s_cat(app->dom[idx].extra, " • ", sizeof(app->dom[idx].extra)); s_cat(app->dom[idx].extra, v->meta, sizeof(app->dom[idx].extra)); }
            app->dom[idx].argb = v->thumb;
            app->dom[idx].img_w = v->tw;
            app->dom[idx].img_h = v->th;
            v->thumb = NULL;
        }
    }
}

static void parse_html_dom(ChromeApp *app, const char *base_url, const char *html, size_t len);
#include "chrome_gfx.h"
#include "chrome_js.h"
#include "browser_bridge.h"

/* ---------- LiteHTML HTML5 + CSS3 Bridge Hooks (Standalone PIE ELF64) ---------- */
void *malloc(size_t size);
void  free(void *ptr);

static ChromeApp *g_app = NULL;
static int  g_lh_vx = 0, g_lh_vy = 0, g_lh_vw = 944, g_lh_vh = 530;
static bool g_lh_clip_active = false;
static int  g_lh_fetch_cnt = 0;

static int lh_pick_font(uint32_t font_size_px) {
    if (font_size_px >= 20) return F22_BLD;
    if (font_size_px >= 15) return F14_BLD;
    if (font_size_px >= 13) return F14_REG;
    return F12_REG;
}

char *https_fetch(const char *url, size_t *out_len) {
    if (out_len) *out_len = 0;
    if (!g_api || !g_api->http_get_fn || !url || !*url) return NULL;
    if (g_lh_fetch_cnt >= 6) return NULL;
    g_lh_fetch_cnt++;
    uint8_t *raw = NULL; size_t sz = 0; int st = 0; char err[64] = {0};
    if (!g_api->http_get_fn(url, &raw, &sz, &st, err, sizeof(err)) || !raw) return NULL;
    if (st != 200 || sz == 0 || sz > 512 * 1024) {
        g_api->free_fn(raw);
        return NULL;
    }
    char *copy = (char *)malloc(sz + 1);
    if (!copy) { g_api->free_fn(raw); return NULL; }
    m_cpy(copy, raw, sz);
    copy[sz] = '\0';
    g_api->free_fn(raw);
    if (out_len) *out_len = sz;
    return copy;
}

uint32_t *image_fetch_decode(const char *url, int32_t *out_w, int32_t *out_h) {
    if (out_w) *out_w = 0;
    if (out_h) *out_h = 0;
    if (!url || !*url) return NULL;
    if (s_starts_ci(url, "data:")) {
        return cg_decode_data_uri(url, out_w, out_h);
    }
    if (!g_api || !g_api->http_get_fn) return NULL;
    if (g_lh_fetch_cnt >= 16) return NULL;
    g_lh_fetch_cnt++;
    uint8_t *raw = NULL; size_t sz = 0; int st = 0; char err[64] = {0};
    if (!g_api->http_get_fn(url, &raw, &sz, &st, err, sizeof(err)) || !raw) return NULL;
    if (st != 200 || sz < 8 || sz > 768 * 1024) {
        g_api->free_fn(raw);
        return NULL;
    }
    uint32_t *upx = cg_decode_image_bytes(raw, sz, url, out_w, out_h);
    g_api->free_fn(raw);
    return upx;
}

void draw_rect_r(int32_t x, int32_t y, int32_t w, int32_t h,
                 int32_t rtl, int32_t rtr, int32_t rbr, int32_t rbl, uint32_t argb) {
    cg_draw_rect_r(g_lh_vx, g_lh_vy, g_lh_vw, g_lh_vh,
                   g_lh_vx + x, g_lh_vy + y, w, h, rtl, rtr, rbr, rbl, argb);
}

void draw_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t argb) {
    draw_rect_r(x, y, w, h, 0, 0, 0, 0, argb);
}

void draw_border_r(int32_t x, int32_t y, int32_t w, int32_t h,
                   int32_t bt, int32_t bb, int32_t bl, int32_t br,
                   int32_t rtl, int32_t rtr, int32_t rbr, int32_t rbl,
                   uint32_t c_top, uint32_t c_bot, uint32_t c_left, uint32_t c_right) {
    cg_draw_border_r(g_lh_vx, g_lh_vy, g_lh_vw, g_lh_vh,
                     g_lh_vx + x, g_lh_vy + y, w, h,
                     bt, bb, bl, br, rtl, rtr, rbr, rbl, c_top, c_bot, c_left, c_right);
}

void draw_text_w(int32_t x, int32_t y, const char *text, uint32_t argb,
                 uint32_t font_size_px, int32_t weight, int32_t italic) {
    if (!g_api || !text || !*text || (argb >> 24) == 0) return;
    int32_t sx = g_lh_vx + x, sy = g_lh_vy + y;
    if (cg_draw_text_ttf(g_lh_vx, g_lh_vy, g_lh_vw, g_lh_vh, sx, sy, text, argb, font_size_px, weight, italic)) {
        return;
    }
    if (!g_api->draw_text_fn) return;
    if (sy + (int32_t)font_size_px + 8 < g_lh_vy || sy > g_lh_vy + g_lh_vh + 8) return;
    g_api->draw_text_fn(lh_pick_font(font_size_px), sx, sy, argb, text);
}

void draw_text(int32_t x, int32_t y, const char *text, uint32_t argb, uint32_t font_size_px) {
    draw_text_w(x, y, text, argb, font_size_px, 400, 0);
}

int32_t measure_text_w(const char *text, uint32_t font_size_px, int32_t weight, int32_t italic) {
    if (!text || !*text) return 0;
    int32_t w = cg_measure_text_ttf(text, font_size_px, weight, italic);
    if (w >= 0) return w;
    if (!g_api || !g_api->measure_text_fn) return 0;
    return (int32_t)g_api->measure_text_fn(lh_pick_font(font_size_px), text);
}

int32_t measure_text(const char *text, uint32_t font_size_px) {
    return measure_text_w(text, font_size_px, 400, 0);
}

void draw_image(int32_t x, int32_t y, int32_t w, int32_t h, const uint32_t *bgra_pixels) {
    if (!g_api || !g_api->draw_argb_fn || !bgra_pixels || w <= 0 || h <= 0) return;
    int32_t sx = g_lh_vx + x, sy = g_lh_vy + y;
    if (sy + h < g_lh_vy || sy > g_lh_vy + g_lh_vh) return;
    g_api->draw_argb_fn(sx, sy, w, h, bgra_pixels);
}

void draw_image_scaled(int32_t x, int32_t y, int32_t dst_w, int32_t dst_h,
                       int32_t src_w, int32_t src_h, const uint32_t *bgra_pixels) {
    if (!bgra_pixels || dst_w <= 0 || dst_h <= 0 || src_w <= 0 || src_h <= 0) return;
    if (dst_w == src_w && dst_h == src_h) {
        draw_image(x, y, src_w, src_h, bgra_pixels);
        return;
    }
    if (g_api && g_api->scale_argb_fn) {
        uint32_t *scaled = g_api->scale_argb_fn(bgra_pixels, src_w, src_h, dst_w, dst_h);
        if (scaled) {
            draw_image(x, y, dst_w, dst_h, scaled);
            g_api->free_fn(scaled);
            return;
        }
    }
    draw_image(x, y, src_w, src_h, bgra_pixels);
}

void set_clip_rect(int32_t x, int32_t y, int32_t w, int32_t h) {
    if (!g_api || !g_api->clip_push_fn || !g_api->clip_pop_fn) return;
    if (g_lh_clip_active) {
        g_api->clip_pop_fn();
        g_lh_clip_active = false;
    }
    int32_t x1 = g_lh_vx + x, y1 = g_lh_vy + y;
    int32_t x2 = x1 + w, y2 = y1 + h;
    if (x1 < g_lh_vx) x1 = g_lh_vx;
    if (y1 < g_lh_vy) y1 = g_lh_vy;
    if (x2 > g_lh_vx + g_lh_vw) x2 = g_lh_vx + g_lh_vw;
    if (y2 > g_lh_vy + g_lh_vh) y2 = g_lh_vy + g_lh_vh;
    int32_t cw = (x2 > x1) ? (x2 - x1) : 0;
    int32_t ch = (y2 > y1) ? (y2 - y1) : 0;
    g_api->clip_push_fn(x1, y1, cw, ch);
    g_lh_clip_active = true;
}

void set_page_title(const char *title) {
    if (g_app && title && *title) {
        s_copy(g_app->title, title, sizeof(g_app->title));
    }
}

static void chrome_run_scripts(ChromeApp *app, const char *base_url, const char *html, size_t len) {
    if (!app || !app->js_enabled || !html || len == 0) return;
    const char *p = html, *end = html + len;
    while (p < end && *p) {
        const char *sc = s_find_ci(p, "<script");
        if (!sc || sc >= end) break;
        const char *gt = sc + 7;
        while (gt < end && *gt && *gt != '>') gt++;
        if (gt >= end || *gt != '>') break;
        size_t tlen = (size_t)(gt - (sc + 1));
        char tag[320];
        if (tlen >= sizeof(tag)) tlen = sizeof(tag) - 1;
        m_cpy(tag, sc + 1, tlen);
        tag[tlen] = '\0';
        char sc_src[220]; sc_src[0] = '\0';
        const char *sa = s_find_ci(tag, "src=");
        if (sa) {
            sa += 4;
            char q = (*sa == '"' || *sa == '\'') ? *sa++ : 0;
            size_t k = 0;
            while (*sa && k + 1 < sizeof(sc_src)) {
                if (q && *sa == q) break;
                if (!q && (*sa == ' ' || *sa == '>')) break;
                sc_src[k++] = *sa++;
            }
            sc_src[k] = '\0';
        }
        const char *sc_end = s_find_ci(gt + 1, "</script>");
        if (sc_src[0] && g_api && g_api->http_get_fn && app->ext_script_cnt < 10) {
            char full[512];
            resolve_url(base_url, sc_src, full, sizeof(full));
            app->ext_script_cnt++;
            uint8_t *sd = NULL; size_t sl = 0; int sst = 0; char serr[64] = {0};
            if (g_api->http_get_fn(full, &sd, &sl, &sst, serr, sizeof(serr)) && sd) {
                if (sst == 200 && sl > 0 && sl < 524288) chrome_js_eval(app, (const char *)sd, sl);
                g_api->free_fn(sd);
            }
        } else if (sc_end && sc_end > gt + 1 && tag[tlen > 0 ? tlen - 1 : 0] != '/') {
            size_t jslen = (size_t)(sc_end - (gt + 1));
            if (jslen > 0 && jslen < 524288) chrome_js_eval(app, gt + 1, jslen);
        }
        p = sc_end ? (sc_end + 9) : (gt + 1);
    }
    chrome_js_fire_dom_ready(app);
}

/* ---------- Generic Native HTML DOM + CSS X/Y Layout Engine ---------- */
static void parse_attr(const char *tag, const char *attr, char *out, size_t max) {
    out[0] = '\0';
    const char *p = tag;
    while (*p) {
        const char *hit = s_find_ci(p, attr);
        if (!hit) return;
        if (hit > tag && hit[-1] != ' ' && hit[-1] != '\t' && hit[-1] != '\n') {
            p = hit + 1;
            continue;
        }
        const char *q0 = hit + s_len(attr);
        while (*q0 == ' ' || *q0 == '\t') q0++;
        if (*q0 != '=') { p = hit + 1; continue; }
        q0++;
        while (*q0 == ' ' || *q0 == '\t') q0++;
        char q = 0;
        if (*q0 == '"' || *q0 == '\'') q = *q0++;
        size_t i = 0;
        while (*q0 && i + 1 < max) {
            if (q && *q0 == q) break;
            if (!q && (*q0 == ' ' || *q0 == '>' || *q0 == '\t')) break;
            out[i++] = *q0++;
        }
        out[i] = '\0';
        return;
    }
}

static uint32_t parse_css_hex(const char *s) {
    const char *h = s_find(s, "#");
    if (!h) return 0;
    h++;
    uint32_t v = 0; int d = 0;
    while (d < 6 && h[d]) {
        char c = ch_lo(h[d]);
        uint32_t x = 0;
        if (c >= '0' && c <= '9') x = (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f') x = (uint32_t)(10 + c - 'a');
        else break;
        v = (v << 4) | x;
        d++;
    }
    if (d == 3) {
        uint32_t r = (v >> 8) & 0xF, g = (v >> 4) & 0xF, b = v & 0xF;
        return 0xFF000000U | (r * 0x110000U) | (g * 0x1100U) | (b * 0x11U);
    }
    return (d == 6) ? (0xFF000000U | v) : 0;
}

static void parse_html_dom(ChromeApp *app, const char *base_url, const char *html, size_t len) {
    const char *p = html, *end = html + len;
    int imgs_loaded = 0;
    bool in_skip = false;
    int cur_mode = 0;
    uint8_t cur_align = 0;
    uint8_t cur_inline_grp = 0;
    uint8_t next_grp_id = 1;
    char form_action[160];
    s_copy(form_action, base_url, sizeof(form_action));
    char href_buf[256] = {0};
    char pending_id[48] = {0};
    char pending_onclick[160] = {0};
    int pending_btn_idx = -1;
    char acc[192]; int al = 0;
    uint32_t cur_bg = 0, cur_fg = 0;

    #define FLUSH_ACC() do { \
        if (al > 0) { \
            acc[al] = '\0'; \
            char clean[192]; unescape_entities(acc, clean, sizeof(clean)); \
            if (clean[0] && !(clean[0] == '-' && clean[1] == '\0')) { \
                int kind = DOM_P; \
                if (cur_mode == 1) kind = DOM_H1; \
                else if (cur_mode == 2) kind = DOM_H2; \
                else if (cur_mode == 3 && href_buf[0]) kind = DOM_LINK; \
                int idx = add_dom(app, kind, clean, (kind == DOM_LINK) ? href_buf : "", "", 0); \
                if (idx >= 0) { \
                    app->dom[idx].align = cur_align; \
                    app->dom[idx].inline_grp = cur_inline_grp; \
                    app->dom[idx].fg = cur_fg; \
                    app->dom[idx].bg = cur_bg; \
                    if (pending_id[0]) { s_copy(app->dom[idx].elem_id, pending_id, 48); pending_id[0] = '\0'; } \
                    if (pending_onclick[0]) { s_copy(app->dom[idx].onclick_js, pending_onclick, 160); pending_onclick[0] = '\0'; } \
                } \
            } \
            al = 0; \
        } \
    } while (0)

    while (p < end && *p && app->dom_cnt < MAX_DOM - 4) {
        if (*p == '<') {
            const char *gt = p + 1;
            char qch = 0;
            while (gt < end && *gt) {
                if (qch) { if (*gt == qch) qch = 0; }
                else if (*gt == '"' || *gt == '\'') qch = *gt;
                else if (*gt == '>') break;
                gt++;
            }
            if (gt >= end || *gt != '>') break;

            size_t tlen = (size_t)(gt - (p + 1));
            char tag[384];
            if (tlen >= sizeof(tag)) tlen = sizeof(tag) - 1;
            m_cpy(tag, p + 1, tlen);
            tag[tlen] = '\0';

            if (s_starts_ci(tag, "script")) {
                FLUSH_ACC();
                char sc_src[220]; parse_attr(tag, "src", sc_src, sizeof(sc_src));
                const char *sc_end = s_find_ci(gt + 1, "</script>");
                if (sc_src[0] && app->ext_script_cnt < 4) {
                    resolve_url(base_url, sc_src, app->ext_scripts[app->ext_script_cnt++], 240);
                } else if (app->js_enabled && sc_end && sc_end > gt + 1 && !s_starts_ci(tag, "script/") && tag[tlen - 1] != '/') {
                    size_t jslen = (size_t)(sc_end - (gt + 1));
                    if (jslen > 0 && jslen < 262144) chrome_js_eval(app, gt + 1, jslen);
                }
                if (sc_end) { p = sc_end + 9; continue; }
                in_skip = true;
            } else if (s_starts_ci(tag, "/script")) {
                in_skip = false;
            } else if (s_starts_ci(tag, "style") || s_starts_ci(tag, "svg") || s_starts_ci(tag, "noscript")) {
                in_skip = true;
            } else if (s_starts_ci(tag, "/style") || s_starts_ci(tag, "/svg") || s_starts_ci(tag, "/noscript")) {
                in_skip = false;
            } else if (!in_skip) {
                char st[128], alattr[32], tid[48], tonc[160];
                parse_attr(tag, "style", st, sizeof(st));
                parse_attr(tag, "align", alattr, sizeof(alattr));
                parse_attr(tag, "id", tid, sizeof(tid));
                parse_attr(tag, "onclick", tonc, sizeof(tonc));
                if (tid[0]) s_copy(pending_id, tid, sizeof(pending_id));
                if (tonc[0]) s_copy(pending_onclick, tonc, sizeof(pending_onclick));
                if (s_starts_ci(tag, "center") || s_starts_ci(alattr, "center") || s_find_ci(st, "text-align:center") || s_find_ci(st, "text-align: center") || s_find_ci(st, "margin:auto") || s_find_ci(st, "margin: 0 auto")) {
                    cur_align = 1;
                } else if (s_starts_ci(alattr, "right") || s_find_ci(st, "text-align:right")) {
                    cur_align = 2;
                } else if (s_starts_ci(tag, "/center")) {
                    FLUSH_ACC(); cur_align = 0;
                }

                if (s_starts_ci(tag, "title")) {
                    const char *ce = s_find_ci(gt + 1, "</title>");
                    if (ce && ce > gt + 1) {
                        char rt[128]; size_t tl = (size_t)(ce - (gt + 1));
                        if (tl >= sizeof(rt)) tl = sizeof(rt) - 1;
                        m_cpy(rt, gt + 1, tl); rt[tl] = '\0';
                        unescape_entities(rt, app->title, sizeof(app->title));
                    }
                } else if (s_starts_ci(tag, "form")) {
                    FLUSH_ACC();
                    char act[160]; parse_attr(tag, "action", act, sizeof(act));
                    resolve_url(base_url, act[0] ? act : base_url, form_action, sizeof(form_action));
                    cur_inline_grp = next_grp_id++;
                    if (next_grp_id > 240) next_grp_id = 1;
                } else if (s_starts_ci(tag, "/form")) {
                    FLUSH_ACC();
                    cur_inline_grp = 0;
                    s_copy(form_action, base_url, sizeof(form_action));
                } else if (s_starts_ci(tag, "nav") || s_starts_ci(tag, "tr") || s_starts_ci(tag, "header") || s_find_ci(st, "display:flex") || s_find_ci(st, "display: flex")) {
                    FLUSH_ACC();
                    cur_inline_grp = next_grp_id++;
                    if (next_grp_id > 240) next_grp_id = 1;
                } else if (s_starts_ci(tag, "/nav") || s_starts_ci(tag, "/tr") || s_starts_ci(tag, "/header")) {
                    FLUSH_ACC();
                    cur_inline_grp = 0;
                } else if (s_starts_ci(tag, "h1")) {
                    FLUSH_ACC(); cur_mode = 1; cur_inline_grp = 0;
                } else if (s_starts_ci(tag, "/h1")) {
                    FLUSH_ACC(); cur_mode = 0;
                } else if (s_starts_ci(tag, "h2") || s_starts_ci(tag, "h3")) {
                    FLUSH_ACC(); cur_mode = 2; cur_inline_grp = 0;
                } else if (s_starts_ci(tag, "/h2") || s_starts_ci(tag, "/h3")) {
                    FLUSH_ACC(); cur_mode = 0;
                } else if (s_starts_ci(tag, "p") || s_starts_ci(tag, "/p") || s_starts_ci(tag, "li") ||
                           s_starts_ci(tag, "/li") || s_starts_ci(tag, "br") || s_starts_ci(tag, "div") || s_starts_ci(tag, "/div")) {
                    FLUSH_ACC();
                    if (s_starts_ci(tag, "/div") || s_starts_ci(tag, "p") || s_starts_ci(tag, "li") || s_starts_ci(tag, "br")) {
                        if (!s_starts_ci(tag, "div") || (!s_find_ci(st, "flex") && !s_find_ci(st, "inline"))) {
                            cur_inline_grp = 0;
                        }
                    }
                    if (s_starts_ci(tag, "div") && s_starts_ci(tag, "div") && s_find_ci(st, "background")) {
                        cur_bg = parse_css_hex(s_find_ci(st, "background"));
                    } else if (s_starts_ci(tag, "/div")) {
                        cur_bg = 0; cur_fg = 0;
                    }
                    if (s_starts_ci(tag, "li")) { acc[al++] = '-'; acc[al++] = ' '; }
                } else if (s_starts_ci(tag, "hr")) {
                    FLUSH_ACC();
                    add_dom(app, DOM_HR, "", "", "", 0);
                } else if (s_starts_ci(tag, "a ") || s_starts_ci(tag, "a\t")) {
                    FLUSH_ACC();
                    char rh[220]; parse_attr(tag, "href", rh, sizeof(rh));
                    if (rh[0] && rh[0] != '#') {
                        if (s_starts_ci(rh, "javascript:")) s_copy(href_buf, rh, sizeof(href_buf));
                        else resolve_url(base_url, rh, href_buf, sizeof(href_buf));
                        cur_mode = 3;
                    }
                } else if (s_starts_ci(tag, "/a")) {
                    FLUSH_ACC();
                    cur_mode = 0;
                    href_buf[0] = '\0';
                } else if (s_starts_ci(tag, "input")) {
                    FLUSH_ACC();
                    char tp[24], ph[64], nm[48], val[64];
                    parse_attr(tag, "type", tp, sizeof(tp));
                    parse_attr(tag, "name", nm, sizeof(nm));
                    parse_attr(tag, "value", val, sizeof(val));
                    if (!s_starts_ci(tp, "hidden")) {
                        parse_attr(tag, "placeholder", ph, sizeof(ph));
                        if (s_starts_ci(tp, "submit") || s_starts_ci(tp, "button")) {
                            int idx = add_dom(app, DOM_BUTTON, val[0] ? val : "Submit", form_action, nm, 0);
                            if (idx >= 0) {
                                s_copy(app->dom[idx].action, form_action, sizeof(app->dom[idx].action));
                                app->dom[idx].align = cur_align;
                                app->dom[idx].inline_grp = cur_inline_grp;
                            }
                        } else {
                            int idx = add_dom(app, DOM_INPUT, nm[0] ? nm : "q", form_action, ph[0] ? ph : "Type text...", 0);
                            if (idx >= 0) {
                                s_copy(app->dom[idx].action, form_action, sizeof(app->dom[idx].action));
                                if (val[0]) s_copy(app->dom[idx].val, val, sizeof(app->dom[idx].val));
                                app->dom[idx].align = cur_align;
                                app->dom[idx].inline_grp = cur_inline_grp;
                            }
                        }
                    }
                } else if (s_starts_ci(tag, "textarea")) {
                    FLUSH_ACC();
                    char ph[64], nm[48], val[64];
                    parse_attr(tag, "name", nm, sizeof(nm));
                    parse_attr(tag, "placeholder", ph, sizeof(ph));
                    parse_attr(tag, "value", val, sizeof(val));
                    int idx = add_dom(app, DOM_INPUT, nm[0] ? nm : "q", form_action, ph[0] ? ph : "Type search or text...", 0);
                    if (idx >= 0) {
                        s_copy(app->dom[idx].action, form_action, sizeof(app->dom[idx].action));
                        if (val[0]) s_copy(app->dom[idx].val, val, sizeof(app->dom[idx].val));
                        app->dom[idx].align = cur_align;
                        app->dom[idx].inline_grp = cur_inline_grp;
                        if (pending_id[0]) { s_copy(app->dom[idx].elem_id, pending_id, 48); pending_id[0] = '\0'; }
                    }
                } else if (s_starts_ci(tag, "button")) {
                    FLUSH_ACC();
                    int idx = add_dom(app, DOM_BUTTON, "Run / Submit", form_action, "", 0);
                    if (idx >= 0) {
                        s_copy(app->dom[idx].action, form_action, sizeof(app->dom[idx].action));
                        app->dom[idx].align = cur_align;
                        app->dom[idx].inline_grp = cur_inline_grp;
                        if (pending_id[0]) { s_copy(app->dom[idx].elem_id, pending_id, 48); pending_id[0] = '\0'; }
                        if (pending_onclick[0]) { s_copy(app->dom[idx].onclick_js, pending_onclick, 160); pending_onclick[0] = '\0'; }
                    }
                    pending_btn_idx = idx;
                } else if (s_starts_ci(tag, "/button")) {
                    if (pending_btn_idx >= 0 && pending_btn_idx < app->dom_cnt && al > 0) {
                        acc[al] = '\0';
                        char clean[192]; unescape_entities(acc, clean, sizeof(clean));
                        if (clean[0]) s_copy(app->dom[pending_btn_idx].text, clean, sizeof(app->dom[pending_btn_idx].text));
                        al = 0;
                    }
                    pending_btn_idx = -1;
                } else if (s_starts_ci(tag, "img")) {
                    FLUSH_ACC();
                    char src[220], alt[64];
                    parse_attr(tag, "src", src, sizeof(src));
                    parse_attr(tag, "alt", alt, sizeof(alt));
                    if (src[0] && imgs_loaded < 12) {
                        char iurl[256]; resolve_url(base_url, src, iurl, sizeof(iurl));
                        int iw = 0, ih = 0;
                        uint32_t *pix = image_fetch_decode(iurl, &iw, &ih);
                        if (pix && iw > 0 && ih > 0) {
                            if (iw > 380 && g_api && g_api->scale_argb_fn) {
                                int nh = (ih * 380) / iw;
                                if (nh < 1) nh = 1;
                                uint32_t *sc = g_api->scale_argb_fn(pix, iw, ih, 380, nh);
                                if (sc) { g_api->free_fn(pix); pix = sc; iw = 380; ih = nh; }
                            }
                            int idx = add_dom(app, DOM_IMG, alt[0] ? alt : "Image", href_buf[0] ? href_buf : iurl, "", 0);
                            if (idx >= 0) {
                                app->dom[idx].argb = pix;
                                app->dom[idx].img_w = iw;
                                app->dom[idx].img_h = ih;
                                app->dom[idx].align = cur_align;
                                app->dom[idx].inline_grp = cur_inline_grp;
                            } else {
                                g_api->free_fn(pix);
                            }
                            imgs_loaded++;
                        } else if (alt[0]) {
                            int idx = add_dom(app, DOM_IMG, alt, href_buf[0] ? href_buf : iurl, "", 0);
                            if (idx >= 0) {
                                app->dom[idx].align = cur_align;
                                app->dom[idx].inline_grp = cur_inline_grp;
                            }
                        }
                    }
                }
            }
            p = gt + 1;
            continue;
        }
        if (!in_skip) {
            char c = *p;
            if (c == '\r' || c == '\n' || c == '\t') c = ' ';
            if (al < (int)sizeof(acc) - 2) {
                if (!(c == ' ' && (al == 0 || acc[al - 1] == ' '))) acc[al++] = c;
            }
        }
        p++;
    }
    FLUSH_ACC();
    #undef FLUSH_ACC
}

static int est_node_w(const DomNode *dn, int bw) {
    int max_w = bw - 48;
    int tlen = (int)s_len(dn->text);
    if (dn->kind == DOM_H1) { int w = tlen * 13 + 12; return w < max_w ? w : max_w; }
    if (dn->kind == DOM_H2) { int w = tlen * 9 + 10; return w < max_w ? w : max_w; }
    if (dn->kind == DOM_LINK) { int w = tlen * 8 + 14; return w < 80 ? 80 : (w < max_w ? w : max_w); }
    if (dn->kind == DOM_INPUT) return 320;
    if (dn->kind == DOM_BUTTON) { int w = tlen * 8 + 30; return w < 96 ? 96 : (w > 220 ? 220 : w); }
    if (dn->kind == DOM_IMG) return dn->argb ? dn->img_w : 240;
    int pw = tlen * 8 + 16;
    return (pw > max_w) ? max_w : (pw < 120 ? 120 : pw);
}

static void layout_dom(ChromeApp *app, int bw) {
    int y = 14;
    int col1_y = 0, col2_y = 0;
    bool in_grid = false;
    int row_x = 24;
    int row_max_h = 0;
    uint8_t active_grp = 0;

    for (int i = 0; i < app->dom_cnt; i++) {
        DomNode *dn = &app->dom[i];
        if (dn->kind == DOM_YT_CARD) {
            if (active_grp) { y += row_max_h + 8; active_grp = 0; row_max_h = 0; row_x = 24; }
            if (!in_grid) { in_grid = true; col1_y = y; col2_y = y; }
            int cw = (bw - 56) / 2;
            int th = dn->argb ? dn->img_h : 124;
            dn->w = cw;
            dn->h = th + 62;
            if (col1_y <= col2_y) {
                dn->col = 1; dn->x = 16; dn->y = col1_y; col1_y += dn->h + 12;
            } else {
                dn->col = 2; dn->x = 28 + cw; dn->y = col2_y; col2_y += dn->h + 12;
            }
            y = (col1_y > col2_y) ? col1_y : col2_y;
            continue;
        }
        if (in_grid) { in_grid = false; y = (col1_y > col2_y) ? col1_y : col2_y; }

        dn->col = 0;
        if (dn->kind == DOM_YT_HERO || dn->kind == DOM_YT_SEARCH_BAR || dn->kind == DOM_YT_PLAYER) {
            if (active_grp) { y += row_max_h + 8; active_grp = 0; row_max_h = 0; row_x = 24; }
            dn->x = 16; dn->w = bw - 32; dn->y = y;
            dn->h = (dn->kind == DOM_YT_HERO) ? 52 : (dn->kind == DOM_YT_SEARCH_BAR ? 44 : 500);
            y += dn->h + 6;
            continue;
        }

        int nw = est_node_w(dn, bw);
        int nh = 26;
        if (dn->kind == DOM_H1) nh = 34;
        else if (dn->kind == DOM_H2) nh = 26;
        else if (dn->kind == DOM_LINK) nh = 24;
        else if (dn->kind == DOM_INPUT || dn->kind == DOM_BUTTON) nh = 34;
        else if (dn->kind == DOM_IMG) nh = (dn->argb ? dn->img_h + 24 : 32);
        else if (dn->kind == DOM_HR) { nh = 12; nw = bw - 48; }
        else {
            int chars_per_line = (nw - 8) / 8;
            if (chars_per_line < 30) chars_per_line = 30;
            int lines = ((int)s_len(dn->text) / chars_per_line) + 1;
            if (lines > 5) lines = 5;
            nh = lines * 18 + 6;
        }

        if (dn->inline_grp > 0 && dn->kind != DOM_HR) {
            if (active_grp != dn->inline_grp) {
                if (active_grp != 0) y += row_max_h + 8;
                active_grp = dn->inline_grp;
                row_x = (dn->align == 1 && nw + 150 < bw) ? ((bw - nw - 150) / 2) : 24;
                row_max_h = 0;
            } else if (row_x + nw > bw - 24) {
                y += row_max_h + 6;
                row_x = 24;
                row_max_h = 0;
            }
            dn->x = row_x;
            dn->y = y;
            dn->w = nw;
            dn->h = nh;
            row_x += nw + 12;
            if (nh > row_max_h) row_max_h = nh;
        } else {
            if (active_grp != 0) {
                y += row_max_h + 8;
                active_grp = 0;
                row_max_h = 0;
                row_x = 24;
            }
            dn->w = nw;
            dn->h = nh;
            if (dn->align == 1) {
                dn->x = (bw - nw) / 2;
                if (dn->x < 24) dn->x = 24;
            } else if (dn->align == 2) {
                dn->x = bw - nw - 24;
                if (dn->x < 24) dn->x = 24;
            } else {
                dn->x = 24;
            }
            dn->y = y;
            y += nh + 6;
        }
    }
    if (active_grp != 0) y += row_max_h + 8;
    app->doc_height = y + 28;
}

static void chrome_navigate_now(ChromeApp *app, const char *url);

static bool chrome_looks_like_download_url(const char *url) {
    if (!url || !*url) return false;
    char clean[320]; size_t cl = 0;
    while (url[cl] && url[cl] != '?' && url[cl] != '#' && cl + 1 < sizeof(clean)) {
        clean[cl] = url[cl]; cl++;
    }
    clean[cl] = '\0';
    while (cl > 0 && clean[cl - 1] == '/') { clean[--cl] = '\0'; }
    static const char *const EXTS[] = {
        ".iso", ".zip", ".tar", ".gz", ".tgz", ".bz2", ".xz", ".7z", ".rar",
        ".exe", ".msi", ".nosp", ".img", ".bin", ".rom", ".deb", ".rpm",
        ".pkg", ".dmg", ".apk", ".pdf", ".mp3", ".mp4", ".mkv", ".avi",
        ".wav", ".flac", ".ogg", ".cab", ".vdi", ".vmdk", ".qcow2"
    };
    for (size_t i = 0; i < sizeof(EXTS) / sizeof(EXTS[0]); i++) {
        size_t el = s_len(EXTS[i]);
        if (cl > el && s_starts_ci(clean + cl - el, EXTS[i])) return true;
    }
    const char *iadl = s_find_ci(clean, "archive.org/download/");
    if (iadl) {
        const char *p = iadl + 21;
        const char *sl = s_find(p, "/");
        if (sl && sl[1] != '\0') return true;
    }
    if (s_find_ci(url, "codeload.github.com/")) return true;
    if (s_find_ci(url, "/releases/download/")) return true;
    if (s_find_ci(url, "/archive/refs/")) return true;
    return false;
}

static bool chrome_looks_like_binary(const uint8_t *buf, size_t len) {
    if (!buf || len < 4) return false;
    if (buf[0] == 'P' && buf[1] == 'K' && (buf[2] == 3 || buf[2] == 5)) return true;
    if (buf[0] == 0x7F && buf[1] == 'E' && buf[2] == 'L' && buf[3] == 'F') return true;
    if (buf[0] == 'M' && buf[1] == 'Z') return true;
    if (buf[0] == 0x1F && buf[1] == 0x8B) return true;
    if (buf[0] == '%' && buf[1] == 'P' && buf[2] == 'D' && buf[3] == 'F') return true;
    size_t sample = len < 256 ? len : 256;
    size_t zeros = 0;
    for (size_t i = 0; i < sample; i++) if (buf[i] == 0) zeros++;
    return zeros > 4;
}

static void chrome_navigate(ChromeApp *app, const char *target, bool push_hist) {
    if (!target || !*target) return;
    if (s_starts_ci(target, "javascript:")) {
        const char *code = target + 11;
        if (app->js_enabled) {
            chrome_js_eval(app, code, s_len(code));
            layout_dom(app, 928);
        }
        return;
    }
    char url[320];
    if (s_starts_ci(target, "chrome://") || s_starts_ci(target, "novaos://")) {
        s_copy(url, target, sizeof(url));
    } else if (s_starts_ci(target, "http://") || s_starts_ci(target, "https://")) {
        s_copy(url, target, sizeof(url));
    } else {
        bool has_space = false, has_dot = false;
        for (size_t i = 0; target[i]; i++) {
            if (target[i] == ' ' || target[i] == '\t') has_space = true;
            if (target[i] == '.') has_dot = true;
        }
        if (has_space || (!has_dot && !s_starts_ci(target, "localhost"))) {
            char eq[240];
            url_encode(target, eq, sizeof(eq));
            s_copy(url, SE_SEARCH[app->search_engine % 4], sizeof(url));
            s_cat(url, eq, sizeof(url));
        } else {
            s_copy(url, "https://", sizeof(url));
            s_cat(url, target, sizeof(url));
        }
    }

    if (chrome_looks_like_download_url(url)) {
        chrome_download_file(app, url, NULL);
        return;
    }

    if (app->staged_raw) { g_api->free_fn(app->staged_raw); app->staged_raw = NULL; app->staged_rlen = 0; }
    if (push_hist && app->url[0] && s_cmp(app->url, url) != 0) {
        app->fwd_cnt = 0;
        if (app->hist_cnt < 8) s_copy(app->hist[app->hist_cnt++], app->url, 320);
    }
    s_copy(app->url, url, sizeof(app->url));
    app->url_len = (int)s_len(app->url);
    s_copy(app->pending_nav, url, sizeof(app->pending_nav));
    app->nav_phase = 1;
    app->defer_cnt = 0;
    app->loading = true;
    app->load_pct = 20;
    app->load_bar_until = 0;
    s_copy(app->load_stage, "Connecting...", sizeof(app->load_stage));
    s_copy(app->status, "Loading 20% • Connecting...", sizeof(app->status));
}

static bool ci_tag_is(const char *p, const char *end, const char *tag) {
    size_t tl = s_len(tag);
    if ((size_t)(end - p) < tl + 1) return false;
    for (size_t i = 0; i < tl; i++) {
        if (ch_lo(p[i]) != ch_lo(tag[i])) return false;
    }
    char c = p[tl];
    return (c == '>' || c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '/');
}

static char *chrome_strip_noscript_for_litehtml(const char *src, size_t len, bool js_enabled) {
    if (!src || !g_api || !g_api->malloc_fn) return NULL;
    static const char *HIDE_CSS = "<style>noscript,script,template,.no-js,.js-disabled,.enable-js{display:none!important;}</style>";
    size_t hclen = s_len(HIDE_CSS);
    char *out = (char *)g_api->malloc_fn(len + hclen + 32);
    if (!out) return NULL;
    size_t j = 0;
    const char *p = src, *end = src + len;
    bool injected = false;
    while (p < end && *p) {
        if (*p == '<' && p + 1 < end) {
            if (js_enabled && (ci_tag_is(p + 1, end, "noscript") || ci_tag_is(p + 1, end, "script") || ci_tag_is(p + 1, end, "template"))) {
                const char *close = NULL;
                if (ci_tag_is(p + 1, end, "noscript")) close = s_find_ci(p + 9, "</noscript>");
                else if (ci_tag_is(p + 1, end, "script")) close = s_find_ci(p + 7, "</script>");
                else close = s_find_ci(p + 9, "</template>");
                if (close && close < end) {
                    const char *ce = close;
                    while (ce < end && *ce != '>') ce++;
                    p = (ce < end) ? (ce + 1) : end;
                    continue;
                }
            }
            if (!injected && (ci_tag_is(p + 1, end, "/head") || ci_tag_is(p + 1, end, "body"))) {
                m_cpy(out + j, HIDE_CSS, hclen);
                j += hclen;
                injected = true;
            }
        }
        out[j++] = *p++;
    }
    if (!injected && j + hclen < len + hclen + 31) {
        m_cpy(out + j, HIDE_CSS, hclen);
        j += hclen;
    }
    out[j] = '\0';
    return out;
}

static void sb_append(char *dst, size_t max, const char *s) {
    if (!dst || !s) return;
    s_cat(dst, s, max);
}

static void html_escape_cat(char *dst, size_t max, const char *s) {
    size_t cur = s_len(dst);
    for (size_t i = 0; s && s[i] && cur + 8 < max; i++) {
        char c = s[i];
        if (c == '<') { m_cpy(dst + cur, "&lt;", 4); cur += 4; }
        else if (c == '>') { m_cpy(dst + cur, "&gt;", 4); cur += 4; }
        else if (c == '&') { m_cpy(dst + cur, "&amp;", 5); cur += 5; }
        else if (c == '"') { m_cpy(dst + cur, "&quot;", 6); cur += 6; }
        else dst[cur++] = c;
    }
    dst[cur] = '\0';
}

static void url_decode_in(const char *src, char *dst, size_t max) {
    size_t j = 0;
    for (size_t i = 0; src && src[i] && j + 1 < max; i++) {
        if (src[i] == '+') { dst[j++] = ' '; }
        else if (src[i] == '%' && src[i + 1] && src[i + 2]) {
            char a = ch_lo(src[i + 1]), b = ch_lo(src[i + 2]);
            int hi = (a >= '0' && a <= '9') ? (a - '0') : ((a >= 'a' && a <= 'f') ? (10 + a - 'a') : -1);
            int lo = (b >= '0' && b <= '9') ? (b - '0') : ((b >= 'a' && b <= 'f') ? (10 + b - 'a') : -1);
            if (hi >= 0 && lo >= 0) { dst[j++] = (char)((hi << 4) | lo); i += 2; continue; }
            dst[j++] = src[i];
        } else {
            dst[j++] = src[i];
        }
    }
    dst[j] = '\0';
}

static bool extract_query_param(const char *url, const char *key, char *out, size_t max) {
    out[0] = '\0';
    const char *q = s_find(url, "?");
    if (!q) return false;
    q++;
    size_t kl = s_len(key);
    while (*q) {
        if (s_starts_ci(q, key) && q[kl] == '=') {
            const char *vs = q + kl + 1;
            const char *ve = vs;
            while (*ve && *ve != '&') ve++;
            char raw[256];
            size_t vl = (size_t)(ve - vs);
            if (vl >= sizeof(raw)) vl = sizeof(raw) - 1;
            m_cpy(raw, vs, vl); raw[vl] = '\0';
            url_decode_in(raw, out, max);
            return out[0] != '\0';
        }
        while (*q && *q != '&') q++;
        if (*q == '&') q++;
    }
    return false;
}

static bool chrome_download_file(ChromeApp *app, const char *url, const char *hint_name) {
    if (!app || !url || !*url || !g_api || !g_api->app_ctl_fn) return false;
    (void)hint_name;
    clear_dom(app);
    s_copy(app->url, url, sizeof(app->url));
    app->url_len = (int)s_len(app->url);
    s_copy(app->title, "Downloading File...", sizeof(app->title));
    s_copy(app->status, "Downloading to C:\\Downloads\\...", sizeof(app->status));
    app->loading = false;
    app->load_pct = 55;
    app->load_bar_until = g_api->timer_ms_fn() + 1400ULL;

    char res[320] = {0};
    int rc = g_api->app_ctl_fn("download_to_file", url, res, sizeof(res));
    app->load_pct = 100;
    app->load_bar_until = g_api->timer_ms_fn() + 1200ULL;

    char html[4096];
    html[0] = '\0';
    if (rc == 0 && s_starts_ci(res, "OK|")) {
        const char *p = res + 3;
        char path[160] = {0}, bytes_s[32] = {0};
        size_t i = 0;
        while (*p && *p != '|' && i + 1 < sizeof(path)) path[i++] = *p++;
        path[i] = '\0';
        if (*p == '|') { p++; s_copy(bytes_s, p, sizeof(bytes_s)); }
        app->http_status = 200;
        s_copy(app->title, "Download Complete", sizeof(app->title));
        s_copy(app->status, "Saved ", sizeof(app->status));
        s_cat(app->status, path, sizeof(app->status));
        s_cat(app->status, " (", sizeof(app->status));
        s_cat(app->status, bytes_s, sizeof(app->status));
        s_cat(app->status, " bytes)", sizeof(app->status));

        sb_append(html, sizeof(html),
            "<!DOCTYPE html><html><head><title>Download Complete</title><style>"
            "body{margin:0;padding:24px;font-family:Segoe UI,Arial,sans-serif;background:#eef2f7;color:#0f172a;}"
            ".card{background:#fff;border:1px solid #86efac;border-radius:14px;padding:20px;max-width:760px;}"
            "h1{margin:0 0 10px 0;color:#15803d;font-size:22px;} .p{color:#334155;font-size:14px;}"
            "a{color:#2563eb;font-weight:bold;}</style></head><body><div class='card'>"
            "<h1>Download Complete!</h1><p class='p'><b>Saved To:</b> ");
        html_escape_cat(html, sizeof(html), path);
        sb_append(html, sizeof(html), "<br/><b>Size:</b> ");
        html_escape_cat(html, sizeof(html), bytes_s);
        sb_append(html, sizeof(html), " bytes<br/><b>Source:</b> ");
        html_escape_cat(html, sizeof(html), url);
        sb_append(html, sizeof(html),
            "</p><p><a href='novaos://downloads'>Open C:\\Downloads in File Explorer</a>"
            " &nbsp;&bull;&nbsp; <a href='https://archive.org/'>Archive.org</a>"
            " &nbsp;&bull;&nbsp; <a href='https://github.com/aidaninvents/Nova-OS'>My GitHub</a></p></div></body></html>");
    } else {
        const char *emsg = s_starts_ci(res, "ERR|") ? (res + 4) : (res[0] ? res : "Transfer failed");
        app->http_status = 0;
        s_copy(app->title, "Download Failed", sizeof(app->title));
        s_copy(app->status, emsg, sizeof(app->status));
        sb_append(html, sizeof(html),
            "<!DOCTYPE html><html><head><title>Download Failed</title><style>"
            "body{margin:0;padding:24px;font-family:Segoe UI,Arial,sans-serif;background:#fef2f2;color:#7f1d1d;}"
            ".card{background:#fff;border:1px solid #fca5a5;border-radius:14px;padding:20px;}"
            "a{color:#2563eb;font-weight:bold;}</style></head><body><div class='card'>"
            "<h1>Download Failed</h1><p>");
        html_escape_cat(html, sizeof(html), emsg);
        sb_append(html, sizeof(html), "</p><p><a href='https://archive.org/'>Back to Archive.org</a></p></div></body></html>");
    }
    parse_html_dom(app, app->url, html, s_len(html));
    if (browser_init(944, 530) == 0 && browser_load_html(html, app->url) == 0) {
        app->lh_active = true;
        app->doc_height = browser_get_height();
    }
    layout_dom(app, 928);
    return (rc == 0);
}

static void chrome_open_sysreq_page(ChromeApp *app) {
    char specs[256] = {0};
    if (g_api && g_api->app_ctl_fn) g_api->app_ctl_fn("sys_specs", "", specs, sizeof(specs));
    char ram_s[24] = "512", cpu_s[80] = "x86_64", arch_s[24] = "x64", build_s[32] = "27700.0",
         dsk_s[24] = "512", dfree_s[24] = "400", tpm_s[32] = "None Required";
    const char *sp = specs;
    while (*sp) {
        char k[24] = {0}, v[96] = {0}; size_t ki = 0, vi = 0;
        while (*sp && *sp != '=' && *sp != '|' && ki + 1 < sizeof(k)) k[ki++] = *sp++;
        k[ki] = '\0';
        if (*sp == '=') { sp++; while (*sp && *sp != '|' && vi + 1 < sizeof(v)) v[vi++] = *sp++; }
        v[vi] = '\0';
        if (*sp == '|') sp++;
        if (s_cmp(k, "ram_mb") == 0) s_copy(ram_s, v, sizeof(ram_s));
        else if (s_cmp(k, "cpu") == 0) s_copy(cpu_s, v, sizeof(cpu_s));
        else if (s_cmp(k, "arch") == 0) s_copy(arch_s, v, sizeof(arch_s));
        else if (s_cmp(k, "build") == 0) s_copy(build_s, v, sizeof(build_s));
        else if (s_cmp(k, "disk_mb") == 0) s_copy(dsk_s, v, sizeof(dsk_s));
        else if (s_cmp(k, "disk_free_mb") == 0) s_copy(dfree_s, v, sizeof(dfree_s));
        else if (s_cmp(k, "tpm") == 0) s_copy(tpm_s, v, sizeof(tpm_s));
    }

    char next_ver[32] = "27700.0";
    char min_ram[32] = "256 MB";
    char min_cpu[96] = "1-Core x86 / x86_64 (SSE2)";
    char tpm_req[48] = "None Required";
    static const char * const REPO_URLS[] = {
        "https://raw.githubusercontent.com/aidaninvents/Nova-OS/nosp-repo-27500/updates.json",
        "http://10.0.2.2:8095/nosp-repo-27500/updates.json",
        "http://10.0.2.2:8080/updates.json"
    };
    for (int ri = 0; ri < 3; ri++) {
        uint8_t *jb = NULL; size_t jl = 0; int jst = 0; char err[64] = {0};
        if (g_api && g_api->http_get_fn && g_api->http_get_fn(REPO_URLS[ri], &jb, &jl, &jst, err, sizeof(err)) && jb) {
            if (jst == 200 && jl > 8) {
                char *js = (char *)g_api->malloc_fn(jl + 1);
                if (js) {
                    m_cpy(js, jb, jl); js[jl] = '\0';
                    char tmp[96] = {0};
                    if (extract_json_str_after(js, NULL, "\"next_version\"", tmp, sizeof(tmp)) && tmp[0]) s_copy(next_ver, tmp, sizeof(next_ver));
                    if (extract_json_str_after(js, NULL, "\"min_ram\"", tmp, sizeof(tmp)) && tmp[0]) s_copy(min_ram, tmp, sizeof(min_ram));
                    if (extract_json_str_after(js, NULL, "\"min_cpu\"", tmp, sizeof(tmp)) && tmp[0]) s_copy(min_cpu, tmp, sizeof(min_cpu));
                    if (extract_json_str_after(js, NULL, "\"tpm_required\"", tmp, sizeof(tmp)) && tmp[0]) s_copy(tpm_req, tmp, sizeof(tpm_req));
                    g_api->free_fn(js);
                }
                g_api->free_fn(jb);
                break;
            }
            g_api->free_fn(jb);
        }
    }

    int64_t ram_v = 0, min_ram_v = 0, dfree_v = 0;
    for (size_t i = 0; ram_s[i] >= '0' && ram_s[i] <= '9'; i++) ram_v = ram_v * 10 + (ram_s[i] - '0');
    for (size_t i = 0; min_ram[i] >= '0' && min_ram[i] <= '9'; i++) min_ram_v = min_ram_v * 10 + (min_ram[i] - '0');
    if (min_ram_v == 0) min_ram_v = 256;
    for (size_t i = 0; dfree_s[i] >= '0' && dfree_s[i] <= '9'; i++) dfree_v = dfree_v * 10 + (dfree_s[i] - '0');

    char html[8192];
    html[0] = '\0';
    sb_append(html, sizeof(html),
        "<!DOCTYPE html><html><head><title>Nova OS System Requirements</title><style>"
        "body{margin:0;padding:20px;font-family:Segoe UI,Arial,sans-serif;background:#eef2f7;color:#0f172a;}"
        ".hdr{background:linear-gradient(135deg,#0f172a,#1d4ed8);color:#fff;padding:18px;border-radius:14px;margin-bottom:16px;}"
        ".hdr h1{margin:0 0 6px 0;font-size:21px;} .hdr p{margin:0;color:#bae6fd;font-size:13px;}"
        ".tbl{background:#fff;border:1px solid #cbd5e1;border-radius:12px;overflow:hidden;margin-bottom:16px;}"
        "table{width:100%;border-collapse:collapse;} th{background:#f1f5f9;text-align:left;padding:10px 14px;font-size:13px;border-bottom:1px solid #cbd5e1;}"
        "td{padding:10px 14px;border-bottom:1px solid #e2e8f0;font-size:13px;}"
        ".ok{background:#dcfce7;color:#166534;padding:3px 10px;border-radius:10px;font-weight:bold;font-size:12px;}"
        ".warn{background:#fee2e2;color:#991b1b;padding:3px 10px;border-radius:10px;font-weight:bold;font-size:12px;}"
        "a{color:#2563eb;font-weight:bold;}</style></head><body><div class='hdr'>"
        "<h1>Nova OS Next Update System Requirements (novaos://system-requirements)</h1>"
        "<p>Live target version from update server: Build ");
    html_escape_cat(html, sizeof(html), next_ver);
    sb_append(html, sizeof(html), " &bull; Auto-updated with every Nova OS release</p></div><div class='tbl'><table>"
        "<tr><th>Component</th><th>Minimum Required</th><th>Your PC</th><th>Compatibility</th></tr>"
        "<tr><td><b>Memory (RAM)</b></td><td>");
    html_escape_cat(html, sizeof(html), min_ram);
    sb_append(html, sizeof(html), "</td><td>");
    html_escape_cat(html, sizeof(html), ram_s);
    sb_append(html, sizeof(html), " MB</td><td><span class='");
    sb_append(html, sizeof(html), ram_v >= min_ram_v ? "ok'>PASS" : "warn'>LOW RAM");
    sb_append(html, sizeof(html), "</span></td></tr><tr><td><b>Processor (CPU)</b></td><td>");
    html_escape_cat(html, sizeof(html), min_cpu);
    sb_append(html, sizeof(html), "</td><td>");
    html_escape_cat(html, sizeof(html), cpu_s);
    sb_append(html, sizeof(html), " (");
    html_escape_cat(html, sizeof(html), arch_s);
    sb_append(html, sizeof(html), ")</td><td><span class='ok'>PASS</span></td></tr><tr><td><b>TPM Security Chip</b></td><td>");
    html_escape_cat(html, sizeof(html), tpm_req);
    sb_append(html, sizeof(html), "</td><td>");
    html_escape_cat(html, sizeof(html), tpm_s);
    sb_append(html, sizeof(html), "</td><td><span class='ok'>NONE REQUIRED</span></td></tr>"
        "<tr><td><b>Disk Space</b></td><td>128 MB Free</td><td>");
    html_escape_cat(html, sizeof(html), dfree_s);
    sb_append(html, sizeof(html), " MB free / ");
    html_escape_cat(html, sizeof(html), dsk_s);
    sb_append(html, sizeof(html), " MB total</td><td><span class='");
    sb_append(html, sizeof(html), dfree_v >= 128 ? "ok'>PASS" : "warn'>LOW DISK");
    sb_append(html, sizeof(html), "</span></td></tr><tr><td><b>Current OS Build</b></td><td>Nova OS 1.0+</td><td>Build ");
    html_escape_cat(html, sizeof(html), build_s);
    sb_append(html, sizeof(html), "</td><td><span class='ok'>ELIGIBLE</span></td></tr></table></div>"
        "<p><a href='chrome://css'>Multi-Font CSS3 Demo</a> &nbsp;&bull;&nbsp; <a href='https://archive.org/'>Internet Archive</a> &nbsp;&bull;&nbsp; <a href='https://github.com/aidaninvents/Nova-OS'>My GitHub</a></p></body></html>");

    app->loading = false;
    app->load_pct = 100;
    app->load_bar_until = g_api->timer_ms_fn() + 800ULL;
    app->http_status = 200;
    app->is_youtube = false;
    s_copy(app->title, "Nova OS System Requirements", sizeof(app->title));
    s_copy(app->status, "HTTP 200 • Ready for Build ", sizeof(app->status));
    s_cat(app->status, next_ver, sizeof(app->status));
    parse_html_dom(app, app->url, html, s_len(html));
    if (browser_init(944, 530) == 0 && browser_load_html(html, app->url) == 0) {
        app->lh_active = true;
        app->doc_height = browser_get_height();
    }
    layout_dom(app, 928);
}

static void chrome_finish_loaded_doc(ChromeApp *app) {
    uint8_t *raw = app->staged_raw;
    size_t rlen = app->staged_rlen;
    int st = app->staged_http;
    app->staged_raw = NULL;
    app->staged_rlen = 0;
    app->staged_http = 0;
    app->nav_phase = 0;
    if (!raw) {
        app->loading = false;
        app->load_pct = 100;
        app->load_bar_until = g_api->timer_ms_fn() + 700ULL;
        return;
    }

    char *html = (char *)g_api->malloc_fn(rlen + 1);
    if (html) {
        m_cpy(html, raw, rlen);
        html[rlen] = '\0';

        /* If bare-metal offline TLS hit a search-engine JS-BotGuard redirect wall, query DuckDuckGo HTML live */
        if ((s_find_ci(app->url, "google.") || s_find_ci(app->url, "httpservice/retry/enablejs")) &&
            (s_find_ci(html, "httpservice/retry/enablejs") || s_find_ci(html, "JavaScript must be enabled"))) {
            char sq[192] = {0};
            if (!extract_query_param(app->url, "q", sq, sizeof(sq))) s_copy(sq, "nova os", sizeof(sq));
            char eq[256] = {0}, ddg_u[320] = {0};
            url_encode(sq, eq, sizeof(eq));
            s_copy(ddg_u, "https://html.duckduckgo.com/html/?q=", sizeof(ddg_u));
            s_cat(ddg_u, eq, sizeof(ddg_u));
            uint8_t *d2 = NULL; size_t l2 = 0; int st2 = 0; char err2[64] = {0};
            if (g_api->http_get_fn(ddg_u, &d2, &l2, &st2, err2, sizeof(err2)) && d2 && l2 > 200) {
                g_api->free_fn(html);
                g_api->free_fn(raw);
                raw = d2; rlen = l2; st = st2;
                s_copy(app->url, ddg_u, sizeof(app->url));
                app->url_len = (int)s_len(app->url);
                html = (char *)g_api->malloc_fn(rlen + 1);
                if (html) { m_cpy(html, raw, rlen); html[rlen] = '\0'; }
            } else if (d2) {
                g_api->free_fn(d2);
            }
        }

        if (html && chrome_looks_like_binary(raw, rlen)) {
            g_api->free_fn(html);
            g_api->free_fn(raw);
            chrome_download_file(app, app->url, NULL);
            return;
        }
        if (app->is_youtube) {
            char vid[20];
            if (extract_yt_video_id(app->url, vid, sizeof(vid))) {
                yt_load_watch(app, vid, html);
            } else {
                yt_parse_feed_json(app, html);
                yt_build_home_dom(app, true);
            }
        } else {
            s_copy(app->title, "Nova Chrome", sizeof(app->title));
            size_t lh_cp = rlen < sizeof(app->last_html) - 1 ? rlen : sizeof(app->last_html) - 1;
            m_cpy(app->last_html, html, lh_cp);
            app->last_html[lh_cp] = '\0';
            g_lh_fetch_cnt = 0;
            parse_html_dom(app, app->url, html, rlen);
            g_lh_fetch_cnt = 0;
            chrome_run_scripts(app, app->url, html, rlen);
            char *clean_html = chrome_strip_noscript_for_litehtml(html, rlen, app->js_enabled);
            int bi_rc = browser_init(944, 530);
            if (bi_rc == 0 && browser_load_html(clean_html ? clean_html : html, app->url) == 0) {
                app->lh_active = true;
                app->doc_height = browser_get_height();
                if (g_api && g_api->log_fn) g_api->log_fn("[CHROME] load_html ok h=%d dom=%d\n", app->doc_height, app->dom_cnt);
            } else if (app->js_enabled) {
                for (int si = 0; si < app->ext_script_cnt; si++) {
                    uint8_t *sd = NULL; size_t sl = 0; int sst = 0; char serr[64] = {0};
                    if (g_api->http_get_fn(app->ext_scripts[si], &sd, &sl, &sst, serr, sizeof(serr)) && sd) {
                        if (sst == 200 && sl > 0 && sl < 262144) chrome_js_eval(app, (const char *)sd, sl);
                        g_api->free_fn(sd);
                    }
                }
            }
            if (clean_html) g_api->free_fn(clean_html);
            if (app->dom_cnt == 0 && !app->lh_active) {
                add_dom(app, DOM_H2, "Loaded Document", "", "", 0);
                add_dom(app, DOM_P, html, "", "", 0);
            }
        }
        g_api->free_fn(html);
    }
    g_api->free_fn(raw);

    char num[16]; i_toa(st, num, sizeof(num));
    s_copy(app->status, "HTTP ", sizeof(app->status));
    s_cat(app->status, num, sizeof(app->status));
    s_cat(app->status, " • ", sizeof(app->status));
    i_toa((int64_t)(rlen / 1024), num, sizeof(num));
    s_cat(app->status, num, sizeof(app->status));
    s_cat(app->status, " KB • ", sizeof(app->status));
    if (app->lh_active && !app->show_dom_mode) {
        s_cat(app->status, "Live HTML5+CSS3", sizeof(app->status));
    } else {
        i_toa(app->dom_cnt, num, sizeof(num));
        s_cat(app->status, num, sizeof(app->status));
        s_cat(app->status, " Elements", sizeof(app->status));
    }
    if (app->js_enabled) {
        s_cat(app->status, " | JS:", sizeof(app->status));
        i_toa(app->js_exec_cnt, num, sizeof(num));
        s_cat(app->status, num, sizeof(app->status));
    }
    layout_dom(app, 928);
    app->loading = false;
    app->load_pct = 100;
    app->load_bar_until = g_api->timer_ms_fn() + 1000ULL;
    s_copy(app->load_stage, "Loaded", sizeof(app->load_stage));
}

static void chrome_find_next(ChromeApp *app) {
    if (!app || !app->find_q[0]) return;
    for (int i = 0; i < app->dom_cnt; i++) {
        if (s_find_ci(app->dom[i].text, app->find_q) != NULL) {
            app->scroll = app->dom[i].y > 40 ? app->dom[i].y - 40 : 0;
            s_copy(app->status, "Found match: ", sizeof(app->status));
            s_cat(app->status, app->find_q, sizeof(app->status));
            return;
        }
    }
    s_copy(app->status, "No match for: ", sizeof(app->status));
    s_cat(app->status, app->find_q, sizeof(app->status));
}

static void chrome_open_bookmarks_page(ChromeApp *app) {
    app->loading = false; app->load_pct = 100; app->http_status = 200;
    app->load_bar_until = g_api->timer_ms_fn() + 600ULL;
    s_copy(app->title, "Bookmarks", sizeof(app->title));
    s_copy(app->status, "chrome://bookmarks", sizeof(app->status));
    char html[2048];
    s_copy(html, "<!DOCTYPE html><html><head><title>Bookmarks</title><style>body{margin:0;padding:24px;font-family:Segoe UI,Arial,sans-serif;background:#eef2f7;color:#0f172a;}.card{background:#fff;border:1px solid #cbd5e1;border-radius:12px;padding:18px;}a{color:#2563eb;font-weight:bold;}</style></head><body><div class='card'><h1>Saved Bookmarks</h1>", sizeof(html));
    uint8_t *d = NULL; size_t sz = 0;
    if (g_api && g_api->vfs_read_fn && g_api->vfs_read_fn("C:\\SYSTEM\\CHROME_BM.TXT", &d, &sz) && d) {
        size_t i = 0;
        while (i < sz) {
            char ttl[64], u[240]; size_t tk = 0, uk = 0;
            while (i < sz && d[i] != '|' && d[i] != '\n') { if (tk + 1 < sizeof(ttl)) ttl[tk++] = (char)d[i]; i++; }
            ttl[tk] = '\0';
            if (i < sz && d[i] == '|') i++;
            while (i < sz && d[i] != '\n' && d[i] != '\r') { if (uk + 1 < sizeof(u)) u[uk++] = (char)d[i]; i++; }
            u[uk] = '\0';
            while (i < sz && (d[i] == '\n' || d[i] == '\r')) i++;
            if (uk > 0) {
                s_cat(html, "<p><a href='", sizeof(html)); s_cat(html, u, sizeof(html));
                s_cat(html, "'>", sizeof(html)); s_cat(html, ttl[0] ? ttl : u, sizeof(html));
                s_cat(html, "</a> &mdash; ", sizeof(html)); s_cat(html, u, sizeof(html)); s_cat(html, "</p>", sizeof(html));
            }
        }
        g_api->free_fn(d);
    } else {
        s_cat(html, "<p>No bookmarks yet. Press <b>Ctrl+D</b> or use <b>... &rarr; Bookmark This Page</b>.</p>", sizeof(html));
    }
    s_cat(html, "</div></body></html>", sizeof(html));
    parse_html_dom(app, app->url, html, s_len(html));
    if (browser_init(944, 530) == 0 && browser_load_html(html, app->url) == 0) {
        app->lh_active = true; app->doc_height = browser_get_height();
    }
    layout_dom(app, 928);
}

static void chrome_open_history_page(ChromeApp *app) {
    app->loading = false; app->load_pct = 100; app->http_status = 200;
    app->load_bar_until = g_api->timer_ms_fn() + 600ULL;
    s_copy(app->title, "History", sizeof(app->title));
    s_copy(app->status, "chrome://history", sizeof(app->status));
    char html[2048];
    s_copy(html, "<!DOCTYPE html><html><head><title>History</title><style>body{margin:0;padding:24px;font-family:Segoe UI,Arial,sans-serif;background:#eef2f7;color:#0f172a;}.card{background:#fff;border:1px solid #cbd5e1;border-radius:12px;padding:18px;}a{color:#2563eb;font-weight:bold;}</style></head><body><div class='card'><h1>Session History</h1>", sizeof(html));
    if (app->hist_cnt == 0) {
        s_cat(html, "<p>No session history entries yet.</p>", sizeof(html));
    } else {
        for (int i = app->hist_cnt - 1; i >= 0; i--) {
            s_cat(html, "<p><a href='", sizeof(html)); s_cat(html, app->hist[i], sizeof(html));
            s_cat(html, "'>", sizeof(html)); s_cat(html, app->hist[i], sizeof(html)); s_cat(html, "</a></p>", sizeof(html));
        }
    }
    s_cat(html, "</div></body></html>", sizeof(html));
    parse_html_dom(app, app->url, html, s_len(html));
    if (browser_init(944, 530) == 0 && browser_load_html(html, app->url) == 0) {
        app->lh_active = true; app->doc_height = browser_get_height();
    }
    layout_dom(app, 928);
}

static void chrome_open_source_page(ChromeApp *app) {
    app->loading = false; app->load_pct = 100; app->http_status = 200;
    app->load_bar_until = g_api->timer_ms_fn() + 600ULL;
    s_copy(app->title, "Page Source", sizeof(app->title));
    s_copy(app->status, "chrome://source", sizeof(app->status));
    char html[6144];
    s_copy(html, "<!DOCTYPE html><html><head><title>Page Source</title><style>body{margin:0;padding:18px;font-family:Consolas,monospace;background:#0f172a;color:#e2e8f0;}pre{white-space:pre-wrap;font-size:12px;line-height:1.45;background:#020617;padding:14px;border-radius:10px;border:1px solid #334155;}</style></head><body><h2>Source Preview</h2><pre>", sizeof(html));
    size_t k = s_len(html);
    for (size_t i = 0; app->last_html[i] && k + 8 < sizeof(html) - 32; i++) {
        char c = app->last_html[i];
        if (c == '<') { m_cpy(html + k, "&lt;", 4); k += 4; }
        else if (c == '>') { m_cpy(html + k, "&gt;", 4); k += 4; }
        else if (c == '&') { m_cpy(html + k, "&amp;", 5); k += 5; }
        else { html[k++] = c; }
    }
    html[k] = '\0';
    if (!app->last_html[0]) s_cat(html, "(no external HTML loaded yet)", sizeof(html));
    s_cat(html, "</pre></body></html>", sizeof(html));
    parse_html_dom(app, app->url, html, s_len(html));
    if (browser_init(944, 530) == 0 && browser_load_html(html, app->url) == 0) {
        app->lh_active = true; app->doc_height = browser_get_height();
    }
    layout_dom(app, 928);
}

static void chrome_open_newtab_page(ChromeApp *app) {
    app->loading = false; app->load_pct = 100; app->http_status = 200;
    app->load_bar_until = g_api->timer_ms_fn() + 600ULL;
    s_copy(app->title, "New Tab", sizeof(app->title));
    s_copy(app->status, "chrome://newtab", sizeof(app->status));
    static const char *NT_HTML =
        "<!DOCTYPE html><html><head><title>New Tab</title><style>"
        "body{margin:0;padding:32px;font-family:Segoe UI,Arial,sans-serif;background:#0f172a;color:#f8fafc;}"
        ".box{max-width:680px;margin:0 auto;text-align:center;}"
        ".card{display:inline-block;background:#1e293b;border:1px solid #334155;border-radius:10px;padding:10px 16px;margin:6px;}"
        "a{color:#38bdf8;text-decoration:none;font-weight:bold;}"
        "</style></head><body><div class='box'>"
        "<h1>Nova Chrome</h1>"
        "<p>Fast Bare-Metal HTML5 + CSS3 + QuickJS ES2023</p>"
        "<form action='https://www.google.com/search'><input name='q' placeholder='Search Google or type URL...'/><button>Search</button></form>"
        "<div class='card'><a href='https://www.youtube.com/'>YouTube</a></div>"
        "<div class='card'><a href='https://www.google.com/'>Google</a></div>"
        "<div class='card'><a href='https://github.com/aidaninvents/Nova-OS'>Nova OS GitHub</a></div>"
        "<div class='card'><a href='https://archive.org/'>Archive.org</a></div>"
        "<div class='card'><a href='chrome://bookmarks'>Bookmarks</a></div>"
        "<div class='card'><a href='chrome://history'>History</a></div>"
        "<div class='card'><a href='chrome://settings'>Settings</a></div>"
        "<div class='card'><a href='chrome://css'>CSS + SVG Demo</a></div>"
        "</div></body></html>";
    parse_html_dom(app, app->url, NT_HTML, s_len(NT_HTML));
    if (browser_init(944, 530) == 0 && browser_load_html(NT_HTML, app->url) == 0) {
        app->lh_active = true; app->doc_height = browser_get_height();
    }
    layout_dom(app, 928);
}

static void chrome_open_settings_page(ChromeApp *app) {
    app->loading = false; app->load_pct = 100; app->http_status = 200;
    app->load_bar_until = g_api->timer_ms_fn() + 600ULL;
    s_copy(app->title, "Chrome Settings", sizeof(app->title));
    s_copy(app->status, "chrome://settings", sizeof(app->status));
    char html[2048];
    s_copy(html, "<!DOCTYPE html><html><head><title>Chrome Settings</title><style>body{margin:0;padding:24px;font-family:Segoe UI,Arial,sans-serif;background:#eef2f7;color:#0f172a;}.card{background:#fff;border:1px solid #cbd5e1;border-radius:12px;padding:18px;margin-bottom:12px;}a{color:#2563eb;font-weight:bold;}</style></head><body><div class='card'><h1>Nova Chrome Settings</h1>", sizeof(html));
    s_cat(html, "<p><b>Web Mode:</b> ", sizeof(html)); s_cat(html, app->use_live_web ? "Live Web" : "HTML5+CSS3", sizeof(html));
    s_cat(html, " &nbsp;|&nbsp; <b>JavaScript:</b> ", sizeof(html)); s_cat(html, app->js_enabled ? "ON (QuickJS ES2023)" : "OFF", sizeof(html));
    s_cat(html, " &nbsp;|&nbsp; <b>Search Engine:</b> ", sizeof(html)); s_cat(html, SE_NAMES[app->search_engine % 4], sizeof(html));
    s_cat(html, "</p><p><b>User-Agent:</b> ", sizeof(html)); s_cat(html, app->ua_custom ? app->custom_ua : "Browser Default", sizeof(html));
    s_cat(html, "</p><p><a href='chrome://cycle-se'>Change Search Engine</a> &nbsp;&bull;&nbsp; <a href='chrome://bookmarks'>View Bookmarks</a> &nbsp;&bull;&nbsp; <a href='chrome://history'>View History</a> &nbsp;&bull;&nbsp; <a href='chrome://clear-bookmarks'>Clear Bookmarks</a> &nbsp;&bull;&nbsp; <a href='chrome://clear-history'>Clear History</a></p></div></body></html>", sizeof(html));
    parse_html_dom(app, app->url, html, s_len(html));
    if (browser_init(944, 530) == 0 && browser_load_html(html, app->url) == 0) {
        app->lh_active = true; app->doc_height = browser_get_height();
    }
    layout_dom(app, 928);
}

static void chrome_navigate_now(ChromeApp *app, const char *url) {
    s_copy(app->url, url, sizeof(app->url));
    app->url_len = (int)s_len(app->url);
    s_copy(app->status, "Loading 35% • Fetching Live Page...", sizeof(app->status));
    clear_dom(app);
    chrome_js_reset(app);
    app->loading = true;
    app->load_pct = 35;
    app->nav_phase = 0;

    if (s_starts_ci(app->url, "novaos://system-requirements") || s_starts_ci(app->url, "chrome://system-requirements")) {
        chrome_open_sysreq_page(app);
        return;
    }
    if (s_starts_ci(app->url, "chrome://newtab") || s_starts_ci(app->url, "chrome://home")) {
        chrome_open_newtab_page(app);
        return;
    }
    if (s_starts_ci(app->url, "chrome://bookmarks")) {
        chrome_open_bookmarks_page(app);
        return;
    }
    if (s_starts_ci(app->url, "chrome://history")) {
        chrome_open_history_page(app);
        return;
    }
    if (s_starts_ci(app->url, "chrome://source")) {
        chrome_open_source_page(app);
        return;
    }
    if (s_starts_ci(app->url, "chrome://settings")) {
        chrome_open_settings_page(app);
        return;
    }
    if (s_starts_ci(app->url, "chrome://cycle-se")) {
        chrome_cycle_se(app);
        chrome_open_settings_page(app);
        return;
    }
    if (s_starts_ci(app->url, "chrome://clear-bookmarks")) {
        if (g_api && g_api->vfs_delete_fn) g_api->vfs_delete_fn("C:\\SYSTEM\\CHROME_BM.TXT");
        chrome_open_settings_page(app);
        s_copy(app->status, "Cleared saved bookmarks", sizeof(app->status));
        return;
    }
    if (s_starts_ci(app->url, "chrome://clear-history")) {
        app->hist_cnt = 0;
        chrome_open_settings_page(app);
        s_copy(app->status, "Cleared session history", sizeof(app->status));
        return;
    }
    if (s_starts_ci(app->url, "novaos://downloads") || s_starts_ci(app->url, "chrome://downloads")) {
        if (g_api && g_api->app_ctl_fn) g_api->app_ctl_fn("open_downloads", "", NULL, 0);
        app->loading = false;
        app->load_pct = 100;
        app->load_bar_until = g_api->timer_ms_fn() + 600ULL;
        app->http_status = 200;
        s_copy(app->title, "Nova Chrome Downloads", sizeof(app->title));
        s_copy(app->status, "Opened C:\\Downloads in File Explorer", sizeof(app->status));
        static const char *DL_PAGE =
            "<!DOCTYPE html><html><head><title>Downloads</title><style>"
            "body{margin:0;padding:24px;font-family:Segoe UI,Arial,sans-serif;background:#eef2f7;color:#0f172a;}"
            ".card{background:#fff;border:1px solid #cbd5e1;border-radius:14px;padding:20px;}"
            "a{color:#2563eb;font-weight:bold;}</style></head><body><div class='card'>"
            "<h1>C:\\Downloads</h1><p>File Explorer has been opened to <b>C:\\Downloads</b>. Any ISO, ZIP, EXE, NOSP, or Archive.org file clicked in Nova Chrome streams directly to C:\\Downloads without running out of RAM.</p>"
            "<p><a href='https://archive.org/'>Browse Internet Archive (archive.org)</a> &nbsp;&bull;&nbsp; "
            "<a href='https://github.com/aidaninvents/Nova-OS'>Browse My GitHub</a> &nbsp;&bull;&nbsp; "
            "<a href='novaos://system-requirements'>Check System Requirements</a></p></div></body></html>";
        parse_html_dom(app, app->url, DL_PAGE, s_len(DL_PAGE));
        if (browser_init(944, 530) == 0 && browser_load_html(DL_PAGE, app->url) == 0) {
            app->lh_active = true;
            app->doc_height = browser_get_height();
        }
        layout_dom(app, 928);
        return;
    }
    if (s_starts_ci(app->url, "chrome://css")) {
        static const char *CSS_DEMO =
            "<!DOCTYPE html><html><head><title>Nova Chrome - Bare-Metal HTML5 + CSS3 + ES2023</title>"
            "<style>"
            "body{margin:0;padding:18px;font-family:Segoe UI,Roboto,Arial,sans-serif;background:#eef2f7;color:#0f172a;}"
            ".nav{display:flex;justify-content:space-between;align-items:center;background:linear-gradient(135deg,#0f172a,#1e3a8a);color:#fff;padding:14px 18px;border-radius:14px;margin-bottom:16px;}"
            ".brand{display:flex;align-items:center;gap:10px;font-size:20px;font-weight:bold;color:#f8fafc;}"
            ".pills{display:flex;gap:8px;}"
            ".pill{background:#1e293b;color:#7dd3fc;padding:5px 12px;border:1px solid #38bdf8;border-radius:16px;font-size:12px;font-family:Consolas,monospace;}"
            ".hero{background:linear-gradient(135deg,#ffffff,#e0f2fe);border:1px solid #bae6fd;border-radius:14px;padding:18px;margin-bottom:16px;}"
            ".hero h1{margin:0 0 8px 0;font-size:22px;color:#0369a1;font-family:Georgia,serif;}"
            ".hero p{margin:0 0 10px 0;font-size:14px;color:#334155;}"
            ".grid{display:grid;grid-template-columns:1fr 1fr 1fr;gap:14px;margin-bottom:16px;}"
            ".card{background:#ffffff;border:1px solid #cbd5e1;border-radius:12px;padding:14px;}"
            ".card h3{margin:0 0 8px 0;font-size:15px;color:#1d4ed8;border-bottom:2px solid #e2e8f0;padding-bottom:6px;}"
            ".card p{margin:0 0 8px 0;font-size:13px;color:#475569;}"
            ".badge{display:inline-block;background:#dcfce7;color:#166534;padding:3px 10px;border:1px solid #86efac;border-radius:12px;font-size:12px;font-weight:bold;}"
            ".tblwrap{background:#ffffff;border:1px solid #cbd5e1;border-radius:12px;overflow:hidden;}"
            "table{width:100%;border-collapse:collapse;background:#ffffff;}"
            "th{background:#f1f5f9;color:#0f172a;text-align:left;padding:9px 12px;border-bottom:1px solid #cbd5e1;font-size:13px;}"
            "td{padding:8px 12px;border-bottom:1px solid #e2e8f0;font-size:13px;color:#334155;}"
            "a{color:#2563eb;font-weight:bold;}"
            "</style></head><body>"
            "<div class='nav'><div class='brand'>"
            "<img width='28' height='28' src=\"data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 64 64'><circle cx='32' cy='32' r='28' fill='%2338bdf8'/><circle cx='32' cy='32' r='16' fill='%230f172a'/><circle cx='32' cy='32' r='11' fill='%2338bdf8'/></svg>\"/>"
            "<span>Nova Chrome Bare-Metal Engine</span></div>"
            "<div class='pills'><span class='pill'>11 TTF Families</span><span class='pill'>CSS3 + SVG</span><span class='pill'>QuickJS ES2023</span><span class='pill'>Streaming DL</span></div></div>"
            "<div class='hero'><h1>Native Bare-Metal HTML5, Real Multi-Font Pack &amp; ES2023</h1>"
            "<p>Bundled TrueType suite: Segoe UI / Calibri, Arial / Helvetica, Times New Roman, Georgia / Cambria, Roboto, DejaVu Sans/Serif, Courier New, Consolas &amp; Impact.</p>"
            "<a href='novaos://system-requirements'>System Requirements</a> &nbsp;&bull;&nbsp; <a href='https://archive.org/'>Internet Archive</a> &nbsp;&bull;&nbsp; <a href='https://github.com/aidaninvents/Nova-OS'>My GitHub</a></div>"
            "<div class='grid'>"
            "<div class='card'><h3>11 TrueType Font Families</h3><p>Anti-aliased stb_truetype with 38 font faces (Regular, Bold, Italic, Condensed, Monospace, Serif) mapped by CSS font-family.</p><span class='badge'>Active</span></div>"
            "<div class='card'><h3>Streaming Downloads</h3><p>Archive.org ISOs, GitHub releases, ZIP, EXE &amp; NOSP files stream straight to C:\\Downloads in 4KB clusters.</p><span class='badge'>Active</span></div>"
            "<div class='card'><h3>QuickJS ES2023 Engine</h3><p>Full let/const, arrow functions, classes, Promises, BigInt, RegExp &amp; BearSSL TLS 1.2 native networking.</p><span class='badge'>Active</span></div>"
            "</div>"
            "<div class='tblwrap'><table><tr><th>Subsystem</th><th>Standard / Codec</th><th>Execution Layer</th></tr>"
            "<tr><td>Typography &amp; Vector</td><td>TrueType (.ttf) + NanoSVG + PNG/JPEG/GIF</td><td>Bare-Metal .NOSP ELF64</td></tr>"
            "<tr><td>Layout &amp; Paint</td><td>WHATWG HTML5 + LiteHTML CSS3 Grid/Flex/Gradients</td><td>Bare-Metal .NOSP ELF64</td></tr>"
            "<tr><td>JavaScript Engine</td><td>QuickJS 0.8.0 (ECMAScript 2023 + Promise + LibBF)</td><td>Bare-Metal .NOSP ELF64</td></tr>"
            "<tr><td>Optional CDP Live</td><td>Host Chromium Viewport Tiles (10.0.2.2:8095)</td><td>Hybrid Bridge</td></tr></table></div>"
            "<script>const ver='ES2023'; Promise.resolve(42).then(v=>console.log(`chrome://css ready (${ver}, probe=${v})`));</script>"
            "</body></html>";
        app->loading = false;
        app->load_pct = 100;
        app->load_bar_until = g_api->timer_ms_fn() + 800ULL;
        app->http_status = 200;
        app->is_youtube = false;
        g_lh_fetch_cnt = 0;
        chrome_run_scripts(app, app->url, CSS_DEMO, s_len(CSS_DEMO));
        parse_html_dom(app, app->url, CSS_DEMO, s_len(CSS_DEMO));
        if (browser_init(944, 530) == 0 && browser_load_html(CSS_DEMO, app->url) == 0) {
            app->lh_active = true;
            app->doc_height = browser_get_height();
        }
        layout_dom(app, 928);
        s_copy(app->status, "HTTP 200 • HTML5 + CSS3 + TTF + SVG + QuickJS ES2023", sizeof(app->status));
        return;
    }

    if (s_starts_ci(app->url, "chrome://js")) {
        static const char *JS_DEMO =
            "<html><head><title>Nova Chrome QuickJS 0.8.0 (ES2023)</title></head><body>"
            "<h1>Nova Chrome JavaScript Engine (QuickJS 0.8.0 ES2023)</h1>"
            "<p id='jsres'>Running ES2023 benchmark...</p>"
            "<button id='btn1' onclick=\"const sq=(n)=>Math.sqrt(n); document.getElementById('jsres').innerHTML=`Clicked! sqrt(144)=${sq(144)}, BigInt=${(1n<<20n)}n`;\">Run ES2023 Click Handler</button>"
            "<a href=\"javascript:alert('ES2023 javascript:alert() OK!')\">Test javascript:alert()</a>"
            "<script>"
            "const arr = Array.from({length: 100}, (_, i) => i + 1);"
            "const sum = arr.reduce((a, b) => a + b, 0);"
            "class EngineInfo { constructor(name, spec) { this.name = name; this.spec = spec; } }"
            "const eng = new EngineInfo('QuickJS 0.8.0', 'ES2023');"
            "const msg = `ES2023 OK! Sum=${sum}, sqrt(625)=${Math.sqrt(625)}, 2^64=${(1n<<64n)}n (${eng.name})`;"
            "console.log(msg);"
            "document.getElementById('jsres').innerHTML = msg;"
            "</script>"
            "<script>Promise.resolve('Microtask Promise.then()').then(tag => document.write(`<p>${tag} + template literals active in bare-metal Nova Chrome!</p>`));</script>"
            "</body></html>";
        app->loading = false;
        app->load_pct = 100;
        app->load_bar_until = g_api->timer_ms_fn() + 700ULL;
        app->http_status = 200;
        app->is_youtube = false;
        parse_html_dom(app, app->url, JS_DEMO, s_len(JS_DEMO));
        layout_dom(app, 928);
        s_copy(app->status, app->js_enabled ? "JS: ON (QuickJS ES2023 executed)" : "JS: OFF", sizeof(app->status));
        return;
    }

    app->is_youtube = (s_find_ci(app->url, "youtube.com") != NULL || s_find_ci(app->url, "youtu.be") != NULL);

    if (app->use_live_web) {
        if (web_open_live(app, app->url)) {
            app->loading = false;
            app->load_pct = 100;
            app->load_bar_until = g_api->timer_ms_fn() + 800ULL;
            return;
        }
    }

    uint8_t *raw = NULL; size_t rlen = 0; int st = 0; char err[128] = {0};
    bool ok = g_api->http_get_fn(app->url, &raw, &rlen, &st, err, sizeof(err));
    app->http_status = st;

    if (!ok || !raw) {
        app->loading = false;
        app->load_pct = 100;
        app->load_bar_until = g_api->timer_ms_fn() + 600ULL;
        if (g_api && g_api->log_fn) g_api->log_fn("[CHROME] nav fail %s (%s)\n", app->url, err);
        s_copy(app->title, "Connection Failed", sizeof(app->title));
        s_copy(app->status, err[0] ? err : "HTTPS fetch error", sizeof(app->status));
        add_dom(app, DOM_H1, "Unable to reach site", "", "", 0);
        add_dom(app, DOM_P, app->status, "", "", 0);
        add_dom(app, DOM_LINK, "Try YouTube Watch (Big Buck Bunny 4K)", "https://www.youtube.com/watch?v=aqz-KE-bpKQ", "", 0);
        add_dom(app, DOM_LINK, "Try Example.com", "https://example.com/", "", 0);
        layout_dom(app, 928);
        return;
    }

    app->staged_raw = raw;
    app->staged_rlen = rlen;
    app->staged_http = st;
    app->nav_phase = 2;
    app->defer_cnt = 0;
    app->load_pct = 72;
    s_copy(app->load_stage, "Decoding Images & Elements...", sizeof(app->load_stage));
    s_copy(app->status, "Loading 72% • Decoding Images & Elements...", sizeof(app->status));
    return;
    if (0) {
        char *html = (char *)g_api->malloc_fn(rlen + 1);
        if (html) { g_api->free_fn(html); }
        g_api->free_fn(raw);
    }

    char num[16]; i_toa(st, num, sizeof(num));
    s_copy(app->status, "HTTP ", sizeof(app->status));
    s_cat(app->status, num, sizeof(app->status));
    s_cat(app->status, " • ", sizeof(app->status));
    i_toa((int64_t)(rlen / 1024), num, sizeof(num));
    s_cat(app->status, num, sizeof(app->status));
    s_cat(app->status, " KB • ", sizeof(app->status));
    if (app->lh_active) {
        s_cat(app->status, "HTML5+CSS3 (LiteHTML)", sizeof(app->status));
        if (app->js_enabled) {
            s_cat(app->status, " | JS: ", sizeof(app->status));
            i_toa(app->js_exec_cnt, num, sizeof(num));
            s_cat(app->status, num, sizeof(num));
            s_cat(app->status, " scripts", sizeof(app->status));
        }
        return;
    }
    i_toa(app->dom_cnt, num, sizeof(num));
    s_cat(app->status, num, sizeof(app->status));
    s_cat(app->status, app->js_enabled ? " DOM • JS: " : " DOM", sizeof(app->status));
    if (app->js_enabled) {
        i_toa(app->js_exec_cnt, num, sizeof(num));
        s_cat(app->status, num, sizeof(app->status));
        s_cat(app->status, " scripts", sizeof(app->status));
    }
    if (!app->lh_active) layout_dom(app, 928);
    if (g_api && g_api->log_fn) g_api->log_fn("[CHROME] nav ok %s lh=%d st=%d\n", app->url, app->lh_active ? 1 : 0, st);
}

/* ---------- YouTube Full-Video Chunked Playback Ticker ---------- */
static void yt_tick_playback(ChromeApp *app) {
    if (!app->player.active || !app->player.playing) return;
    uint64_t now = g_api->timer_ms_fn();
    if (app->player.last_tick_ms == 0) app->player.last_tick_ms = now;
    if (app->player.frame_tick_ms == 0) app->player.frame_tick_ms = now;

    int fps = (app->player.fps > 0) ? app->player.fps : 20;
    uint64_t fstep = 1000ULL / (uint64_t)fps;
    if (fstep < 30ULL) fstep = 30ULL;

    if (now - app->player.frame_tick_ms >= fstep) {
        app->player.frame_tick_ms = now;
        if (app->player.frame_cnt > 1) {
            if (app->player.cur_frame + 1 < app->player.frame_cnt) {
                app->player.cur_frame++;
                if (app->player.relay_mode) {
                    app->player.play_sec = (app->player.batch_start + app->player.cur_frame) / fps;
                }
            } else if (app->player.relay_mode && app->player.total_vframes > app->player.frame_cnt) {
                /* Seamlessly stream the NEXT chunk + matched audio slice across the entire video! */
                int next_start = app->player.batch_start + app->player.frame_cnt;
                if (next_start >= app->player.total_vframes) {
                    next_start = 0;
                    app->player.play_sec = 0;
                }
                if (yt_load_relay_pack(app, next_start, YT_BATCH_FRAMES)) {
                    int nf = app->player.fps > 0 ? app->player.fps : 20;
                    int sec = next_start / nf;
                    int cs = (app->player.frame_cnt / nf) + 1;
                    app->player.play_sec = sec;
                    yt_load_pcm_at(app, sec, cs);
                    yt_play_cached_pcm(app);
                    return;
                }
                app->player.cur_frame = 0;
            } else {
                app->player.cur_frame = 0;
            }
        }
    }

    if (!app->player.relay_mode && (now - app->player.last_tick_ms >= 950ULL)) {
        app->player.last_tick_ms = now;
        app->player.play_sec++;
        if (app->player.play_sec >= app->player.dur_sec) app->player.play_sec = 0;
    }

    /* Hardware AC'97 audio re-trigger only when standalone PCM buffer finishes */
    uint64_t alen = (uint64_t)(app->player.pcm_secs > 1 ? app->player.pcm_secs : 8) * 980ULL;
    if (!app->player.relay_mode && !app->player.muted && (now - app->player.audio_tick_ms >= alen)) {
        yt_play_cached_pcm(app);
    }
}

/* ---------- Chrome Rendering ---------- */
static void fmt_mmss(int sec, char *out, size_t max) {
    char m[12], s[12];
    i_toa(sec / 60, m, sizeof(m));
    int rs = sec % 60;
    if (rs < 10) { s_copy(s, "0", sizeof(s)); i_toa(rs, s + 1, sizeof(s) - 1); }
    else i_toa(rs, s, sizeof(s));
    s_copy(out, m, max); s_cat(out, ":", max); s_cat(out, s, max);
}

static int chrome_first_input_idx(const ChromeApp *app) {
    for (int i = 0; i < app->dom_cnt; i++) {
        if (app->dom[i].kind == DOM_INPUT) return i;
    }
    return -1;
}

static void chrome_render(void *win, int bx, int by, int bw, int bh) {
    (void)win;
    ChromeApp *app = g_app;
    if (!app) return;
    uint64_t poll_t = g_api->timer_ms_fn();
    if (poll_t - app->nav_poll_ms >= 150ULL) {
        app->nav_poll_ms = poll_t;
        char ext_u[320] = {0};
        if (g_api->app_ctl_fn && g_api->app_ctl_fn("poll_chrome_nav", "", ext_u, sizeof(ext_u)) == 1 && ext_u[0]) {
            chrome_navigate(app, ext_u, true);
        }
    }
    if (app->nav_phase == 1 && app->pending_nav[0]) {
        if (app->defer_cnt++ >= 1) {
            char u[320];
            s_copy(u, app->pending_nav, sizeof(u));
            app->pending_nav[0] = '\0';
            app->defer_cnt = 0;
            chrome_navigate_now(app, u);
        }
    } else if (app->nav_phase == 2) {
        if (app->defer_cnt++ >= 1) {
            chrome_finish_loaded_doc(app);
        }
    }
    yt_tick_playback(app);

    bool dk = g_api->is_dark_fn();
    uint32_t fg    = dk ? C_TXT_DK : C_TXT_LT;
    uint32_t sub   = dk ? C_MUTED_DK : C_MUTED_LT;
    uint32_t page  = dk ? 0xFF0F172AU : 0xFFFFFFFFU;
    uint32_t bar   = dk ? 0xFF1E293BU : 0xFFF1F5F9U;
    uint32_t card  = dk ? 0xFF1E2433U : 0xFFF8FAFCU;
    uint32_t bdr   = dk ? C_BORDER_DK : C_BORDER_LT;
    int mx = 0, my = 0, mb = 0;
    g_api->get_mouse_fn(&mx, &my, &mb);

    /* Top Chrome Tab + Address Bar + Bookmark Bar */
    g_api->fill_rect_fn(bx, by, bw, 108, bar);
    g_api->fill_rect_fn(bx, by + 107, bw, 1, bdr);
    chrome_tab_sync_cur(app);
    int tx = bx + 10;
    int tw = (app->tab_cnt > 2) ? 140 : 190;
    for (int t = 0; t < app->tab_cnt; t++) {
        bool act = (t == app->active_tab);
        g_api->fill_rrect_fn(tx, by + 6, tw, 26, 8, act ? (dk ? 0xFF0F172AU : 0xFFFFFFFFU) : (dk ? 0xFF1E293BU : 0xFFE2E8F0U));
        if (act) g_api->fill_rect_fn(tx + 8, by + 6, tw - 16, 2, 0xFF0EA5E9U);
        g_api->clip_push_fn(tx + 8, by + 9, tw - 28, 20);
        g_api->draw_text_fn(F12_REG, tx + 8, by + 12, fg, app->tabs[t].title[0] ? app->tabs[t].title : "Tab");
        g_api->clip_pop_fn();
        if (app->tab_cnt > 1) g_api->draw_text_fn(F12_REG, tx + tw - 16, by + 12, sub, "x");
        tx += tw + 4;
    }
    if (app->tab_cnt < 4) {
        g_api->draw_button_fn(tx, by + 6, 26, 26, "+", false, mx, my);
        tx += 32;
    }
    g_api->clip_push_fn(tx + 6, by + 10, (bx + bw) - (tx + 14), 20);
    g_api->draw_text_fn(F12_REG, tx + 6, by + 12, app->http_status == 200 ? 0xFF16A34AU : sub, app->status);
    g_api->clip_pop_fn();

    g_api->draw_button_fn(bx + 12, by + 38, 28, 30, "<", false, mx, my);
    g_api->draw_button_fn(bx + 42, by + 38, 28, 30, ">", false, mx, my);
    g_api->draw_button_fn(bx + 72, by + 38, 28, 30, "R", false, mx, my);
    g_api->fill_rrect_fn(bx + 106, by + 38, bw - 214, 30, 15, app->url_focus ? 0xFF0EA5E9U : bdr);
    g_api->fill_rrect_fn(bx + 107, by + 39, bw - 216, 28, 14, app->url_focus ? (dk ? 0xFF132238U : 0xFFF0F9FFU) : (dk ? 0xFF0F172AU : 0xFFFFFFFFU));
    g_api->fill_rrect_fn(bx + 114, by + 44, 34, 18, 9, s_starts_ci(app->url, "https://") ? 0xFF16A34AU : 0xFF0284C7U);
    g_api->draw_text_fn(F12_REG, bx + 119, by + 46, 0xFFFFFFFFU, s_starts_ci(app->url, "https://") ? "TLS" : "OS");
    g_api->clip_push_fn(bx + 154, by + 43, bw - 270, 20);
    char udisp[330];
    s_copy(udisp, app->url, sizeof(udisp));
    if (app->url_focus && ((g_api->timer_ms_fn() / 450ULL) & 1ULL)) s_cat(udisp, "|", sizeof(udisp));
    g_api->draw_text_fn(F12_REG, bx + 154, by + 46, fg, udisp);
    g_api->clip_pop_fn();
    g_api->draw_button_fn(bx + bw - 108, by + 38, 60, 30, "Go", true, mx, my);
    g_api->draw_button_fn(bx + bw - 44,  by + 38, 36, 30, "...", app->menu_open || app->devtools_open, mx, my);

    /* Browser Controls + Search Engine Selector (No pre-filled bookmarks) */
    char se_lbl[32];
    s_copy(se_lbl, "Search: ", sizeof(se_lbl));
    s_cat(se_lbl, SE_NAMES[app->search_engine % 4], sizeof(se_lbl));
    g_api->draw_button_fn(bx + 10,  by + 74, 134, 26, se_lbl, false, mx, my);
    g_api->draw_button_fn(bx + 148, by + 74, 60,  26, "Home", false, mx, my);
    g_api->draw_button_fn(bx + 212, by + 74, 86,  26, "Bookmarks", false, mx, my);
    g_api->draw_button_fn(bx + 302, by + 74, 88,  26, app->use_live_web ? "Web: Live" : "Web: HTML5", app->use_live_web, mx, my);
    g_api->draw_button_fn(bx + 394, by + 74, 62,  26, app->js_enabled ? "JS: ON" : "JS: OFF", app->js_enabled, mx, my);
    g_api->draw_button_fn(bx + 460, by + 74, 86,  26, app->show_dom_mode ? "View: DOM" : "View: Live", app->show_dom_mode, mx, my);
    g_api->draw_button_fn(bx + bw - 122, by + 74, 54, 26, "^ Pg",  false, mx, my);
    g_api->draw_button_fn(bx + bw - 64,  by + 74, 54, 26, "v Pg",  false, mx, my);

    /* Animated Loading Progress Bar */
    uint64_t now_ms = g_api->timer_ms_fn();
    if (app->loading || (app->load_bar_until > 0 && now_ms < app->load_bar_until)) {
        int pct = app->loading ? app->load_pct : 100;
        if (pct < 8) pct = 8;
        if (pct > 100) pct = 100;
        int fill_w = (bw * pct) / 100;
        g_api->fill_rect_fn(bx, by + 104, bw, 4, dk ? 0xFF334155U : 0xFFCBD5E1U);
        g_api->fill_rect_fn(bx, by + 104, fill_w, 4, pct >= 100 ? 0xFF22C55EU : 0xFF0EA5E9U);
    }

    /* Document Viewport */
    int vx = bx + 8, vy = by + 112, vw = bw - 16, vh = bh - 120;
    g_api->fill_rect_fn(vx, vy, vw, vh, page);
    g_api->clip_push_fn(vx, vy, vw, vh);

    /* Path A: Live Chromium CDP Viewport Tiles (Exact Pixel/CSS X/Y Placement) */
    if (app->web.active && app->web.tile_cnt > 0) {
        int wx = vx + (vw - app->web.page_w) / 2;
        if (wx < vx) wx = vx;
        for (int t = 0; t < app->web.tile_cnt; t++) {
            const WebTile *wt = &app->web.tiles[t];
            int dy = vy + wt->y - app->scroll;
            if (dy + wt->img_h < vy || dy > vy + vh) continue;
            if (wt->argb) g_api->draw_argb_fn(wx, dy, wt->img_w, wt->img_h, wt->argb);
        }
        if (app->web.active_is_input) {
            int iby = vy + vh - 36;
            g_api->fill_rrect_fn(vx + 20, iby, vw - 40, 30, 8, 0xE60F172AU);
            char tip[160];
            s_copy(tip, "Input focused (press Enter to submit): ", sizeof(tip));
            s_cat(tip, app->web.active_val, sizeof(tip));
            if ((g_api->timer_ms_fn() / 450ULL) & 1ULL) s_cat(tip, "|", sizeof(tip));
            g_api->draw_text_fn(F12_REG, vx + 32, iby + 8, 0xFF4ADE80U, tip);
        }
        g_api->clip_pop_fn();
    } else if (app->lh_active && !app->show_dom_mode) {
        int fi = chrome_first_input_idx(app);
        int bar_h = (fi >= 0) ? 42 : 0;
        if (bar_h > 0) {
            const DomNode *in1 = &app->dom[fi];
            g_api->fill_rect_fn(vx, vy, vw, 42, dk ? 0xFF172033U : 0xFFF1F5F9U);
            g_api->fill_rect_fn(vx, vy + 41, vw, 1, bdr);
            g_api->draw_text_fn(F12_REG, vx + 10, vy + 14, sub, "Textbox:");
            g_api->fill_rrect_fn(vx + 72, vy + 6, 380, 30, 6, in1->focused ? C_ACCENT : bdr);
            g_api->fill_rrect_fn(vx + 73, vy + 7, 378, 28, 5, page);
            char idisp[160];
            if (in1->val[0]) {
                s_copy(idisp, in1->val, sizeof(idisp));
                if (in1->focused && ((now_ms / 450ULL) & 1ULL)) s_cat(idisp, "|", sizeof(idisp));
                g_api->draw_text_fn(F12_REG, vx + 82, vy + 14, fg, idisp);
            } else {
                g_api->draw_text_fn(F12_REG, vx + 82, vy + 14, sub, in1->focused ? "|" : (in1->extra[0] ? in1->extra : "Click to type..."));
            }
            g_api->draw_button_fn(vx + 460, vy + 6, 118, 30, "Submit Query", true, mx, my);
            g_api->draw_button_fn(vx + vw - 148, vy + 6, 138, 30, "Elements & Images", false, mx, my);
        }
        g_lh_vx = vx; g_lh_vy = vy + bar_h; g_lh_vw = vw; g_lh_vh = vh - bar_h;
        g_lh_clip_active = false;
        browser_render(0, app->scroll);
        if (g_lh_clip_active) {
            g_api->clip_pop_fn();
            g_lh_clip_active = false;
        }
        g_api->clip_pop_fn();
    } else {
    for (int i = 0; i < app->dom_cnt; i++) {
        const DomNode *dn = &app->dom[i];
        int dy = vy + dn->y - app->scroll;
        if (dy + dn->h < vy - 10) continue;
        if (dy > vy + vh + 10) break;

        if (dn->kind == DOM_YT_HERO) {
            g_api->fill_rrect_fn(vx + 12, dy, vw - 24, 44, 8, dk ? 0xFF18181BU : 0xFFFEF2F2U);
            g_api->fill_rrect_fn(vx + 22, dy + 10, 34, 24, 6, 0xFFDC2626U);
            g_api->draw_text_fn(F12_REG, vx + 33, dy + 15, 0xFFFFFFFFU, ">");
            g_api->draw_text_fn(F22_BLD, vx + 66, dy + 9, fg, dn->text);
            g_api->draw_text_fn(F12_REG, vx + 340, dy + 15, sub, "HD Streaming • BearSSL TLS + NanoJPEG + AC'97 Audio");
        } else if (dn->kind == DOM_YT_SEARCH_BAR) {
            g_api->fill_rrect_fn(vx + 12, dy, vw - 150, 34, 8, card);
            g_api->fill_rrect_fn(vx + 14, dy + 2, vw - 154, 30, 6, app->page_search_focus ? (dk ? 0xFF132238U : 0xFFF0F9FFU) : page);
            char sb[140];
            if (app->page_search_len > 0) {
                s_copy(sb, app->page_search, sizeof(sb));
                if (app->page_search_focus && ((g_api->timer_ms_fn() / 450ULL) & 1ULL)) s_cat(sb, "|", sizeof(sb));
                g_api->draw_text_fn(F14_REG, vx + 22, dy + 9, fg, sb);
            } else {
                g_api->draw_text_fn(F14_REG, vx + 22, dy + 9, sub,
                                    app->page_search_focus ? "|" : "Search YouTube videos or paste URL + click Search...");
            }
            g_api->draw_button_fn(vx + vw - 130, dy, 118, 34, "Search YT", true, mx, my);
        } else if (dn->kind == DOM_YT_PLAYER) {
            YtPlayer *pl = &app->player;
            int px = vx + 16, pw = vw - 32;
            int vid_w = pl->hq_mode ? 720 : 640;
            int vid_h = pl->hq_mode ? 405 : 360;
            int box_h = vid_h + 20;
            g_api->fill_rrect_fn(px, dy, pw, box_h, 10, 0xFF090D16U);
            int fx = px + (pw - vid_w) / 2;
            int fy = dy + 10;

            if (pl->frame_cnt > 0 && pl->frames[pl->cur_frame]) {
                int sw = pl->fw[pl->cur_frame], sh = pl->fh[pl->cur_frame];
                if (sw == vid_w && sh == vid_h) {
                    g_api->draw_argb_fn(fx, fy, vid_w, vid_h, pl->frames[pl->cur_frame]);
                } else {
                    if (pl->cached_frame != pl->cur_frame || !pl->scaled_cache ||
                        pl->cached_w != vid_w || pl->cached_h != vid_h) {
                        if (pl->scaled_cache) g_api->free_fn(pl->scaled_cache);
                        pl->scaled_cache = g_api->scale_argb_fn ?
                            g_api->scale_argb_fn(pl->frames[pl->cur_frame], sw, sh, vid_w, vid_h) : NULL;
                        pl->cached_frame = pl->cur_frame;
                        pl->cached_w = vid_w;
                        pl->cached_h = vid_h;
                    }
                    if (pl->scaled_cache) g_api->draw_argb_fn(fx, fy, vid_w, vid_h, pl->scaled_cache);
                    else g_api->draw_argb_fn(fx, fy, sw, sh, pl->frames[pl->cur_frame]);
                }
            } else {
                g_api->fill_rect_fn(fx, fy, vid_w, vid_h, 0xFF1E293BU);
                g_api->draw_text_fn(F14_BLD, fx + vid_w / 2 - 80, fy + vid_h / 2 - 10, 0xFFFFFFFFU, "Buffering HD Video...");
            }

            char hud[80], nbuf[16];
            i_toa(pl->fps > 0 ? pl->fps : 20, nbuf, sizeof(nbuf));
            s_copy(hud, pl->playing ? nbuf : "PAUSED", sizeof(hud));
            if (pl->playing) s_cat(hud, " FPS", sizeof(hud));
            s_cat(hud, " • ", sizeof(hud));
            s_cat(hud, pl->hq_mode ? "720x405 HD" : "640x360", sizeof(hud));
            s_cat(hud, " • Frame ", sizeof(hud));
            i_toa(pl->batch_start + pl->cur_frame + 1, nbuf, sizeof(nbuf));
            s_cat(hud, nbuf, sizeof(hud));
            s_cat(hud, "/", sizeof(hud));
            i_toa(pl->total_vframes > 0 ? pl->total_vframes : pl->frame_cnt, nbuf, sizeof(nbuf));
            s_cat(hud, nbuf, sizeof(hud));
            g_api->fill_rrect_fn(fx + 10, fy + 10, 300, 22, 6, 0xB8000000U);
            g_api->draw_text_fn(F12_REG, fx + 18, fy + 14, pl->playing ? 0xFF4ADE80U : 0xFFFBBF24U, hud);
            if (!pl->playing) {
                g_api->fill_rrect_fn(fx + vid_w / 2 - 32, fy + vid_h / 2 - 22, 64, 44, 12, 0xCCDC2626U);
                g_api->draw_text_fn(F22_BLD, fx + vid_w / 2 - 8, fy + vid_h / 2 - 12, 0xFFFFFFFFU, ">");
            }

            int cy = dy + box_h + 6;
            g_api->fill_rrect_fn(px, cy, pw, 64, 8, card);
            int bar_x = px + 14, bar_w = pw - 28;
            g_api->fill_rrect_fn(bar_x, cy + 8, bar_w, 8, 4, bdr);
            int fill_w = 0;
            if (pl->total_vframes > 0 && pl->frame_cnt > 0) {
                fill_w = (bar_w * (pl->batch_start + pl->cur_frame + 1)) / pl->total_vframes;
            } else if (pl->dur_sec > 0) {
                fill_w = (bar_w * pl->play_sec) / pl->dur_sec;
            }
            if (fill_w < 6) fill_w = 6;
            if (fill_w > bar_w) fill_w = bar_w;
            g_api->fill_rrect_fn(bar_x, cy + 8, fill_w, 8, 4, 0xFFDC2626U);

            char t1[16], t2[16], tline[40];
            fmt_mmss(pl->play_sec, t1, sizeof(t1));
            fmt_mmss(pl->dur_sec, t2, sizeof(t2));
            s_copy(tline, t1, sizeof(tline)); s_cat(tline, " / ", sizeof(tline)); s_cat(tline, t2, sizeof(tline));

            g_api->draw_button_fn(px + 14,  cy + 24, 84,  30, pl->playing ? "Pause" : "Play", true, mx, my);
            g_api->draw_button_fn(px + 104, cy + 24, 84,  30, pl->muted ? "Unmute" : "Mute", false, mx, my);
            g_api->draw_button_fn(px + 194, cy + 24, 108, 30, pl->hq_mode ? "Res: 480p+" : "Res: 360p", false, mx, my);
            g_api->draw_text_fn(F14_BLD, px + 314, cy + 31, fg, tline);
            g_api->clip_push_fn(px + 414, cy + 24, pw - 428, 34);
            g_api->draw_text_fn(F14_BLD, px + 414, cy + 24, fg, pl->title);
            g_api->draw_text_fn(F12_REG, px + 414, cy + 41, sub, pl->channel);
            g_api->clip_pop_fn();
        } else if (dn->kind == DOM_YT_CARD) {
            int cx = vx + dn->x, cw = dn->w;
            g_api->fill_rrect_fn(cx, dy, cw, dn->h, 10, card);
            int tx = cx + 10, ty = dy + 10;
            if (dn->argb) g_api->draw_argb_fn(tx, ty, dn->img_w, dn->img_h, dn->argb);
            else {
                g_api->fill_rrect_fn(tx, ty, 240, 124, 6, 0xFF334155U);
                g_api->draw_text_fn(F12_REG, tx + 68, ty + 54, 0xFFFFFFFFU, "[YouTube Video]");
            }
            int text_y = ty + (dn->argb ? dn->img_h : 124) + 8;
            g_api->clip_push_fn(cx + 10, text_y, cw - 20, 46);
            g_api->draw_text_fn(F14_BLD, cx + 10, text_y, fg, dn->text);
            g_api->draw_text_fn(F12_REG, cx + 10, text_y + 20, sub, dn->extra);
            g_api->clip_pop_fn();
        } else {
            /* Generic DOM Elements rendered at genuine computed (vx + dn->x, dy, dn->w, dn->h)! */
            int dx = vx + dn->x;
            uint32_t node_fg = dn->fg ? dn->fg : fg;
            if (dn->bg) g_api->fill_rrect_fn(dx - 6, dy - 2, dn->w + 12, dn->h + 4, 6, dn->bg);

            if (dn->kind == DOM_H1) {
                g_api->clip_push_fn(dx, dy, dn->w + 12, 34);
                if (!cg_draw_text_ttf(vx, vy, vw, vh, dx, dy + 2, dn->text, node_fg, 22, 700, 0))
                    g_api->draw_text_fn(F22_BLD, dx, dy + 4, node_fg, dn->text);
                g_api->clip_pop_fn();
            } else if (dn->kind == DOM_H2) {
                g_api->clip_push_fn(dx, dy, dn->w + 12, 26);
                if (!cg_draw_text_ttf(vx, vy, vw, vh, dx, dy + 2, dn->text, node_fg, 16, 700, 0))
                    g_api->draw_text_fn(F14_BLD, dx, dy + 4, node_fg, dn->text);
                g_api->clip_pop_fn();
            } else if (dn->kind == DOM_LINK) {
                g_api->clip_push_fn(dx, dy, dn->w + 8, 24);
                if (!cg_draw_text_ttf(vx, vy, vw, vh, dx, dy + 2, dn->text, C_ACCENT_LT, 15, 400, 0))
                    g_api->draw_text_fn(F14_REG, dx, dy + 2, C_ACCENT_LT, dn->text);
                g_api->clip_pop_fn();
            } else if (dn->kind == DOM_INPUT) {
                g_api->fill_rrect_fn(dx, dy, dn->w, 30, 6, dn->focused ? C_ACCENT : bdr);
                g_api->fill_rrect_fn(dx + 1, dy + 1, dn->w - 2, 28, 5, page);
                char disp[140];
                if (dn->val[0]) {
                    s_copy(disp, dn->val, sizeof(disp));
                    if (dn->focused && ((g_api->timer_ms_fn() / 450ULL) & 1ULL)) s_cat(disp, "|", sizeof(disp));
                    g_api->draw_text_fn(F12_REG, dx + 10, dy + 8, fg, disp);
                } else {
                    g_api->draw_text_fn(F12_REG, dx + 10, dy + 8, sub, dn->focused ? "|" : dn->extra);
                }
            } else if (dn->kind == DOM_BUTTON) {
                g_api->draw_button_fn(dx, dy, dn->w, 30, dn->text, false, mx, my);
            } else if (dn->kind == DOM_IMG) {
                if (dn->argb) {
                    g_api->draw_argb_fn(dx, dy + 2, dn->img_w, dn->img_h, dn->argb);
                    g_api->draw_text_fn(F12_REG, dx, dy + dn->img_h + 6, sub, dn->text);
                } else {
                    g_api->fill_rrect_fn(dx, dy + 2, dn->w, 28, 6, card);
                    g_api->draw_text_fn(F12_REG, dx + 8, dy + 8, sub, dn->text);
                }
            } else if (dn->kind == DOM_HR) {
                g_api->fill_rect_fn(dx, dy + 5, dn->w, 1, bdr);
            } else {
                const char *s = dn->text;
                int ly = dy + 2;
                int cpl = (dn->w - 8) / 8;
                if (cpl < 30) cpl = 30;
                if (cpl > 96) cpl = 96;
                while (*s && ly < dy + dn->h) {
                    char line[104]; int k = 0;
                    while (s[k] && k < cpl) { line[k] = s[k]; k++; }
                    if (s[k]) {
                        int b = k;
                        while (b > 16 && line[b - 1] != ' ') b--;
                        if (b > 16) k = b;
                    }
                    line[k] = '\0';
                    if (!cg_draw_text_ttf(vx, vy, vw, vh, dx, ly, line, node_fg, 14, 400, 0))
                        g_api->draw_text_fn(F14_REG, dx, ly, node_fg, line);
                    s += k;
                    while (*s == ' ') s++;
                    ly += 18;
                }
            }
        }
    }
    g_api->clip_pop_fn();
    }

    /* Thin vertical scrollbar thumb when content exceeds viewport */
    if (app->doc_height > vh && vh > 32) {
        int th = (vh * vh) / app->doc_height;
        if (th < 24) th = 24;
        if (th > vh) th = vh;
        int maxs = app->doc_height - vh;
        int ty = vy + (maxs > 0 ? (app->scroll * (vh - th)) / maxs : 0);
        g_api->fill_rrect_fn(vx + vw - 7, ty, 5, th, 2, dk ? 0x9064748BU : 0x9094A3B8U);
    }

    if (app->devtools_open) {
        int dw = 360, dh = 266, dx = bx + bw - dw - 12, dy = by + 114;
        g_api->fill_rrect_fn(dx, dy, dw, dh, 10, dk ? 0xFF1E293BU : 0xFFFFFFFFU);
        g_api->draw_text_fn(F14_BLD, dx + 14, dy + 12, fg, "DevTools - Network Conditions");
        g_api->draw_button_fn(dx + dw - 36, dy + 8, 26, 24, "X", false, mx, my);
        g_api->draw_button_fn(dx + 14, dy + 46, dw - 28, 30,
                              app->disable_cache ? "Disable cache: ON" : "Disable cache: OFF", app->disable_cache, mx, my);
        static const char * const TH_LBL[3] = {
            "Network throttling: No throttling",
            "Network throttling: Fast 3G",
            "Network throttling: Slow 3G"
        };
        g_api->draw_button_fn(dx + 14, dy + 84, dw - 28, 30, TH_LBL[app->throttle_mode % 3], false, mx, my);
        g_api->draw_button_fn(dx + 14, dy + 122, dw - 28, 30,
                              app->ua_custom ? "User agent: Custom (SHIELD Android TV)" : "User agent: Use browser default",
                              app->ua_custom, mx, my);
        g_api->fill_rrect_fn(dx + 14, dy + 160, dw - 28, 46, 6, dk ? 0xFF0F172AU : 0xFFF1F5F9U);
        g_api->draw_text_fn(F12_REG, dx + 20, dy + 168, sub,
                            app->ua_custom ? app->custom_ua : "Mozilla/5.0 (Windows NT 10.0; Win64; x64) Chrome/131.0");
        g_api->draw_button_fn(dx + 14, dy + 218, dw - 28, 34, "Apply & Reload Page", true, mx, my);
    }
    if (app->console_open) {
        int cw = 480, ch = 220, cx = bx + 14, cy = by + bh - ch - 12;
        g_api->fill_rrect_fn(cx, cy, cw, ch, 10, 0xF00F172AU);
        g_api->draw_text_fn(F14_BLD, cx + 12, cy + 10, 0xFF38BDF8U, "DevTools Console (QuickJS ES2023)");
        g_api->draw_button_fn(cx + cw - 34, cy + 6, 26, 24, "X", false, mx, my);
        g_api->fill_rrect_fn(cx + 12, cy + 38, cw - 24, 128, 6, 0xFF020617U);
        g_api->clip_push_fn(cx + 18, cy + 44, cw - 36, 116);
        g_api->draw_text_fn(F12_REG, cx + 18, cy + 46, 0xFF94A3B8U, app->js_log[0] ? app->js_log : "(no console output yet)");
        g_api->clip_pop_fn();
        g_api->fill_rrect_fn(cx + 12, cy + 174, cw - 86, 32, 6, app->console_focus ? 0xFF1E3A5FU : 0xFF1E293BU);
        char cdisp[170]; s_copy(cdisp, "> ", sizeof(cdisp)); s_cat(cdisp, app->console_cmd, sizeof(cdisp));
        if (app->console_focus && ((g_api->timer_ms_fn() / 450ULL) & 1ULL)) s_cat(cdisp, "|", sizeof(cdisp));
        g_api->draw_text_fn(F12_REG, cx + 18, cy + 183, 0xFFF8FAFCU, cdisp);
        g_api->draw_button_fn(cx + cw - 68, cy + 174, 56, 32, "Run", true, mx, my);
    }
    if (app->find_open) {
        int fw = 270, fh = 38, fx = bx + bw - fw - 18, fy = by + 114;
        g_api->fill_rrect_fn(fx, fy, fw, fh, 8, dk ? 0xF01E293BU : 0xF0FFFFFFU);
        g_api->fill_rrect_fn(fx + 8, fy + 5, 176, 28, 6, dk ? 0xFF0F172AU : 0xFFF1F5F9U);
        char fdisp[70]; s_copy(fdisp, app->find_q[0] ? app->find_q : "Find...", sizeof(fdisp));
        if (app->find_focus && ((g_api->timer_ms_fn() / 450ULL) & 1ULL)) s_cat(fdisp, "|", sizeof(fdisp));
        g_api->draw_text_fn(F12_REG, fx + 14, fy + 12, fg, fdisp);
        g_api->draw_button_fn(fx + 190, fy + 5, 42, 28, "Find", true, mx, my);
        g_api->draw_button_fn(fx + 236, fy + 5, 26, 28, "X", false, mx, my);
    }
    if (app->menu_open) {
        int mx0 = bx + bw - 220, my0 = by + 70;
        g_api->fill_rrect_fn(mx0, my0, 210, 312, 8, dk ? 0xFF1E293BU : 0xFFFFFFFFU);
        g_api->draw_button_fn(mx0 + 6, my0 + 6,   198, 28, "Developer Tools (Network)", false, mx, my);
        g_api->draw_button_fn(mx0 + 6, my0 + 40,  198, 28, "DevTools Console (JS)", false, mx, my);
        g_api->draw_button_fn(mx0 + 6, my0 + 74,  198, 28, "Bookmark Page (Ctrl+D)", false, mx, my);
        g_api->draw_button_fn(mx0 + 6, my0 + 108, 198, 28, "View Bookmarks", false, mx, my);
        g_api->draw_button_fn(mx0 + 6, my0 + 142, 198, 28, "History (Ctrl+H)", false, mx, my);
        g_api->draw_button_fn(mx0 + 6, my0 + 176, 198, 28, "Find in Page (Ctrl+F)", false, mx, my);
        g_api->draw_button_fn(mx0 + 6, my0 + 210, 198, 28, "View Source (Ctrl+U)", false, mx, my);
        g_api->draw_button_fn(mx0 + 6, my0 + 244, 198, 28, "Settings", false, mx, my);
        g_api->draw_button_fn(mx0 + 6, my0 + 278, 198, 28, "Load youtube.com/tv (TV UA)", true, mx, my);
    }
}

static void submit_native_form(ChromeApp *app, int btn_idx) {
    const char *act = (btn_idx >= 0) ? app->dom[btn_idx].action : app->url;
    char target[320];
    s_copy(target, act[0] ? act : app->url, sizeof(target));
    bool first = (s_find(target, "?") == NULL);
    for (int i = 0; i < app->dom_cnt; i++) {
        if (app->dom[i].kind == DOM_INPUT && app->dom[i].val[0]) {
            char ev[160];
            url_encode(app->dom[i].val, ev, sizeof(ev));
            s_cat(target, first ? "?" : "&", sizeof(target));
            first = false;
            s_cat(target, app->dom[i].text[0] ? app->dom[i].text : "q", sizeof(target));
            s_cat(target, "=", sizeof(target));
            s_cat(target, ev, sizeof(target));
        }
    }
    chrome_navigate(app, target, true);
}

static void run_yt_search(ChromeApp *app) {
    if (app->page_search_len <= 0) return;
    if (s_starts_ci(app->page_search, "http://") || s_starts_ci(app->page_search, "https://")) {
        chrome_navigate(app, app->page_search, true);
        return;
    }
    char q[256];
    url_encode(app->page_search, q, sizeof(q));
    char target[320];
    s_copy(target, "https://www.youtube.com/results?search_query=", sizeof(target));
    s_cat(target, q, sizeof(target));
    chrome_navigate(app, target, true);
}

static void chrome_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win;
    ChromeApp *app = g_app;
    if (!app) return;

    if (ev->type == EV_MOUSE_WHEEL) {
        app->scroll -= ev->wheel * 48;
        if (app->scroll < 0) app->scroll = 0;
        int maxs = app->doc_height - (bh - 140);
        if (maxs < 0) maxs = 0;
        if (app->scroll > maxs) app->scroll = maxs;
        return;
    }

    if (ev->type == EV_KEY_DOWN) {
        if (ev->ctrl && (ev->ch == 't' || ev->ch == 'T')) { chrome_tab_new(app, "chrome://newtab"); return; }
        if (ev->ctrl && (ev->ch == 'w' || ev->ch == 'W')) { chrome_tab_close(app, app->active_tab); return; }
        if (ev->ctrl && (ev->ch == 'd' || ev->ch == 'D')) { chrome_bookmark_save(app); return; }
        if (ev->ctrl && (ev->ch == 'h' || ev->ch == 'H')) { chrome_navigate(app, "chrome://history", true); return; }
        if (ev->ctrl && (ev->ch == 'f' || ev->ch == 'F')) { app->find_open = !app->find_open; app->find_focus = app->find_open; return; }
        if (ev->ctrl && (ev->ch == 'u' || ev->ch == 'U')) { chrome_navigate(app, "chrome://source", true); return; }
        if (ev->scancode == 0x3F) { chrome_navigate(app, app->url, false); return; } /* F5 */
        if (ev->scancode == 0x58) { app->devtools_open = !app->devtools_open; return; } /* F12 */
        if (app->find_focus && app->find_open) {
            int len = (int)s_len(app->find_q);
            if (ev->ch == '\n') chrome_find_next(app);
            else if (ev->ch == '\b') { if (len > 0) app->find_q[len - 1] = '\0'; }
            else if (ev->ch >= 32 && ev->ch < 127 && len + 1 < (int)sizeof(app->find_q)) {
                app->find_q[len++] = ev->ch; app->find_q[len] = '\0';
            }
            return;
        }
        if (ev->ctrl && (ev->ch == 'l' || ev->ch == 'L')) {
            app->url_focus = true;
            app->console_focus = false;
            app->url[0] = '\0';
            app->url_len = 0;
            return;
        }
        if (app->console_focus && app->console_open) {
            int len = (int)s_len(app->console_cmd);
            if (ev->ch == '\n') {
                if (len > 0) {
                    chrome_js_eval(app, app->console_cmd, (size_t)len);
                    app->console_cmd[0] = '\0';
                }
            } else if (ev->ch == '\b') { if (len > 0) app->console_cmd[len - 1] = '\0'; }
            else if (ev->ch >= 32 && ev->ch < 127 && len + 1 < (int)sizeof(app->console_cmd)) {
                app->console_cmd[len++] = ev->ch; app->console_cmd[len] = '\0';
            }
            return;
        }
        if (app->url_focus) {
            if (ev->ctrl && (ev->ch == 'a' || ev->ch == 'A' || ev->scancode == 0x1E)) {
                app->url[0] = '\0'; app->url_len = 0;
            } else if (ev->ch == '\n') chrome_navigate(app, app->url, true);
            else if (ev->ch == '\b') { if (app->url_len > 0) app->url[--app->url_len] = '\0'; }
            else if (ev->ch >= 32 && ev->ch < 127 && app->url_len + 1 < (int)sizeof(app->url)) {
                app->url[app->url_len++] = ev->ch; app->url[app->url_len] = '\0';
            }
            return;
        }
        if (app->page_search_focus) {
            if (ev->ctrl && (ev->ch == 'a' || ev->ch == 'A' || ev->scancode == 0x1E)) {
                app->page_search[0] = '\0'; app->page_search_len = 0;
            } else if (ev->ch == '\n') run_yt_search(app);
            else if (ev->ch == '\b') { if (app->page_search_len > 0) app->page_search[--app->page_search_len] = '\0'; }
            else if (ev->ch >= 32 && ev->ch < 127 && app->page_search_len + 1 < (int)sizeof(app->page_search)) {
                app->page_search[app->page_search_len++] = ev->ch; app->page_search[app->page_search_len] = '\0';
            }
            return;
        }
        if (app->web.active && app->web.active_is_input) {
            int len = (int)s_len(app->web.active_val);
            if (ev->ctrl && (ev->ch == 'a' || ev->ch == 'A' || ev->scancode == 0x1E)) {
                app->web.active_val[0] = '\0';
            } else if (ev->ch == '\n') {
                char et[260], ep[384];
                url_encode(app->web.active_val, et, sizeof(et));
                s_copy(ep, g_relay_base, sizeof(ep));
                s_cat(ep, "/web_type?text=", sizeof(ep));
                s_cat(ep, et, sizeof(ep));
                s_cat(ep, "&submit=1&w=928", sizeof(ep));
                web_fetch_relay(app, ep);
                app->scroll = 0;
            } else if (ev->ch == '\b') {
                if (len > 0) app->web.active_val[len - 1] = '\0';
            } else if (ev->ch >= 32 && ev->ch < 127 && len + 1 < (int)sizeof(app->web.active_val)) {
                app->web.active_val[len++] = ev->ch;
                app->web.active_val[len] = '\0';
            }
            return;
        }
        if (app->focus_dom_idx >= 0 && app->focus_dom_idx < app->dom_cnt &&
            app->dom[app->focus_dom_idx].kind == DOM_INPUT) {
            DomNode *dn = &app->dom[app->focus_dom_idx];
            int len = (int)s_len(dn->val);
            if (ev->ch == '\n') submit_native_form(app, app->focus_dom_idx);
            else if (ev->ch == '\b') { if (len > 0) dn->val[len - 1] = '\0'; }
            else if (ev->ch >= 32 && ev->ch < 127 && len + 1 < (int)sizeof(dn->val)) {
                dn->val[len++] = ev->ch; dn->val[len] = '\0';
            }
            return;
        }
        return;
    }

    if (ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;

    /* Tab bar hits */
    {
        int tx = bx + 10;
        int tw = (app->tab_cnt > 2) ? 140 : 190;
        for (int t = 0; t < app->tab_cnt; t++) {
            if (pt_in(ev->mx, ev->my, tx, by + 6, tw, 26)) {
                if (app->tab_cnt > 1 && ev->mx >= tx + tw - 20) chrome_tab_close(app, t);
                else chrome_tab_switch(app, t);
                return;
            }
            tx += tw + 4;
        }
        if (app->tab_cnt < 4 && pt_in(ev->mx, ev->my, tx, by + 6, 26, 26)) {
            chrome_tab_new(app, "chrome://newtab");
            return;
        }
    }

    /* Toolbar buttons (< Back, > Forward, R Reload) */
    if (pt_in(ev->mx, ev->my, bx + 12, by + 38, 28, 30)) {
        if (app->hist_cnt > 0) {
            if (app->fwd_cnt < 8 && app->url[0]) s_copy(app->fwd_hist[app->fwd_cnt++], app->url, 320);
            char prev[320];
            s_copy(prev, app->hist[--app->hist_cnt], sizeof(prev));
            chrome_navigate(app, prev, false);
        }
        return;
    }
    if (pt_in(ev->mx, ev->my, bx + 42, by + 38, 28, 30)) {
        if (app->fwd_cnt > 0) {
            if (app->hist_cnt < 8 && app->url[0]) s_copy(app->hist[app->hist_cnt++], app->url, 320);
            char nxt[320];
            s_copy(nxt, app->fwd_hist[--app->fwd_cnt], sizeof(nxt));
            chrome_navigate(app, nxt, false);
        }
        return;
    }
    if (pt_in(ev->mx, ev->my, bx + 72, by + 38, 28, 30)) { chrome_navigate(app, app->url, false); return; }
    if (app->find_open) {
        int fw = 270, fh = 38, fx = bx + bw - fw - 18, fy = by + 114;
        if (pt_in(ev->mx, ev->my, fx, fy, fw, fh)) {
            if (pt_in(ev->mx, ev->my, fx + 236, fy + 5, 26, 28)) { app->find_open = false; app->find_focus = false; return; }
            if (pt_in(ev->mx, ev->my, fx + 190, fy + 5, 42, 28)) { chrome_find_next(app); return; }
            app->find_focus = pt_in(ev->mx, ev->my, fx + 8, fy + 5, 176, 28);
            app->url_focus = false; app->console_focus = false;
            return;
        }
    }
    if (app->menu_open) {
        int mx0 = bx + bw - 220, my0 = by + 70;
        app->menu_open = false;
        if (pt_in(ev->mx, ev->my, mx0 + 6, my0 + 6,   198, 28)) { app->devtools_open = !app->devtools_open; return; }
        if (pt_in(ev->mx, ev->my, mx0 + 6, my0 + 40,  198, 28)) { app->console_open = !app->console_open; return; }
        if (pt_in(ev->mx, ev->my, mx0 + 6, my0 + 74,  198, 28)) { chrome_bookmark_save(app); return; }
        if (pt_in(ev->mx, ev->my, mx0 + 6, my0 + 108, 198, 28)) { chrome_navigate(app, "chrome://bookmarks", true); return; }
        if (pt_in(ev->mx, ev->my, mx0 + 6, my0 + 142, 198, 28)) { chrome_navigate(app, "chrome://history", true); return; }
        if (pt_in(ev->mx, ev->my, mx0 + 6, my0 + 176, 198, 28)) { app->find_open = !app->find_open; app->find_focus = app->find_open; return; }
        if (pt_in(ev->mx, ev->my, mx0 + 6, my0 + 210, 198, 28)) { chrome_navigate(app, "chrome://source", true); return; }
        if (pt_in(ev->mx, ev->my, mx0 + 6, my0 + 244, 198, 28)) { chrome_navigate(app, "chrome://settings", true); return; }
        if (pt_in(ev->mx, ev->my, mx0 + 6, my0 + 278, 198, 28)) {
            app->disable_cache = true; app->throttle_mode = 0; app->ua_custom = true;
            g_relay_dead_until = 0;
            chrome_navigate(app, "https://www.youtube.com/tv", true);
            return;
        }
    }
    if (app->console_open) {
        int cw = 480, ch = 220, cx = bx + 14, cy = by + bh - ch - 12;
        if (pt_in(ev->mx, ev->my, cx, cy, cw, ch)) {
            if (pt_in(ev->mx, ev->my, cx + cw - 34, cy + 6, 26, 24)) { app->console_open = false; app->console_focus = false; return; }
            if (pt_in(ev->mx, ev->my, cx + cw - 68, cy + 174, 56, 32)) {
                size_t cl = s_len(app->console_cmd);
                if (cl > 0) { chrome_js_eval(app, app->console_cmd, cl); app->console_cmd[0] = '\0'; }
                return;
            }
            app->console_focus = pt_in(ev->mx, ev->my, cx + 12, cy + 174, cw - 86, 32);
            app->url_focus = false;
            return;
        }
    }
    if (app->devtools_open) {
        int dw = 360, dh = 266, dx = bx + bw - dw - 12, dy = by + 114;
        if (pt_in(ev->mx, ev->my, dx, dy, dw, dh)) {
            if (pt_in(ev->mx, ev->my, dx + dw - 36, dy + 8, 26, 24)) { app->devtools_open = false; return; }
            if (pt_in(ev->mx, ev->my, dx + 14, dy + 46, dw - 28, 30)) { app->disable_cache = !app->disable_cache; return; }
            if (pt_in(ev->mx, ev->my, dx + 14, dy + 84, dw - 28, 30)) { app->throttle_mode = (app->throttle_mode + 1) % 3; return; }
            if (pt_in(ev->mx, ev->my, dx + 14, dy + 122, dw - 28, 30)) { app->ua_custom = !app->ua_custom; return; }
            if (pt_in(ev->mx, ev->my, dx + 14, dy + 218, dw - 28, 34)) {
                app->devtools_open = false; g_relay_dead_until = 0;
                chrome_navigate(app, app->url, false);
                return;
            }
            return;
        }
    }
    if (pt_in(ev->mx, ev->my, bx + bw - 44, by + 38, 36, 30)) { app->menu_open = !app->menu_open; return; }
    if (pt_in(ev->mx, ev->my, bx + bw - 108, by + 38, 60, 30)) { chrome_navigate(app, app->url, true); return; }

    app->url_focus = pt_in(ev->mx, ev->my, bx + 106, by + 38, bw - 214, 30);

    if (pt_in(ev->mx, ev->my, bx + 10,  by + 74, 134, 26)) { chrome_cycle_se(app); return; }
    if (pt_in(ev->mx, ev->my, bx + 148, by + 74, 60,  26)) { chrome_navigate(app, SE_HOMES[app->search_engine % 4], true); return; }
    if (pt_in(ev->mx, ev->my, bx + 212, by + 74, 86,  26)) { chrome_navigate(app, "chrome://bookmarks", true); return; }
    if (pt_in(ev->mx, ev->my, bx + 302, by + 74, 88,  26)) {
        app->use_live_web = !app->use_live_web;
        if (app->use_live_web) g_relay_dead_until = 0;
        chrome_navigate(app, app->url, false);
        return;
    }
    if (pt_in(ev->mx, ev->my, bx + 394, by + 74, 62,  26)) {
        app->js_enabled = !app->js_enabled;
        chrome_navigate(app, app->url, false);
        return;
    }
    if (pt_in(ev->mx, ev->my, bx + 460, by + 74, 86,  26)) {
        app->show_dom_mode = !app->show_dom_mode;
        app->scroll = 0;
        return;
    }
    if (pt_in(ev->mx, ev->my, bx + bw - 122, by + 74, 54, 26)) { app->scroll = (app->scroll > 220) ? app->scroll - 220 : 0; return; }
    if (pt_in(ev->mx, ev->my, bx + bw - 64,  by + 74, 54, 26)) { app->scroll += 220; return; }

    int vx = bx + 8, vy = by + 112, vw = bw - 16, vh = bh - 120;
    if (!pt_in(ev->mx, ev->my, vx, vy, vw, vh)) return;

    /* Live Chromium CDP interaction */
    if (app->web.active && app->web.tile_cnt > 0) {
        int wx = vx + (vw - app->web.page_w) / 2;
        if (wx < vx) wx = vx;
        int rx = ev->mx - wx;
        int ry = ev->my - vy + app->scroll;
        if (rx < 0) rx = 0;
        if (ry < 0) ry = 0;

        /* Check if user clicked a known link with href for immediate clean navigation */
        for (int h = 0; h < app->web.hit_cnt; h++) {
            const WebHit *wh = &app->web.hits[h];
            if (pt_in(rx, ry, wh->x, wh->y, wh->w, wh->h)) {
                if (wh->kind == 1 && wh->href[0] && !s_starts_ci(wh->href, "javascript:")) {
                    if (s_find_ci(wh->href, "youtube.com") || s_find_ci(wh->href, "youtu.be")) {
                        chrome_navigate(app, wh->href, true);
                        return;
                    }
                    if (chrome_looks_like_download_url(wh->href)) {
                        chrome_download_file(app, wh->href, wh->label);
                        return;
                    }
                }
                break;
            }
        }
        char ep[192], sx[16], sy[16];
        i_toa(rx, sx, sizeof(sx));
        i_toa(ry, sy, sizeof(sy));
        s_copy(ep, g_relay_base, sizeof(ep));
        s_cat(ep, "/web_click?x=", sizeof(ep));
        s_cat(ep, sx, sizeof(ep));
        s_cat(ep, "&y=", sizeof(ep));
        s_cat(ep, sy, sizeof(ep));
        s_cat(ep, "&w=928", sizeof(ep));
        if (web_fetch_relay(app, ep) && !app->web.active_is_input) {
            app->scroll = 0;
        }
        return;
    }

    if (app->lh_active && !app->show_dom_mode) {
        int fi = chrome_first_input_idx(app);
        int bar_h = (fi >= 0) ? 42 : 0;
        if (bar_h > 0 && ev->my < vy + bar_h) {
            if (pt_in(ev->mx, ev->my, vx + 72, vy + 6, 380, 30)) {
                app->page_search_focus = false;
                if (app->focus_dom_idx >= 0 && app->focus_dom_idx < app->dom_cnt) app->dom[app->focus_dom_idx].focused = false;
                app->focus_dom_idx = fi;
                app->dom[fi].focused = true;
            } else if (pt_in(ev->mx, ev->my, vx + 460, vy + 6, 118, 30)) {
                submit_native_form(app, fi);
            } else if (pt_in(ev->mx, ev->my, vx + vw - 148, vy + 6, 138, 30)) {
                app->show_dom_mode = true;
                app->scroll = 0;
            }
            return;
        }
        int r = browser_on_click(ev->mx - vx, ev->my - (vy + bar_h));
        if (r == 2) {
            const char *nu = browser_get_pending_url();
            if (nu && *nu) {
                char next_u[320];
                s_copy(next_u, nu, sizeof(next_u));
                browser_clear_pending_url();
                chrome_navigate(app, next_u, true);
            }
        }
        return;
    }

    app->page_search_focus = false;
    if (app->focus_dom_idx >= 0 && app->focus_dom_idx < app->dom_cnt) {
        app->dom[app->focus_dom_idx].focused = false;
    }
    app->focus_dom_idx = -1;

    for (int i = 0; i < app->dom_cnt; i++) {
        DomNode *dn = &app->dom[i];
        int dy = vy + dn->y - app->scroll;
        if (dy + dn->h < vy || dy > vy + vh) continue;

        if (dn->kind == DOM_YT_SEARCH_BAR) {
            if (pt_in(ev->mx, ev->my, vx + 12, dy, vw - 150, 34)) {
                app->page_search_focus = true;
                return;
            }
            if (pt_in(ev->mx, ev->my, vx + vw - 130, dy, 118, 34)) {
                run_yt_search(app);
                return;
            }
        } else if (dn->kind == DOM_YT_PLAYER) {
            int px = vx + 16, pw = vw - 32;
            int vid_h = app->player.hq_mode ? 405 : 360;
            int box_h = vid_h + 20;
            int cy = dy + box_h + 6;
            int bar_x = px + 14, bar_w = pw - 28;
            if (pt_in(ev->mx, ev->my, px, dy, pw, box_h)) {
                app->player.playing = !app->player.playing;
                return;
            }
            if (pt_in(ev->mx, ev->my, bar_x, cy + 4, bar_w, 16) && app->player.dur_sec > 0) {
                int target_sec = ((ev->mx - bar_x) * app->player.dur_sec) / bar_w;
                int nf = app->player.fps > 0 ? app->player.fps : 20;
                int target_frame = target_sec * nf;
                app->player.play_sec = target_sec;
                if (app->player.relay_mode) {
                    if (target_frame >= app->player.batch_start &&
                        target_frame < app->player.batch_start + app->player.frame_cnt) {
                        app->player.cur_frame = target_frame - app->player.batch_start;
                    } else if (yt_load_relay_pack(app, target_frame, YT_BATCH_FRAMES)) {
                        int cs = (app->player.frame_cnt / nf) + 1;
                        yt_load_pcm_at(app, target_sec, cs);
                        yt_play_cached_pcm(app);
                    }
                } else if (app->player.frame_cnt > 0) {
                    app->player.cur_frame = ((ev->mx - bar_x) * app->player.frame_cnt) / bar_w;
                    if (app->player.cur_frame >= app->player.frame_cnt) app->player.cur_frame = app->player.frame_cnt - 1;
                }
                return;
            }
            if (pt_in(ev->mx, ev->my, px + 14, cy + 24, 84, 30)) {
                app->player.playing = !app->player.playing;
                return;
            }
            if (pt_in(ev->mx, ev->my, px + 104, cy + 24, 84, 30)) {
                app->player.muted = !app->player.muted;
                return;
            }
            if (pt_in(ev->mx, ev->my, px + 194, cy + 24, 108, 30)) {
                app->player.hq_mode = !app->player.hq_mode;
                if (app->player.relay_mode) {
                    int nf = app->player.fps > 0 ? app->player.fps : 20;
                    int cur_f = app->player.batch_start + app->player.cur_frame;
                    if (yt_load_relay_pack(app, cur_f, YT_BATCH_FRAMES)) {
                        int sec = cur_f / nf;
                        int cs = (app->player.frame_cnt / nf) + 1;
                        yt_load_pcm_at(app, sec, cs);
                        yt_play_cached_pcm(app);
                    }
                }
                return;
            }
        } else if (dn->kind == DOM_YT_CARD) {
            if (pt_in(ev->mx, ev->my, vx + dn->x, dy, dn->w, dn->h) && dn->href[0]) {
                chrome_navigate(app, dn->href, true);
                return;
            }
        } else if (dn->kind == DOM_INPUT) {
            if (pt_in(ev->mx, ev->my, vx + dn->x, dy, dn->w, dn->h)) {
                dn->focused = true;
                app->focus_dom_idx = i;
                return;
            }
        } else if (dn->kind == DOM_BUTTON) {
            if (pt_in(ev->mx, ev->my, vx + dn->x, dy, dn->w, dn->h)) {
                if (dn->onclick_js[0] && app->js_enabled) {
                    chrome_js_eval(app, dn->onclick_js, s_len(dn->onclick_js));
                    layout_dom(app, 928);
                    return;
                }
                submit_native_form(app, i);
                return;
            }
        } else if ((dn->kind == DOM_LINK || dn->kind == DOM_IMG) && dn->href[0]) {
            if (pt_in(ev->mx, ev->my, vx + dn->x, dy, dn->w, dn->h)) {
                if (dn->onclick_js[0] && app->js_enabled) {
                    chrome_js_eval(app, dn->onclick_js, s_len(dn->onclick_js));
                    layout_dom(app, 928);
                    if (s_starts_ci(dn->href, "javascript:") || dn->href[0] == '#') return;
                }
                chrome_navigate(app, dn->href, true);
                return;
            }
        }
    }
}

static void chrome_close(void *win) {
    (void)win;
    if (g_app) {
        if (g_app->staged_raw) { g_api->free_fn(g_app->staged_raw); g_app->staged_raw = NULL; }
        chrome_js_destroy(g_app);
        if (g_app->player.pcm_buf) { g_api->free_fn(g_app->player.pcm_buf); g_app->player.pcm_buf = NULL; }
        clear_dom(g_app);
        g_api->free_fn(g_app);
        g_app = NULL;
    }
}

void app_main(const NovaAppApi *api, const char *arg) {
    g_api = api;
    nova_duk_set_api(api);
    g_app = (ChromeApp *)api->malloc_fn(sizeof(ChromeApp));
    m_set(g_app, 0, sizeof(ChromeApp));
    g_app->use_live_web = true;
    g_app->js_enabled = true;
    g_app->focus_dom_idx = -1;
    s_copy(g_app->custom_ua, "Mozilla/5.0 (Linux; Android; SHIELD Android TV) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/118.0.5993.70 Safari/537.36", sizeof(g_app->custom_ua));
    chrome_load_se_cfg(g_app);
    s_copy(g_app->title, "Nova Chrome", sizeof(g_app->title));
    s_copy(g_app->url, (arg && *arg) ? arg : SE_HOMES[g_app->search_engine % 4], sizeof(g_app->url));
    g_app->tab_cnt = 1;
    g_app->active_tab = 0;
    s_copy(g_app->tabs[0].url, g_app->url, sizeof(g_app->tabs[0].url));
    s_copy(g_app->tabs[0].title, "Nova Chrome", sizeof(g_app->tabs[0].title));
    g_app->url_len = (int)s_len(g_app->url);
    g_app->is_youtube = (s_find_ci(g_app->url, "youtube.com") != NULL || s_find_ci(g_app->url, "youtu.be") != NULL);
    s_copy(g_app->status, "Loading 20% • Connecting...", sizeof(g_app->status));
    s_copy(g_app->pending_nav, g_app->url, sizeof(g_app->pending_nav));
    g_app->nav_phase = 1;
    g_app->loading = true;
    g_app->load_pct = 20;
    api->win_create_fn("chrome", "Nova Chrome (.NOSP) - Bare-Metal HTML5 + ES2023", 960, 650, g_app, chrome_render, chrome_ev, chrome_close);
}
