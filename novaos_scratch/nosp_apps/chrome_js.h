#ifndef NOVA_CHROME_JS_H
#define NOVA_CHROME_JS_H

#include "../third_party/quickjs/quickjs.h"

extern void nova_duk_set_api(const NovaAppApi *api);
extern int  snprintf(char *buf, size_t sz, const char *fmt, ...);
extern void *malloc(size_t size);
extern void  free(void *ptr);

typedef struct {
    JSRuntime *rt;
    JSContext *ctx;
} NovaQjsState;

static ChromeApp *g_js_app = NULL;

static void js_log_append(ChromeApp *app, const char *msg) {
    if (!app || !msg || !*msg) return;
    if (app->js_log[0]) s_cat(app->js_log, " | ", sizeof(app->js_log));
    s_cat(app->js_log, msg, sizeof(app->js_log));
}

static void qjs_drain_jobs(JSRuntime *rt) {
    if (!rt) return;
    JSContext *ctx1 = NULL;
    int guard = 0;
    while (guard++ < 64) {
        int r = JS_ExecutePendingJob(rt, &ctx1);
        if (r <= 0) break;
    }
}

static void qjs_log_exception(JSContext *ctx) {
    JSValue ex = JS_GetException(ctx);
    const char *s = JS_ToCString(ctx, ex);
    if (g_api && g_api->log_fn && s) {
        g_api->log_fn("[CHROME-JS err] ");
        g_api->log_fn(s);
        g_api->log_fn("\n");
    }
    if (g_js_app && s) js_log_append(g_js_app, s);
    if (s) JS_FreeCString(ctx, s);
    JS_FreeValue(ctx, ex);
}

static int js_find_dom_by_id(ChromeApp *app, const char *id) {
    if (!app || !id || !*id) return -1;
    for (int i = 0; i < app->dom_cnt; i++) {
        if (s_cmp(app->dom[i].elem_id, id) == 0) return i;
    }
    return -1;
}

static JSValue qjs_console_log(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    (void)this_val;
    char line[224]; line[0] = '\0';
    for (int i = 0; i < argc; i++) {
        const char *s = JS_ToCString(ctx, argv[i]);
        if (i > 0) s_cat(line, " ", sizeof(line));
        s_cat(line, s ? s : "", sizeof(line));
        if (s) JS_FreeCString(ctx, s);
    }
    if (g_api && g_api->log_fn) {
        g_api->log_fn("[JS console] ");
        g_api->log_fn(line);
        g_api->log_fn("\n");
    }
    if (g_js_app) js_log_append(g_js_app, line);
    return JS_UNDEFINED;
}

static JSValue qjs_alert(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    (void)this_val;
    if (argc > 0 && g_js_app) {
        const char *s = JS_ToCString(ctx, argv[0]);
        if (s) {
            s_copy(g_js_app->status, "JS alert: ", sizeof(g_js_app->status));
            s_cat(g_js_app->status, s, sizeof(g_js_app->status));
            js_log_append(g_js_app, g_js_app->status);
            JS_FreeCString(ctx, s);
        }
    }
    return JS_UNDEFINED;
}

static JSValue qjs_doc_write(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    (void)this_val;
    if (argc > 0 && g_js_app) {
        const char *html = JS_ToCString(ctx, argv[0]);
        if (html && *html) {
            parse_html_dom(g_js_app, g_js_app->url, html, s_len(html));
        }
        if (html) JS_FreeCString(ctx, html);
    }
    return JS_UNDEFINED;
}

static JSValue qjs_elem_get_prop(JSContext *ctx, JSValue this_val, int magic) {
    JSValue iv = JS_GetPropertyStr(ctx, this_val, "__nova_idx");
    int32_t idx = -1;
    JS_ToInt32(ctx, &idx, iv);
    JS_FreeValue(ctx, iv);
    if (!g_js_app || idx < 0 || idx >= g_js_app->dom_cnt) return JS_UNDEFINED;
    const DomNode *dn = &g_js_app->dom[idx];
    if (magic >= 0 && magic <= 2) return JS_NewString(ctx, dn->text);
    if (magic == 3) return JS_NewString(ctx, dn->val);
    if (magic == 4) return JS_NewString(ctx, dn->elem_id);
    if (magic == 5) return JS_NewString(ctx, dn->href);
    if (magic == 6) return JS_NewString(ctx, dn->onclick_js);
    return JS_UNDEFINED;
}

