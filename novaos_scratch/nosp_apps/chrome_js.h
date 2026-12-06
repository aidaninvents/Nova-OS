#ifndef NOVA_CHROME_JS_H
#define NOVA_CHROME_JS_H

#include "../third_party/duktape/duktape.h"

extern void nova_duk_set_api(const NovaAppApi *api);
extern int  snprintf(char *buf, size_t sz, const char *fmt, ...);

static ChromeApp *g_js_app = NULL;

static void js_log_append(ChromeApp *app, const char *msg) {
    if (!app || !msg || !*msg) return;
    if (app->js_log[0]) s_cat(app->js_log, " | ", sizeof(app->js_log));
    s_cat(app->js_log, msg, sizeof(app->js_log));
}

static void duk_fatal_handler(void *udata, const char *msg) {
    (void)udata;
    if (g_api && g_api->log_fn) {
        g_api->log_fn("[CHROME-JS] Fatal: ");
        g_api->log_fn(msg ? msg : "unknown");
        g_api->log_fn("\n");
    }
    if (g_js_app && msg) js_log_append(g_js_app, msg);
}

static int js_find_dom_by_id(ChromeApp *app, const char *id) {
    if (!app || !id || !*id) return -1;
    for (int i = 0; i < app->dom_cnt; i++) {
        if (s_cmp(app->dom[i].elem_id, id) == 0) return i;
    }
    return -1;
}

static duk_ret_t js_console_log(duk_context *ctx) {
    int n = duk_get_top(ctx);
    char line[192]; line[0] = '\0';
    for (int i = 0; i < n; i++) {
        const char *s = duk_safe_to_string(ctx, i);
        if (i > 0) s_cat(line, " ", sizeof(line));
        s_cat(line, s ? s : "", sizeof(line));
    }
    if (g_api && g_api->log_fn) {
        g_api->log_fn("[JS console] ");
        g_api->log_fn(line);
        g_api->log_fn("\n");
    }
    if (g_js_app) js_log_append(g_js_app, line);
    return 0;
}

static duk_ret_t js_alert(duk_context *ctx) {
    const char *s = duk_safe_to_string(ctx, 0);
    if (g_js_app && s) {
        s_copy(g_js_app->status, "JS alert: ", sizeof(g_js_app->status));
        s_cat(g_js_app->status, s, sizeof(g_js_app->status));
        js_log_append(g_js_app, g_js_app->status);
    }
    return 0;
}

static duk_ret_t js_doc_write(duk_context *ctx) {
    const char *html = duk_safe_to_string(ctx, 0);
    if (g_js_app && html && *html) {
        parse_html_dom(g_js_app, g_js_app->url, html, s_len(html));
    }
    return 0;
}

static duk_ret_t js_elem_get_prop(duk_context *ctx) {
    int magic = duk_get_current_magic(ctx);
    duk_push_this(ctx);
    duk_get_prop_string(ctx, -1, "\xffidx");
    int idx = duk_get_int_default(ctx, -1, -1);
    duk_pop_2(ctx);
    if (!g_js_app || idx < 0 || idx >= g_js_app->dom_cnt) return 0;
    DomNode *dn = &g_js_app->dom[idx];
    if (magic >= 0 && magic <= 2) { duk_push_string(ctx, dn->text); return 1; }
    if (magic == 3) { duk_push_string(ctx, dn->val); return 1; }
    if (magic == 4) { duk_push_string(ctx, dn->elem_id); return 1; }
    if (magic == 5) { duk_push_string(ctx, dn->href); return 1; }
    if (magic == 6) { duk_push_string(ctx, dn->onclick_js); return 1; }
    return 0;
}

static duk_ret_t js_elem_set_prop(duk_context *ctx) {
    int magic = duk_get_current_magic(ctx);
    const char *val = duk_safe_to_string(ctx, 0);
    duk_push_this(ctx);
    duk_get_prop_string(ctx, -1, "\xffidx");
    int idx = duk_get_int_default(ctx, -1, -1);
    duk_pop_2(ctx);
    if (!g_js_app || idx < 0 || idx >= g_js_app->dom_cnt) return 0;
    DomNode *dn = &g_js_app->dom[idx];
    if (magic >= 0 && magic <= 2) s_copy(dn->text, val ? val : "", sizeof(dn->text));
    else if (magic == 3) s_copy(dn->val, val ? val : "", sizeof(dn->val));
    else if (magic == 4) s_copy(dn->elem_id, val ? val : "", sizeof(dn->elem_id));
    else if (magic == 5) s_copy(dn->href, val ? val : "", sizeof(dn->href));
    else if (magic == 6) s_copy(dn->onclick_js, val ? val : "", sizeof(dn->onclick_js));
    return 0;
}

static duk_ret_t js_elem_nop(duk_context *ctx) { (void)ctx; return 0; }

