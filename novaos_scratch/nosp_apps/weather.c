#include "nosp_sdk.h"

typedef struct {
    int  city;
    char live_txt[96];
    bool live_ok;
} WeatherApp;

static WeatherApp *g_wt = NULL;
static const char *CITIES[4] = { "Chicago", "New York", "London", "Tokyo" };
static const char *TEMPS[4]  = { "28 F / -2 C", "36 F / 2 C", "44 F / 7 C", "51 F / 11 C" };
static const char *CONDS[4]  = { "Partly Cloudy • Wind 11 mph", "Clear Sky • Wind 8 mph",
                                 "Light Rain • Wind 14 mph", "Sunny • Wind 6 mph" };

static void wt_fetch(WeatherApp *w) {
    uint8_t *dat = NULL; size_t sz = 0; int st = 0; char err[64];
    char url[96];
    s_copy(url, "https://wttr.in/", sizeof(url));
    s_cat(url, CITIES[w->city], sizeof(url));
    s_cat(url, "?format=3", sizeof(url));
    if (g_api->http_get_fn(url, &dat, &sz, &st, err, sizeof(err)) && dat && sz > 0) {
        size_t cp = sz < sizeof(w->live_txt) - 1 ? sz : sizeof(w->live_txt) - 1;
        m_cpy(w->live_txt, dat, cp); w->live_txt[cp] = '\0';
        w->live_ok = true;
        g_api->free_fn(dat);
    } else {
        w->live_ok = false;
        s_copy(w->live_txt, "Offline Forecast (wttr.in unavailable)", sizeof(w->live_txt));
        if (dat) g_api->free_fn(dat);
    }
}

static void wt_render(void *win, int bx, int by, int bw, int bh) {
    (void)win; (void)bh;
    WeatherApp *w = g_wt; if (!w) return;
    bool dk = g_api->is_dark_fn();
    int mx = 0, my = 0, mb = 0; g_api->get_mouse_fn(&mx, &my, &mb);

    for (int i = 0; i < 4; i++) {
        g_api->draw_button_fn(bx + 16 + i * 96, by + 16, 88, 32, CITIES[i], w->city == i, mx, my);
    }
    g_api->fill_rrect_fn(bx + 16, by + 62, bw - 32, 130, 14, dk ? 0xFF1E293BU : 0xFFDBEAFEU);
    g_api->draw_text_fn(F14_BLD, bx + 32, by + 76, dk ? 0xFFFFFFFFU : 0xFF0F172AU, CITIES[w->city]);
    g_api->draw_text_fn(F22_BLD, bx + 32, by + 104, 0xFF0284C7U, TEMPS[w->city]);
    g_api->draw_text_fn(F12_REG, bx + 32, by + 140, dk ? 0xFF94A3B8U : 0xFF334155U, CONDS[w->city]);
    g_api->draw_text_fn(F12_REG, bx + 32, by + 164, w->live_ok ? 0xFF16A34AU : 0xFF64748BU, w->live_txt);

    g_api->draw_button_fn(bx + 16, by + 206, 150, 34, "Refresh Live", true, mx, my);
}

static void wt_ev(void *win, const NovaEvent *ev, int bx, int by, int bw, int bh) {
    (void)win; (void)bw; (void)bh;
    WeatherApp *w = g_wt; if (!w || ev->type != EV_MOUSE_DOWN || ev->btn != 1) return;
    for (int i = 0; i < 4; i++) {
        if (pt_in(ev->mx, ev->my, bx + 16 + i * 96, by + 16, 88, 32)) { w->city = i; return; }
    }
    if (pt_in(ev->mx, ev->my, bx + 16, by + 206, 150, 34)) wt_fetch(w);
}

static void wt_close(void *win) { (void)win; if (g_wt) { g_api->free_fn(g_wt); g_wt = NULL; } }

void app_main(const NovaAppApi *api, const char *arg) {
    (void)arg;
    g_api = api;
    g_wt = (WeatherApp *)api->malloc_fn(sizeof(WeatherApp));
    m_set(g_wt, 0, sizeof(WeatherApp));
    s_copy(g_wt->live_txt, "Click Refresh Live to query wttr.in", sizeof(g_wt->live_txt));
    api->win_create_fn("weather", "Weather (.NOSP)", 420, 260, g_wt, wt_render, wt_ev, wt_close);
}