static JSValue qjs_elem_set_prop(JSContext *ctx, JSValue this_val, JSValue val, int magic) {
    JSValue iv = JS_GetPropertyStr(ctx, this_val, "__nova_idx");
    int32_t idx = -1;
    JS_ToInt32(ctx, &idx, iv);
    JS_FreeValue(ctx, iv);
    const char *s = JS_ToCString(ctx, val);
    if (g_js_app && idx >= 0 && idx < g_js_app->dom_cnt && s) {
        DomNode *dn = &g_js_app->dom[idx];
        if (magic >= 0 && magic <= 2) s_copy(dn->text, s, sizeof(dn->text));
        else if (magic == 3) s_copy(dn->val, s, sizeof(dn->val));
        else if (magic == 4) s_copy(dn->elem_id, s, sizeof(dn->elem_id));
        else if (magic == 5) s_copy(dn->href, s, sizeof(dn->href));
        else if (magic == 6) s_copy(dn->onclick_js, s, sizeof(dn->onclick_js));
    }
    if (s) JS_FreeCString(ctx, s);
    return JS_UNDEFINED;
}

static JSValue qjs_elem_nop(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    (void)ctx; (void)this_val; (void)argc; (void)argv;
    return JS_UNDEFINED;
}

static const JSCFunctionListEntry qjs_elem_props[] = {
    JS_CGETSET_MAGIC_DEF("innerHTML",   qjs_elem_get_prop, qjs_elem_set_prop, 0),
    JS_CGETSET_MAGIC_DEF("innerText",   qjs_elem_get_prop, qjs_elem_set_prop, 1),
    JS_CGETSET_MAGIC_DEF("textContent", qjs_elem_get_prop, qjs_elem_set_prop, 2),
    JS_CGETSET_MAGIC_DEF("value",       qjs_elem_get_prop, qjs_elem_set_prop, 3),
    JS_CGETSET_MAGIC_DEF("id",          qjs_elem_get_prop, qjs_elem_set_prop, 4),
    JS_CGETSET_MAGIC_DEF("href",        qjs_elem_get_prop, qjs_elem_set_prop, 5),
    JS_CGETSET_MAGIC_DEF("onclick",     qjs_elem_get_prop, qjs_elem_set_prop, 6),
    JS_CFUNC_DEF("addEventListener",    2, qjs_elem_nop),
    JS_CFUNC_DEF("removeEventListener", 2, qjs_elem_nop),
    JS_CFUNC_DEF("setAttribute",        2, qjs_elem_nop),
    JS_CFUNC_DEF("getAttribute",        1, qjs_elem_nop),
    JS_CFUNC_DEF("removeAttribute",     1, qjs_elem_nop),
    JS_CFUNC_DEF("appendChild",         1, qjs_elem_nop),
    JS_CFUNC_DEF("focus",               0, qjs_elem_nop),
};

static JSValue qjs_make_dom_element(JSContext *ctx, int idx) {
    if (idx < 0 || !g_js_app || idx >= g_js_app->dom_cnt) return JS_NULL;
    JSValue obj = JS_NewObject(ctx);
    JS_SetPropertyStr(ctx, obj, "__nova_idx", JS_NewInt32(ctx, idx));
    JS_SetPropertyStr(ctx, obj, "style", JS_NewObject(ctx));
    JSValue cl = JS_NewObject(ctx);
    JS_SetPropertyStr(ctx, cl, "add", JS_NewCFunction(ctx, qjs_elem_nop, "add", 1));
    JS_SetPropertyStr(ctx, cl, "remove", JS_NewCFunction(ctx, qjs_elem_nop, "remove", 1));
    JS_SetPropertyStr(ctx, cl, "toggle", JS_NewCFunction(ctx, qjs_elem_nop, "toggle", 1));
    JS_SetPropertyStr(ctx, obj, "classList", cl);
    JS_SetPropertyFunctionList(ctx, obj, qjs_elem_props, (int)(sizeof(qjs_elem_props) / sizeof(qjs_elem_props[0])));
    return obj;
}

static JSValue qjs_doc_get_by_id(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    (void)this_val;
    if (argc < 1) return JS_NULL;
    const char *id = JS_ToCString(ctx, argv[0]);
    int idx = id ? js_find_dom_by_id(g_js_app, id) : -1;
    if (id) JS_FreeCString(ctx, id);
    return qjs_make_dom_element(ctx, idx);
}