static void js_push_dom_element(duk_context *ctx, int idx) {
    if (idx < 0 || !g_js_app || idx >= g_js_app->dom_cnt) {
        duk_push_null(ctx);
        return;
    }
    duk_push_object(ctx);
    duk_push_int(ctx, idx);
    duk_put_prop_string(ctx, -2, "\xffidx");

    static const char *props[] = { "innerHTML", "innerText", "textContent", "value", "id", "href", "onclick" };
    for (int i = 0; i < 7; i++) {
        duk_push_string(ctx, props[i]);
        duk_push_c_function(ctx, js_elem_get_prop, 0);
        duk_set_magic(ctx, -1, i);
        duk_push_c_function(ctx, js_elem_set_prop, 1);
        duk_set_magic(ctx, -1, i);
        duk_def_prop(ctx, -4, DUK_DEFPROP_HAVE_GETTER | DUK_DEFPROP_HAVE_SETTER);
    }
    duk_push_object(ctx); /* style */
    duk_put_prop_string(ctx, -2, "style");
    duk_push_c_function(ctx, js_elem_nop, 2);
    duk_put_prop_string(ctx, -2, "addEventListener");
    duk_push_c_function(ctx, js_elem_nop, 2);
    duk_put_prop_string(ctx, -2, "setAttribute");
}

static duk_ret_t js_doc_get_by_id(duk_context *ctx) {
    const char *id = duk_safe_to_string(ctx, 0);
    int idx = js_find_dom_by_id(g_js_app, id);
    js_push_dom_element(ctx, idx);
    return 1;
}

static duk_ret_t js_doc_query_selector(duk_context *ctx) {
    const char *sel = duk_safe_to_string(ctx, 0);
    if (!g_js_app || !sel) { duk_push_null(ctx); return 1; }
    if (sel[0] == '#') {
        js_push_dom_element(ctx, js_find_dom_by_id(g_js_app, sel + 1));
        return 1;
    }
    int want = DOM_P;
    if (s_starts_ci(sel, "h1")) want = DOM_H1;
    else if (s_starts_ci(sel, "h2") || s_starts_ci(sel, "h3")) want = DOM_H2;
    else if (s_starts_ci(sel, "a")) want = DOM_LINK;
    else if (s_starts_ci(sel, "button")) want = DOM_BUTTON;
    else if (s_starts_ci(sel, "input")) want = DOM_INPUT;
    for (int i = 0; i < g_js_app->dom_cnt; i++) {
        if (g_js_app->dom[i].kind == want) { js_push_dom_element(ctx, i); return 1; }
    }
    duk_push_null(ctx);
    return 1;
}

static duk_ret_t js_doc_create_el(duk_context *ctx) {
    const char *tag = duk_safe_to_string(ctx, 0);
    if (!g_js_app) { duk_push_null(ctx); return 1; }
    int kind = DOM_P;
    if (s_starts_ci(tag, "h1")) kind = DOM_H1;
    else if (s_starts_ci(tag, "h2") || s_starts_ci(tag, "h3")) kind = DOM_H2;
    else if (s_starts_ci(tag, "a")) kind = DOM_LINK;
    else if (s_starts_ci(tag, "button")) kind = DOM_BUTTON;
    else if (s_starts_ci(tag, "input")) kind = DOM_INPUT;
    int idx = add_dom(g_js_app, kind, "", "", "", 0);
    js_push_dom_element(ctx, idx);
    return 1;
}

static duk_ret_t js_doc_get_title(duk_context *ctx) {
    duk_push_string(ctx, g_js_app ? g_js_app->title : "");
    return 1;
}
static duk_ret_t js_doc_set_title(duk_context *ctx) {
    const char *t = duk_safe_to_string(ctx, 0);
    if (g_js_app && t) s_copy(g_js_app->title, t, sizeof(g_js_app->title));
    return 0;
}

static duk_ret_t js_set_timeout(duk_context *ctx) {
    /* Execute timer callback safely immediately for micro-DOM hydration */
    if (duk_is_function(ctx, 0)) {
        duk_dup(ctx, 0);
        if (duk_pcall(ctx, 0) != 0) duk_pop(ctx);
        else duk_pop(ctx);
    } else if (duk_is_string(ctx, 0)) {
        const char *code = duk_get_string(ctx, 0);
        if (code && duk_peval_string(ctx, code) != 0) duk_pop(ctx);
        else duk_pop(ctx);
    }
    duk_push_int(ctx, 1);
    return 1;
}

static void chrome_js_destroy(ChromeApp *app) {
    if (app && app->js_ctx) {
        duk_destroy_heap((duk_context *)app->js_ctx);
        app->js_ctx = NULL;
    }
}

