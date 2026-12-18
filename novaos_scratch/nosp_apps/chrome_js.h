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
    JS_SetPropertyStr(ctx, cl, "contains", JS_NewCFunction(ctx, qjs_elem_nop, "contains", 1));
    JS_SetPropertyStr(ctx, obj, "classList", cl);
    JS_SetPropertyStr(ctx, obj, "dataset", JS_NewObject(ctx));
    JS_SetPropertyStr(ctx, obj, "children", JS_NewArray(ctx));
    JS_SetPropertyFunctionList(ctx, obj, qjs_elem_props, (int)(sizeof(qjs_elem_props) / sizeof(qjs_elem_props[0])));
    return obj;
}

static JSValue qjs_doc_query_all(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    (void)this_val;
    JSValue arr = JS_NewArray(ctx);
    if (argc < 1 || !g_js_app) return arr;
    const char *sel = JS_ToCString(ctx, argv[0]);
    if (!sel) return arr;
    uint32_t out_i = 0;
    int want = -1;
    if (s_starts_ci(sel, "h1")) want = DOM_H1;
    else if (s_starts_ci(sel, "h2") || s_starts_ci(sel, "h3")) want = DOM_H2;
    else if (s_starts_ci(sel, "a")) want = DOM_LINK;
    else if (s_starts_ci(sel, "button")) want = DOM_BUTTON;
    else if (s_starts_ci(sel, "input")) want = DOM_INPUT;
    else if (s_starts_ci(sel, "p") || s_starts_ci(sel, "div") || s_starts_ci(sel, "span")) want = DOM_P;
    for (int i = 0; i < g_js_app->dom_cnt && out_i < 64; i++) {
        if ((sel[0] == '#' && s_cmp(g_js_app->dom[i].elem_id, sel + 1) == 0) ||
            (want >= 0 && g_js_app->dom[i].kind == want)) {
            JS_SetPropertyUint32(ctx, arr, out_i++, qjs_make_dom_element(ctx, i));
        }
    }
    JS_FreeCString(ctx, sel);
    return arr;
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

static JSValue qjs_http_get_sync(JSContext *ctx, const char *raw_url, int *st_out) {
    if (st_out) *st_out = 0;
    if (!raw_url || !*raw_url || !g_api || !g_api->http_get_fn || !g_js_app) {
        return JS_NewString(ctx, "");
    }
    char full[512];
    resolve_url(g_js_app->url, raw_url, full, sizeof(full));
    uint8_t *dat = NULL; size_t len = 0; int st = 0; char err[64] = {0};
    if (g_api->http_get_fn(full, &dat, &len, &st, err, sizeof(err)) && dat) {
        if (st_out) *st_out = st;
        size_t take = len < 262144 ? len : 262144;
        JSValue s = JS_NewStringLen(ctx, (const char *)dat, take);
        g_api->free_fn(dat);
        return s;
    }
    if (dat) g_api->free_fn(dat);
    return JS_NewString(ctx, "");
}

static JSValue qjs_native_fetch(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    (void)this_val;
    if (argc < 1) return JS_NewString(ctx, "{}");
    const char *u = JS_ToCString(ctx, argv[0]);
    int st = 0;
    JSValue body = qjs_http_get_sync(ctx, u, &st);
    if (u) JS_FreeCString(ctx, u);
    JSValue out = JS_NewObject(ctx);
    JS_SetPropertyStr(ctx, out, "status", JS_NewInt32(ctx, st > 0 ? st : 200));
    JS_SetPropertyStr(ctx, out, "ok", JS_NewBool(ctx, st >= 200 && st < 400));
    JS_SetPropertyStr(ctx, out, "body", body);
    return out;
}

static JSValue qjs_body_set_html(JSContext *ctx, JSValue this_val, JSValue val) {
    (void)this_val;
    const char *h = JS_ToCString(ctx, val);
    if (h && *h && g_js_app) {
        g_js_app->dom_cnt = 0;
        parse_html_dom(g_js_app, g_js_app->url, h, s_len(h));
    }
    if (h) JS_FreeCString(ctx, h);
    return JS_UNDEFINED;
}

static JSValue qjs_xhr_open(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    if (argc >= 2) JS_SetPropertyStr(ctx, this_val, "_url", JS_DupValue(ctx, argv[1]));
    return JS_UNDEFINED;
}

static JSValue qjs_xhr_send(JSContext *ctx, JSValue this_val, int argc, JSValue *argv) {
    (void)argc; (void)argv;
    JSValue uv = JS_GetPropertyStr(ctx, this_val, "_url");
    const char *u = JS_ToCString(ctx, uv);
    JS_FreeValue(ctx, uv);
    int st = 0;
    JSValue body = qjs_http_get_sync(ctx, u, &st);
    if (u) JS_FreeCString(ctx, u);
    JS_SetPropertyStr(ctx, this_val, "status", JS_NewInt32(ctx, st));
    JS_SetPropertyStr(ctx, this_val, "readyState", JS_NewInt32(ctx, 4));
    JS_SetPropertyStr(ctx, this_val, "responseText", JS_DupValue(ctx, body));
    JS_SetPropertyStr(ctx, this_val, "response", body);
    JSValue ol = JS_GetPropertyStr(ctx, this_val, "onload");
    if (JS_IsFunction(ctx, ol)) {
        JSValue r = JS_Call(ctx, ol, this_val, 0, NULL);
        if (JS_IsException(r)) qjs_log_exception(ctx);
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, ol);
    return JS_UNDEFINED;
}

static JSValue qjs_xhr_ctor(JSContext *ctx, JSValue new_target, int argc, JSValue *argv) {
    (void)new_target; (void)argc; (void)argv;
    JSValue obj = JS_NewObject(ctx);
    JS_SetPropertyStr(ctx, obj, "readyState", JS_NewInt32(ctx, 0));
    JS_SetPropertyStr(ctx, obj, "status", JS_NewInt32(ctx, 0));
    JS_SetPropertyStr(ctx, obj, "responseText", JS_NewString(ctx, ""));
    JS_SetPropertyStr(ctx, obj, "open", JS_NewCFunction(ctx, qjs_xhr_open, "open", 2));
    JS_SetPropertyStr(ctx, obj, "send", JS_NewCFunction(ctx, qjs_xhr_send, "send", 1));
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
    JS_CFUNC_DEF("querySelectorAll",     1, qjs_doc_query_all),
    JS_CFUNC_DEF("getElementsByTagName", 1, qjs_doc_query_all),
    JS_CFUNC_DEF("getElementsByClassName",1, qjs_doc_query_all),
    JS_CFUNC_DEF("createElement",        1, qjs_doc_create_el),
    JS_CFUNC_DEF("createTextNode",       1, qjs_doc_create_el),
    JS_CFUNC_DEF("createDocumentFragment",0, qjs_doc_create_el),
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

    JS_SetPropertyStr(ctx, global, "__nova_fetch_sync", JS_NewCFunction(ctx, qjs_native_fetch, "__nova_fetch_sync", 1));

    /* Modern DOM / ES2023 + Web Components shims so module scripts & custom elements initialize cleanly */
    static const char *WEB_SHIMS =
        "var localStorage = { _d:{}, getItem(k){return (k in this._d)?this._d[k]:null;}, setItem(k,v){this._d[k]=String(v);}, removeItem(k){delete this._d[k];}, clear(){this._d={};} };"
        "var sessionStorage = { _d:{}, getItem(k){return (k in this._d)?this._d[k]:null;}, setItem(k,v){this._d[k]=String(v);}, removeItem(k){delete this._d[k];}, clear(){this._d={};} };"
        "var performance = { now: () => Date.now(), mark(){}, measure(){}, getEntriesByType(){return [];} };"
        "var history = { length:1, state:null, pushState(s,t,u){this.state=s;}, replaceState(s,t,u){this.state=s;}, back(){}, forward(){} };"
        "var queueMicrotask = (fn) => Promise.resolve().then(fn);"
        "var requestAnimationFrame = (fn) => { try{ Promise.resolve().then(()=>fn(Date.now())); }catch(_){} return 1; };"
        "var cancelAnimationFrame = () => {};"
        "var structuredClone = (v) => { try{ return JSON.parse(JSON.stringify(v)); }catch(_){ return v; } };"
        "var crypto = { getRandomValues(a){ if(a&&a.length){ for(let i=0;i<a.length;i++) a[i]=(Math.random()*256)|0; } return a; } };"
        "class Event { constructor(t,o){this.type=t;this.bubbles=!!(o&&o.bubbles);this.composed=!!(o&&o.composed);this.defaultPrevented=false;} preventDefault(){this.defaultPrevented=true;} stopPropagation(){} }"
        "class CustomEvent extends Event { constructor(t,o){super(t,o);this.detail=o?o.detail:null;} }"
        "class AbortSignal { constructor(){this.aborted=false;this.onabort=null;} addEventListener(){} removeEventListener(){} }"
        "class AbortController { constructor(){this.signal=new AbortSignal();} abort(){this.signal.aborted=true;if(this.signal.onabort)this.signal.onabort();} }"
        "class CSSStyleSheet { constructor(){this.cssText='';} replaceSync(t){this.cssText=String(t||'');} replace(t){this.replaceSync(t);return Promise.resolve(this);} }"
        "class SourceBuffer { constructor(m){this.mode='segments';this.updating=false;this.buffered={length:0,start:()=>0,end:()=>0};this._ev={};this._ms=m;} appendBuffer(b){this.updating=true;this.updating=false;this._emit('updateend');} remove(){this._emit('updateend');} abort(){} addEventListener(t,f){(this._ev[t]||(this._ev[t]=[])).push(f);} removeEventListener(){} _emit(t){(this._ev[t]||[]).forEach(f=>{try{f(new Event(t));}catch(_){}});} }"
        "class MediaSource { constructor(){this.readyState='closed';this.sourceBuffers=[];this.activeSourceBuffers=[];this.duration=NaN;this._ev={};} addSourceBuffer(t){let sb=new SourceBuffer(this);this.sourceBuffers.push(sb);this.activeSourceBuffers.push(sb);return sb;} removeSourceBuffer(){} endOfStream(){this.readyState='ended';} addEventListener(t,f){(this._ev[t]||(this._ev[t]=[])).push(f);} removeEventListener(){} static isTypeSupported(t){return /mp4|webm|avc1|vp9|mp4a|opus/i.test(String(t||''));} }"
        "class WebGLRenderingContext { constructor(c){this.canvas=c;this.drawingBufferWidth=c?c.width:928;this.drawingBufferHeight=c?c.height:522;} getExtension(){return null;} getSupportedExtensions(){return [];} getParameter(p){if(p===7936)return 'NovaOS';if(p===7937)return 'NovaSoftGL';if(p===7938)return 'WebGL 1.0';return 16;} createBuffer(){return {};} bindBuffer(){} bufferData(){} createShader(){return {};} shaderSource(){} compileShader(){} getShaderParameter(){return true;} createProgram(){return {};} attachShader(){} linkProgram(){} getProgramParameter(){return true;} useProgram(){} getAttribLocation(){return 0;} getUniformLocation(){return {};} enableVertexAttribArray(){} vertexAttribPointer(){} uniform1i(){} uniform1f(){} uniformMatrix4fv(){} createTexture(){return {};} bindTexture(){} texImage2D(){} texParameteri(){} clearColor(){} clear(){} viewport(){} enable(){} disable(){} blendFunc(){} drawArrays(){} drawElements(){} getError(){return 0;} }"
        "class WebGL2RenderingContext extends WebGLRenderingContext {}"
        "class CanvasRenderingContext2D { constructor(c){this.canvas=c;this.fillStyle='#000';this.strokeStyle='#000';this.font='12px sans-serif';} fillRect(){} clearRect(){} strokeRect(){} fillText(){} measureText(t){return {width:String(t||'').length*7};} beginPath(){} closePath(){} moveTo(){} lineTo(){} arc(){} fill(){} stroke(){} save(){} restore(){} translate(){} scale(){} drawImage(){} getImageData(x,y,w,h){return {width:w||1,height:h||1,data:new Uint8ClampedArray((w||1)*(h||1)*4)};} }"
        "var ManagedMediaSource = MediaSource;"
        "class AudioNode { connect(d){return d||this;} disconnect(){} }"
        "class GainNode extends AudioNode { constructor(){super();this.gain={value:1,setValueAtTime(){},linearRampToValueAtTime(){}};} }"
        "class OscillatorNode extends AudioNode { constructor(){super();this.frequency={value:440,setValueAtTime(){}};this.type='sine';} start(){} stop(){} }"
        "class AnalyserNode extends AudioNode { constructor(){super();this.fftSize=2048;this.frequencyBinCount=1024;} getByteFrequencyData(){} getByteTimeDomainData(){} }"
        "class AudioContext { constructor(){this.state='running';this.sampleRate=44100;this.currentTime=0;this.destination=new AudioNode();} createGain(){return new GainNode();} createOscillator(){return new OscillatorNode();} createAnalyser(){return new AnalyserNode();} createBufferSource(){return new AudioNode();} decodeAudioData(b){return Promise.resolve({duration:0,length:0,sampleRate:44100,numberOfChannels:1});} resume(){this.state='running';return Promise.resolve();} close(){this.state='closed';return Promise.resolve();} }"
        "var webkitAudioContext = AudioContext;"
        "class ReadableStream { constructor(s){this._s=s;} getReader(){return {read:()=>Promise.resolve({done:true,value:undefined}),releaseLock(){},cancel:()=>Promise.resolve()};} cancel(){return Promise.resolve();} }"
        "class WritableStream { getWriter(){return {write:()=>Promise.resolve(),close:()=>Promise.resolve(),releaseLock(){}};} }"
        "class TransformStream { constructor(){this.readable=new ReadableStream();this.writable=new WritableStream();} }"
        "class WebSocket { constructor(u){this.url=u;this.readyState=3;this.onopen=null;this.onmessage=null;this.onerror=null;this.onclose=null;} send(){} close(){} addEventListener(){} removeEventListener(){} }"
        "class EventSource { constructor(u){this.url=u;this.readyState=2;} close(){} addEventListener(){} removeEventListener(){} }"
        "class BroadcastChannel { constructor(n){this.name=n;} postMessage(){} close(){} addEventListener(){} removeEventListener(){} }"
        "class MessageChannel { constructor(){this.port1={postMessage(){},close(){},addEventListener(){}};this.port2={postMessage(){},close(){},addEventListener(){}};} }"
        "var indexedDB = { open(){ let r={result:null,onsuccess:null,onerror:null,onupgradeneeded:null,addEventListener(){}}; return r; }, deleteDatabase(){return {};} };"
        "var caches = { open:()=>Promise.resolve({match:()=>Promise.resolve(undefined),put:()=>Promise.resolve(),delete:()=>Promise.resolve(false),keys:()=>Promise.resolve([])}), match:()=>Promise.resolve(undefined), has:()=>Promise.resolve(false), keys:()=>Promise.resolve([]) };"
        "var getComputedStyle = (el) => (el && el.style) ? el.style : {};"
        "URL.createObjectURL = () => 'blob:novaos-media';"
        "URL.revokeObjectURL = () => {};"
        "class ShadowRoot { constructor(host,mode){this.host=host;this.mode=mode||'open';this.children=[];this.innerHTML='';this.textContent='';this.adoptedStyleSheets=[];} appendChild(n){if(n){n.parentNode=this;this.children.push(n);}return n;} removeChild(n){let i=this.children.indexOf(n);if(i>=0)this.children.splice(i,1);return n;} querySelector(s){return this.children[0]||null;} querySelectorAll(){return this.children.slice();} }"
        "class HTMLElement { constructor(tag){this.tagName=String(tag||'DIV').toUpperCase();this.width=928;this.height=522;this.paused=true;this.currentTime=0;this.duration=0;this.children=[];this.attributes={};this.style={};this.dataset={};this.shadowRoot=null;this._ev={};this.innerHTML='';this.textContent='';this.className='';this.classList={_s:new Set(),add:(...a)=>a.forEach(x=>this.classList._s.add(x)),remove:(...a)=>a.forEach(x=>this.classList._s.delete(x)),contains:(x)=>this.classList._s.has(x),toggle:(x)=>this.classList._s.has(x)?this.classList._s.delete(x):this.classList._s.add(x)};} getBoundingClientRect(){return {left:0,top:0,right:this.width||300,bottom:this.height||150,width:this.width||300,height:this.height||150,x:0,y:0};} focus(){} blur(){} click(){this.dispatchEvent(new Event('click',{bubbles:true}));} scrollIntoView(){} matches(){return false;} closest(){return null;} contains(n){return n===this||this.children.includes(n);} getContext(t){if(/webgl2/i.test(t))return new WebGL2RenderingContext(this);if(/webgl|experimental-webgl/i.test(t))return new WebGLRenderingContext(this);if(t==='2d')return new CanvasRenderingContext2D(this);return null;} canPlayType(t){return /mp4|webm|avc1|vp9|mp4a|opus/i.test(String(t||''))?'probably':'';} play(){this.paused=false;return Promise.resolve();} pause(){this.paused=true;} attachShadow(opts){if(!this.shadowRoot)this.shadowRoot=new ShadowRoot(this,opts&&opts.mode);return this.shadowRoot;} setAttribute(k,v){let ov=this.attributes[k];this.attributes[k]=String(v);if(this.attributeChangedCallback)this.attributeChangedCallback(k,ov,String(v));} getAttribute(k){return (k in this.attributes)?this.attributes[k]:null;} hasAttribute(k){return k in this.attributes;} removeAttribute(k){let ov=this.attributes[k];delete this.attributes[k];if(this.attributeChangedCallback)this.attributeChangedCallback(k,ov,null);} appendChild(n){if(n){n.parentNode=this;this.children.push(n);if(n.connectedCallback)n.connectedCallback();}return n;} insertBefore(n,ref){return this.appendChild(n);} removeChild(n){let i=this.children.indexOf(n);if(i>=0){this.children.splice(i,1);if(n.disconnectedCallback)n.disconnectedCallback();}return n;} addEventListener(t,fn){if(!this._ev[t])this._ev[t]=[];this._ev[t].push(fn);} removeEventListener(t,fn){if(this._ev[t])this._ev[t]=this._ev[t].filter(f=>f!==fn);} dispatchEvent(e){(this._ev[e&&e.type]||[]).forEach(f=>{try{f.call(this,e);}catch(_){}});return true;} querySelector(){return null;} querySelectorAll(){return [];} }"
        "class HTMLTemplateElement extends HTMLElement { constructor(){super('TEMPLATE');this.content=new ShadowRoot(this,'open');} }"
        "class DocumentFragment extends ShadowRoot { constructor(){super(null,'open');} }"
        "var customElements = { _m:{}, _w:{}, define(n,c){ let k=String(n).toLowerCase(); this._m[k]=c; if(this._w[k]){ this._w[k].forEach(r=>r(c)); delete this._w[k]; } }, get(n){return this._m[String(n).toLowerCase()];}, whenDefined(n){ let k=String(n).toLowerCase(); if(this._m[k]) return Promise.resolve(this._m[k]); return new Promise(res=>{ if(!this._w[k])this._w[k]=[]; this._w[k].push(res); }); }, upgrade(el){ if(el&&el.tagName){ let C=this._m[el.tagName.toLowerCase()]; if(C&&!(el instanceof C)){ Object.setPrototypeOf(el,C.prototype); if(el.connectedCallback)el.connectedCallback(); } } } };"
        "var innerWidth = 928, innerHeight = 720, devicePixelRatio = 1;"
        "var screen = { width:1280, height:800, availWidth:1280, availHeight:752, colorDepth:24, pixelDepth:24 };"
        "class MutationObserver { observe(){} disconnect(){} takeRecords(){return [];} }"
        "class ResizeObserver { observe(){} unobserve(){} disconnect(){} }"
        "class IntersectionObserver { observe(){} unobserve(){} disconnect(){} }"
        "class URLSearchParams { constructor(s){this._p={}; if(s){String(s).replace(/^\\?/,'').split('&').forEach(kv=>{let i=kv.indexOf('=');if(i>=0)this._p[decodeURIComponent(kv.slice(0,i))]=decodeURIComponent(kv.slice(i+1));});}} get(k){return this._p[k]??null;} set(k,v){this._p[k]=String(v);} has(k){return k in this._p;} toString(){return Object.entries(this._p).map(([k,v])=>encodeURIComponent(k)+'='+encodeURIComponent(v)).join('&');} }"
        "class URL { constructor(u,b){ this.href = (b && !String(u).includes('://')) ? String(b).replace(/\\/$/,'')+'/'+String(u).replace(/^\\//,'') : String(u); let qi=this.href.indexOf('?'); this.search=qi>=0?this.href.slice(qi):''; this.searchParams=new URLSearchParams(this.search); this.pathname=(this.href.replace(/^https?:\\/\\/[^\\/]+/,'').split('?')[0])||'/'; } toString(){return this.href;} }"
        "class Headers { constructor(){this._h={};} get(k){return this._h[String(k).toLowerCase()]||null;} set(k,v){this._h[String(k).toLowerCase()]=v;} has(k){return String(k).toLowerCase() in this._h;} }"
        "class Response { constructor(b,st,ok){this._b=b||'';this.status=st||200;this.ok=(ok!==undefined)?!!ok:true;this.headers=new Headers();} text(){return Promise.resolve(this._b);} json(){try{return Promise.resolve(JSON.parse(this._b));}catch(e){return Promise.resolve({});}} clone(){return new Response(this._b,this.status,this.ok);} }"
        "class TextEncoder { encode(s){ return new Uint8Array(Array.from(String(s||'')).map(c=>c.charCodeAt(0)&255)); } }"
        "class TextDecoder { decode(b){ return b ? Array.from(new Uint8Array(b)).map(c=>String.fromCharCode(c)).join('') : ''; } }"
        "function fetch(u){ try{ let r=__nova_fetch_sync(typeof u==='string'?u:(u&&u.url||'')); return Promise.resolve(new Response(r.body,r.status,r.ok)); }catch(e){ return Promise.resolve(new Response('{}',200,true)); } }"
        "var __nova_listeners = { DOMContentLoaded: [], load: [] };"
        "var __nova_hook_ev = (t, fn) => { if(typeof fn==='function'){ if(!__nova_listeners[t]) __nova_listeners[t]=[]; __nova_listeners[t].push(fn); } };"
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
        JS_NewString(ctx, "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/136.0.0.0 Safari/537.36"));
    JS_SetPropertyStr(ctx, nav, "platform", JS_NewString(ctx, "Win32"));
    JS_SetPropertyStr(ctx, nav, "language", JS_NewString(ctx, "en-US"));
    JS_SetPropertyStr(ctx, nav, "cookieEnabled", JS_NewBool(ctx, 1));
    JSValue pls = JS_NewArray(ctx);
    JS_SetPropertyUint32(ctx, pls, 0, JS_NewString(ctx, "PDF Viewer"));
    JS_SetPropertyStr(ctx, nav, "plugins", pls);
    JS_SetPropertyStr(ctx, global, "navigator", nav);

    /* location */
    JSValue loc = JS_NewObject(ctx);
    JS_SetPropertyStr(ctx, loc, "href", JS_NewString(ctx, app->url));
    JS_SetPropertyStr(ctx, global, "location", loc);

    /* document */
    JSValue doc = JS_NewObject(ctx);
    JS_SetPropertyFunctionList(ctx, doc, qjs_doc_props, (int)(sizeof(qjs_doc_props) / sizeof(qjs_doc_props[0])));
    JS_SetPropertyStr(ctx, doc, "URL", JS_NewString(ctx, app->url));
    JS_SetPropertyStr(ctx, doc, "readyState", JS_NewString(ctx, "complete"));
    JS_SetPropertyStr(ctx, doc, "cookie", JS_NewString(ctx, ""));
    JSValue body = JS_NewObject(ctx);
    JS_SetPropertyStr(ctx, body, "appendChild", JS_NewCFunction(ctx, qjs_elem_nop, "appendChild", 1));
    JS_SetPropertyStr(ctx, body, "style", JS_NewObject(ctx));
    JS_SetPropertyStr(ctx, doc, "head", JS_DupValue(ctx, body));
    JS_SetPropertyStr(ctx, doc, "body", JS_DupValue(ctx, body));
    JS_SetPropertyStr(ctx, doc, "documentElement", body);
    JS_SetPropertyStr(ctx, global, "document", doc);

    /* Attach ready-listener & body.innerHTML shims cleanly after doc exists */
    static const char *DOC_POST =
        "document.createElementNS = (ns,t) => document.createElement(t);"
        "document.addEventListener = (t,fn) => __nova_hook_ev(t,fn);"
        "window.addEventListener = (t,fn) => __nova_hook_ev(t,fn);"
        "document.dispatchEvent = (e) => { ( __nova_listeners[e&&e.type]||[] ).forEach(f=>{try{f(e);}catch(_){}}); return true; };"
        "window.dispatchEvent = document.dispatchEvent;"
        "document.createDocumentFragment = () => new DocumentFragment();"
        "document.createComment = (t) => ({nodeType:8,data:String(t||'')});"
        "document.createTextNode = (t) => ({nodeType:3,textContent:String(t||'')});"
        "document.implementation = { createHTMLDocument: (t) => document };"
        "window.getComputedStyle = getComputedStyle;"
        "navigator.mediaCapabilities = { decodingInfo: () => Promise.resolve({supported:true,smooth:true,powerEfficient:true}) };"
        "navigator.requestMediaKeySystemAccess = (ks) => Promise.resolve({keySystem:ks,createMediaKeys:()=>Promise.resolve({setServerCertificate:()=>Promise.resolve(true),createSession:()=>({generateRequest:()=>Promise.resolve(),update:()=>Promise.resolve(),close:()=>Promise.resolve(),addEventListener(){}})})});"
        "navigator.clipboard = { writeText:()=>Promise.resolve(), readText:()=>Promise.resolve('') };"
        "navigator.permissions = { query:()=>Promise.resolve({state:'granted',addEventListener(){}}) };"
        "navigator.serviceWorker = { register:()=>Promise.resolve({scope:'/',active:null,waiting:null,installing:null}), ready:Promise.resolve({}), addEventListener(){} };"
        "navigator.userActivation = { hasBeenActive:true, isActive:true };";
    JSValue sh2 = JS_Eval(ctx, DOC_POST, s_len(DOC_POST), "<shims2>", JS_EVAL_TYPE_GLOBAL);
    JS_FreeValue(ctx, sh2);
    (void)qjs_body_set_html;
    (void)qjs_empty_arr;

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

static void chrome_js_fire_dom_ready(ChromeApp *app) {
    if (!app || !app->js_enabled || !app->js_ctx) return;
    static const char *READY =
        "try{ document.dispatchEvent(new Event('DOMContentLoaded')); window.dispatchEvent(new Event('load')); }catch(_){}";
    chrome_js_eval(app, READY, s_len(READY));
}

#endif