static JSValue qjs_doc_query_selector(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    (void)this_val;
    if (argc < 1 || !g_js_app) return JS_NULL;
    const char *sel = JS_ToCString(ctx, argv[0]);
    if (!sel) return JS_NULL;
    int idx = -1;
    if (sel[0] == '#') {
        idx = js_find_dom_by_id(g_js_app, sel + 1);
    } else {
        int want = DOM_P;
        if (s_starts_ci(sel, "h1")) want = DOM_H1;
        else if (s_starts_ci(sel, "h2") || s_starts_ci(sel, "h3")) want = DOM_H2;
        else if (s_starts_ci(sel, "a")) want = DOM_LINK;
        else if (s_starts_ci(sel, "button")) want = DOM_BUTTON;
        else if (s_starts_ci(sel, "input")) want = DOM_INPUT;
        for (int i = 0; i < g_js_app->dom_cnt; i++) {
            if (g_js_app->dom[i].kind == want) { idx = i; break; }
        }
    }
    JS_FreeCString(ctx, sel);
    return qjs_make_dom_element(ctx, idx);
}

static JSValue qjs_doc_create_el(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    (void)this_val;
    if (argc < 1 || !g_js_app) return JS_NULL;
    const char *tag = JS_ToCString(ctx, argv[0]);
    int kind = DOM_P;
    if (tag) {
        if (s_starts_ci(tag, "h1")) kind = DOM_H1;
        else if (s_starts_ci(tag, "h2") || s_starts_ci(tag, "h3")) kind = DOM_H2;
        else if (s_starts_ci(tag, "a")) kind = DOM_LINK;
        else if (s_starts_ci(tag, "button")) kind = DOM_BUTTON;
        else if (s_starts_ci(tag, "input")) kind = DOM_INPUT;
        JS_FreeCString(ctx, tag);
    }
    int idx = add_dom(g_js_app, kind, "", "", "", 0);
    return qjs_make_dom_element(ctx, idx);
}

static JSValue qjs_doc_get_title(JSContext *ctx, JSValue this_val) {
    (void)this_val;
    return JS_NewString(ctx, g_js_app ? g_js_app->title : "");
}

static JSValue qjs_doc_set_title(JSContext *ctx, JSValue this_val, JSValue val) {
    (void)this_val;
    const char *t = JS_ToCString(ctx, val);
    if (g_js_app && t) s_copy(g_js_app->title, t, sizeof(g_js_app->title));
    if (t) JS_FreeCString(ctx, t);
    return JS_UNDEFINED;
}

static JSValue qjs_set_timeout(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    (void)this_val;
    if (argc > 0) {
        if (JS_IsFunction(ctx, argv[0])) {
            JSValue r = JS_Call(ctx, argv[0], JS_UNDEFINED, 0, NULL);
            if (JS_IsException(r)) qjs_log_exception(ctx);
            JS_FreeValue(ctx, r);
        } else if (JS_IsString(argv[0])) {
            const char *code = JS_ToCString(ctx, argv[0]);
            if (code) {
                JSValue r = JS_Eval(ctx, code, s_len(code), "<timer>", JS_EVAL_TYPE_GLOBAL);
                if (JS_IsException(r)) qjs_log_exception(ctx);
                JS_FreeValue(ctx, r);
                JS_FreeCString(ctx, code);
            }
        }
    }
    return JS_NewInt32(ctx, 1);
}

static JSValue qjs_empty_arr(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    (void)this_val; (void)argc; (void)argv;
    return JS_NewArray(ctx);
}

static JSValue qjs_xhr_ctor(JSContext *ctx, JSValue new_target, int argc, JSValue *argv) {
    (void)new_target; (void)argc; (void)argv;
    JSValue obj = JS_NewObject(ctx);
    JS_SetPropertyStr(ctx, obj, "open", JS_NewCFunction(ctx, qjs_elem_nop, "open", 2));
    JS_SetPropertyStr(ctx, obj, "send", JS_NewCFunction(ctx, qjs_elem_nop, "send", 1));
    JS_SetPropertyStr(ctx, obj, "setRequestHeader", JS_NewCFunction(ctx, qjs_elem_nop, "setRequestHeader", 2));
    JS_SetPropertyStr(ctx, obj, "abort", JS_NewCFunction(ctx, qjs_elem_nop, "abort", 0));
    return obj;
}

static JSValue qjs_match_media(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    (void)this_val; (void)argc; (void)argv;
    JSValue obj = JS_NewObject(ctx);
    JS_SetPropertyStr(ctx, obj, "matches", JS_NewBool(ctx, 0));
    JS_SetPropertyStr(ctx, obj, "addListener", JS_NewCFunction(ctx, qjs_elem_nop, "addListener", 1));
    JS_SetPropertyStr(ctx, obj, "addEventListener", JS_NewCFunction(ctx, qjs_elem_nop, "addEventListener", 2));
    return obj;
}