static void chrome_js_reset(ChromeApp *app) {
    chrome_js_destroy(app);
    nova_duk_set_api(g_api);
    g_js_app = app;
    app->js_exec_cnt = 0;
    app->js_log[0] = '\0';
    app->ext_script_cnt = 0;
    if (!app->js_enabled) return;

    duk_context *ctx = duk_create_heap(NULL, NULL, NULL, NULL, duk_fatal_handler);
    if (!ctx) return;
    app->js_ctx = ctx;

    duk_push_global_object(ctx);
    duk_dup(ctx, -1); duk_put_prop_string(ctx, -2, "window");
    duk_dup(ctx, -1); duk_put_prop_string(ctx, -2, "self");
    duk_dup(ctx, -1); duk_put_prop_string(ctx, -2, "globalThis");

    duk_push_c_function(ctx, js_alert, 1);
    duk_put_prop_string(ctx, -2, "alert");
    duk_push_c_function(ctx, js_set_timeout, 2);
    duk_put_prop_string(ctx, -2, "setTimeout");
    duk_push_c_function(ctx, js_elem_nop, 1);
    duk_put_prop_string(ctx, -2, "clearTimeout");

    /* console */
    duk_push_object(ctx);
    duk_push_c_function(ctx, js_console_log, DUK_VARARGS);
    duk_put_prop_string(ctx, -2, "log");
    duk_push_c_function(ctx, js_console_log, DUK_VARARGS);
    duk_put_prop_string(ctx, -2, "info");
    duk_push_c_function(ctx, js_console_log, DUK_VARARGS);
    duk_put_prop_string(ctx, -2, "warn");
    duk_push_c_function(ctx, js_console_log, DUK_VARARGS);
    duk_put_prop_string(ctx, -2, "error");
    duk_put_prop_string(ctx, -2, "console");

    /* navigator */
    duk_push_object(ctx);
    duk_push_string(ctx, "Mozilla/5.0 (NovaOS x86_64) AppleWebKit/537.36 Chrome/131.0.0.0 Safari/537.36");
    duk_put_prop_string(ctx, -2, "userAgent");
    duk_push_string(ctx, "NovaOS x86_64");
    duk_put_prop_string(ctx, -2, "platform");
    duk_push_string(ctx, "en-US");
    duk_put_prop_string(ctx, -2, "language");
    duk_put_prop_string(ctx, -2, "navigator");

    /* location */
    duk_push_object(ctx);
    duk_push_string(ctx, app->url);
    duk_put_prop_string(ctx, -2, "href");
    duk_put_prop_string(ctx, -2, "location");

    /* document */
    duk_push_object(ctx);
    duk_push_string(ctx, "title");
    duk_push_c_function(ctx, js_doc_get_title, 0);
    duk_push_c_function(ctx, js_doc_set_title, 1);
    duk_def_prop(ctx, -4, DUK_DEFPROP_HAVE_GETTER | DUK_DEFPROP_HAVE_SETTER);
    duk_push_string(ctx, app->url);
    duk_put_prop_string(ctx, -2, "URL");
    duk_push_c_function(ctx, js_doc_write, 1);
    duk_put_prop_string(ctx, -2, "write");
    duk_push_c_function(ctx, js_doc_write, 1);
    duk_put_prop_string(ctx, -2, "writeln");
    duk_push_c_function(ctx, js_doc_get_by_id, 1);
    duk_put_prop_string(ctx, -2, "getElementById");
    duk_push_c_function(ctx, js_doc_query_selector, 1);
    duk_put_prop_string(ctx, -2, "querySelector");
    duk_push_c_function(ctx, js_doc_create_el, 1);
    duk_put_prop_string(ctx, -2, "createElement");
    duk_push_c_function(ctx, js_elem_nop, 2);
    duk_put_prop_string(ctx, -2, "addEventListener");

    duk_push_object(ctx); /* document.body / documentElement stubs */
    duk_push_c_function(ctx, js_elem_nop, 1);
    duk_put_prop_string(ctx, -2, "appendChild");
    duk_put_prop_string(ctx, -2, "body");
    duk_put_prop_string(ctx, -2, "document");

    duk_pop(ctx); /* global */
}

static void chrome_js_eval(ChromeApp *app, const char *code, size_t len) {
    if (!app || !app->js_enabled || !code || len == 0) return;
    if (!app->js_ctx) chrome_js_reset(app);
    duk_context *ctx = (duk_context *)app->js_ctx;
    if (!ctx) return;
    g_js_app = app;
    app->js_exec_cnt++;
    if (duk_peval_lstring(ctx, code, (duk_size_t)len) != 0) {
        const char *err = duk_safe_to_string(ctx, -1);
        if (g_api && g_api->log_fn && err) {
            g_api->log_fn("[JS eval err] ");
            g_api->log_fn(err);
            g_api->log_fn("\n");
        }
    }
    duk_pop(ctx);
}

#endif