static const JSCFunctionListEntry qjs_doc_props[] = {
    JS_CGETSET_DEF("title", qjs_doc_get_title, qjs_doc_set_title),
    JS_CFUNC_DEF("write",                1, qjs_doc_write),
    JS_CFUNC_DEF("writeln",              1, qjs_doc_write),
    JS_CFUNC_DEF("getElementById",       1, qjs_doc_get_by_id),
    JS_CFUNC_DEF("querySelector",        1, qjs_doc_query_selector),
    JS_CFUNC_DEF("querySelectorAll",     1, qjs_empty_arr),
    JS_CFUNC_DEF("getElementsByTagName", 1, qjs_empty_arr),
    JS_CFUNC_DEF("getElementsByClassName",1, qjs_empty_arr),
    JS_CFUNC_DEF("createElement",        1, qjs_doc_create_el),
    JS_CFUNC_DEF("createTextNode",       1, qjs_doc_create_el),
    JS_CFUNC_DEF("addEventListener",     2, qjs_elem_nop),
    JS_CFUNC_DEF("removeEventListener",  2, qjs_elem_nop),
};

static void chrome_js_destroy(ChromeApp *app) {
    if (app && app->js_ctx) {
        NovaQjsState *qs = (NovaQjsState *)app->js_ctx;
        if (qs->ctx) JS_FreeContext(qs->ctx);
        if (qs->rt)  JS_FreeRuntime(qs->rt);
        free(qs);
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

    NovaQjsState *qs = (NovaQjsState *)malloc(sizeof(NovaQjsState));
    if (!qs) return;
    qs->rt = JS_NewRuntime();
    if (!qs->rt) { free(qs); return; }
    JS_SetMemoryLimit(qs->rt, 16u * 1024u * 1024u);
    JS_SetMaxStackSize(qs->rt, 192u * 1024u);
    qs->ctx = JS_NewContext(qs->rt);
    if (!qs->ctx) { JS_FreeRuntime(qs->rt); free(qs); return; }
    app->js_ctx = qs;

    JSContext *ctx = qs->ctx;
    JSValue global = JS_GetGlobalObject(ctx);
    JS_SetPropertyStr(ctx, global, "window", JS_DupValue(ctx, global));
    JS_SetPropertyStr(ctx, global, "self", JS_DupValue(ctx, global));

    JS_SetPropertyStr(ctx, global, "alert", JS_NewCFunction(ctx, qjs_alert, "alert", 1));
    JS_SetPropertyStr(ctx, global, "setTimeout", JS_NewCFunction(ctx, qjs_set_timeout, "setTimeout", 2));
    JS_SetPropertyStr(ctx, global, "queueMicrotask", JS_NewCFunction(ctx, qjs_set_timeout, "queueMicrotask", 1));
    JS_SetPropertyStr(ctx, global, "requestAnimationFrame", JS_NewCFunction(ctx, qjs_set_timeout, "requestAnimationFrame", 1));
    JS_SetPropertyStr(ctx, global, "clearTimeout", JS_NewCFunction(ctx, qjs_elem_nop, "clearTimeout", 1));
    JS_SetPropertyStr(ctx, global, "setInterval", JS_NewCFunction(ctx, qjs_elem_nop, "setInterval", 2));
    JS_SetPropertyStr(ctx, global, "clearInterval", JS_NewCFunction(ctx, qjs_elem_nop, "clearInterval", 1));
    JS_SetPropertyStr(ctx, global, "addEventListener", JS_NewCFunction(ctx, qjs_elem_nop, "addEventListener", 2));
    JS_SetPropertyStr(ctx, global, "removeEventListener", JS_NewCFunction(ctx, qjs_elem_nop, "removeEventListener", 2));
    JS_SetPropertyStr(ctx, global, "matchMedia", JS_NewCFunction(ctx, qjs_match_media, "matchMedia", 1));
    JS_SetPropertyStr(ctx, global, "XMLHttpRequest", JS_NewCFunction2(ctx, qjs_xhr_ctor, "XMLHttpRequest", 0, JS_CFUNC_constructor, 0));

    /* Modern DOM / ES2023 Web API shims so module scripts initialize cleanly */
    static const char *WEB_SHIMS =
        "var localStorage = { _d:{}, getItem(k){return this._d[k]??null;}, setItem(k,v){this._d[k]=String(v);}, removeItem(k){delete this._d[k];} };"
        "var sessionStorage = localStorage;"
        "var performance = { now: () => Date.now() };"
        "var history = { pushState(){}, replaceState(){}, back(){}, forward(){} };"
        "var customElements = { define(){}, get(){return undefined;}, whenDefined(){return Promise.resolve();} };"
        "class MutationObserver { observe(){} disconnect(){} takeRecords(){return [];} }"
        "class ResizeObserver { observe(){} unobserve(){} disconnect(){} }"
        "class IntersectionObserver { observe(){} unobserve(){} disconnect(){} }"
        "class URL { constructor(u,b){ this.href = (b && !String(u).includes('://')) ? String(b).replace(/\\/$/,'')+'/'+String(u).replace(/^\\//,'') : String(u); } toString(){return this.href;} }"
        "class Headers { constructor(){this._h={};} get(k){return this._h[k]||null;} set(k,v){this._h[k]=v;} }"
        "class Response { constructor(b){this._b=b||'';this.ok=true;this.status=200;} text(){return Promise.resolve(this._b);} json(){try{return Promise.resolve(JSON.parse(this._b));}catch(e){return Promise.resolve({});}} }"
        "var fetch = () => Promise.resolve(new Response('{}'));"
        "document.createElementNS = (ns, t) => document.createElement(t);";
    JSValue sh = JS_Eval(ctx, WEB_SHIMS, s_len(WEB_SHIMS), "<shims>", JS_EVAL_TYPE_GLOBAL);
    JS_FreeValue(ctx, sh);

    /* console */
    JSValue con = JS_NewObject(ctx);
    JS_SetPropertyStr(ctx, con, "log",   JS_NewCFunction(ctx, qjs_console_log, "log", 1));
    JS_SetPropertyStr(ctx, con, "info",  JS_NewCFunction(ctx, qjs_console_log, "info", 1));
    JS_SetPropertyStr(ctx, con, "warn",  JS_NewCFunction(ctx, qjs_console_log, "warn", 1));
    JS_SetPropertyStr(ctx, con, "error", JS_NewCFunction(ctx, qjs_console_log, "error", 1));
    JS_SetPropertyStr(ctx, global, "console", con);

    /* navigator */
    JSValue nav = JS_NewObject(ctx);
    JS_SetPropertyStr(ctx, nav, "userAgent",
        JS_NewString(ctx, "Mozilla/5.0 (NovaOS x86_64) AppleWebKit/537.36 Chrome/131.0.0.0 Safari/537.36"));
    JS_SetPropertyStr(ctx, nav, "platform", JS_NewString(ctx, "NovaOS x86_64"));
    JS_SetPropertyStr(ctx, nav, "language", JS_NewString(ctx, "en-US"));
    JS_SetPropertyStr(ctx, global, "navigator", nav);

    /* location */
    JSValue loc = JS_NewObject(ctx);
    JS_SetPropertyStr(ctx, loc, "href", JS_NewString(ctx, app->url));
    JS_SetPropertyStr(ctx, global, "location", loc);

    /* document */
    JSValue doc = JS_NewObject(ctx);
    JS_SetPropertyFunctionList(ctx, doc, qjs_doc_props, (int)(sizeof(qjs_doc_props) / sizeof(qjs_doc_props[0])));
    JS_SetPropertyStr(ctx, doc, "URL", JS_NewString(ctx, app->url));
    JSValue body = JS_NewObject(ctx);
    JS_SetPropertyStr(ctx, body, "appendChild", JS_NewCFunction(ctx, qjs_elem_nop, "appendChild", 1));
    JS_SetPropertyStr(ctx, doc, "head", JS_DupValue(ctx, body));
    JS_SetPropertyStr(ctx, doc, "body", JS_DupValue(ctx, body));
    JS_SetPropertyStr(ctx, doc, "documentElement", body);
    JS_SetPropertyStr(ctx, global, "document", doc);

    JS_FreeValue(ctx, global);
}

static void chrome_js_eval(ChromeApp *app, const char *code, size_t len) {
    if (!app || !app->js_enabled || !code || len == 0) return;
    if (!app->js_ctx) chrome_js_reset(app);
    NovaQjsState *qs = (NovaQjsState *)app->js_ctx;
    if (!qs || !qs->ctx) return;
    g_js_app = app;
    app->js_exec_cnt++;

    /* QuickJS requires input[len] == '\0' */
    char *zbuf = (char *)malloc(len + 1u);
    if (!zbuf) return;
    m_cpy(zbuf, code, len);
    zbuf[len] = '\0';

    JSValue res = JS_Eval(qs->ctx, zbuf, len, "<script>", JS_EVAL_TYPE_GLOBAL);
    free(zbuf);
    if (JS_IsException(res)) qjs_log_exception(qs->ctx);
    JS_FreeValue(qs->ctx, res);
    qjs_drain_jobs(qs->rt);
}

#endif
