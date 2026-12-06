#define _GNU_SOURCE
#include "novaos_json.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static NovaJson *alloc_node(NovaJsonType t) {
    NovaJson *n = calloc(1, sizeof(NovaJson));
    if (n) n->type = t;
    return n;
}

NovaJson *nj_new_null(void) { return alloc_node(NJ_NULL); }
NovaJson *nj_new_bool(bool v) { NovaJson *n = alloc_node(NJ_BOOL); if (n) n->bval = v; return n; }
NovaJson *nj_new_number(double v) { NovaJson *n = alloc_node(NJ_NUMBER); if (n) n->nval = v; return n; }
NovaJson *nj_new_string(const char *s) {
    NovaJson *n = alloc_node(NJ_STRING);
    if (n) n->sval = strdup(s ? s : "");
    return n;
}
NovaJson *nj_new_array(void) { return alloc_node(NJ_ARRAY); }
NovaJson *nj_new_object(void) { return alloc_node(NJ_OBJECT); }

void nj_free(NovaJson *n) {
    if (!n) return;
    free(n->key);
    free(n->sval);
    for (size_t i = 0; i < n->count; i++) nj_free(n->items[i]);
    free(n->items);
    free(n);
}

void nj_array_add(NovaJson *arr, NovaJson *val) {
    if (!arr || !val) return;
    if (arr->count == arr->cap) {
        size_t ncap = arr->cap ? arr->cap * 2 : 8;
        NovaJson **tmp = realloc(arr->items, ncap * sizeof(NovaJson *));
        if (!tmp) return;
        arr->items = tmp;
        arr->cap = ncap;
    }
    arr->items[arr->count++] = val;
}

void nj_obj_set(NovaJson *obj, const char *key, NovaJson *val) {
    if (!obj || obj->type != NJ_OBJECT || !key || !val) return;
    for (size_t i = 0; i < obj->count; i++) {
        if (obj->items[i]->key && strcmp(obj->items[i]->key, key) == 0) {
            nj_free(obj->items[i]);
            val->key = strdup(key);
            obj->items[i] = val;
            return;
        }
    }
    val->key = strdup(key);
    nj_array_add(obj, val);
}

NovaJson *nj_obj_get(const NovaJson *obj, const char *key) {
    if (!obj || obj->type != NJ_OBJECT || !key) return NULL;
    for (size_t i = 0; i < obj->count; i++) {
        if (obj->items[i]->key && strcmp(obj->items[i]->key, key) == 0)
            return obj->items[i];
    }
    return NULL;
}

const char *nj_obj_str(const NovaJson *obj, const char *key, const char *def) {
    NovaJson *v = nj_obj_get(obj, key);
    return (v && v->type == NJ_STRING && v->sval) ? v->sval : def;
}

bool nj_obj_bool(const NovaJson *obj, const char *key, bool def) {
    NovaJson *v = nj_obj_get(obj, key);
    return (v && v->type == NJ_BOOL) ? v->bval : def;
}

double nj_obj_num(const NovaJson *obj, const char *key, double def) {
    NovaJson *v = nj_obj_get(obj, key);
    return (v && v->type == NJ_NUMBER) ? v->nval : def;
}

typedef struct { const char *p; } JParser;

static void skip_ws(JParser *jp) {
    while (*jp->p && (*jp->p == ' ' || *jp->p == '\t' || *jp->p == '\n' || *jp->p == '\r'))
        jp->p++;
}

static char *parse_str_raw(JParser *jp) {
    if (*jp->p != '"') return NULL;
    jp->p++;
    size_t cap = 64, len = 0;
    char *out = malloc(cap);
    if (!out) return NULL;
    while (*jp->p && *jp->p != '"') {
        unsigned char c = (unsigned char)*jp->p++;
        if (c == '\\' && *jp->p) {
            char esc = *jp->p++;
            switch (esc) {
                case '"': c = '"'; break;
                case '\\': c = '\\'; break;
                case '/': c = '/'; break;
                case 'b': c = '\b'; break;
                case 'f': c = '\f'; break;
                case 'n': c = '\n'; break;
                case 'r': c = '\r'; break;
                case 't': c = '\t'; break;
                case 'u': {
                    unsigned int code = 0;
                    for (int k = 0; k < 4 && isxdigit((unsigned char)jp->p[k]); k++) {
                        char h = jp->p[k];
                        code <<= 4;
                        code |= (h <= '9') ? (unsigned int)(h - '0') : (unsigned int)(tolower(h) - 'a' + 10);
                    }
                    if (strlen(jp->p) >= 4) jp->p += 4;
                    if (len + 5 >= cap) { cap *= 2; out = realloc(out, cap); }
                    if (code < 0x80) out[len++] = (char)code;
                    else if (code < 0x800) {
                        out[len++] = (char)(0xC0 | (code >> 6));
                        out[len++] = (char)(0x80 | (code & 0x3F));
                    } else {
                        out[len++] = (char)(0xE0 | (code >> 12));
                        out[len++] = (char)(0x80 | ((code >> 6) & 0x3F));
                        out[len++] = (char)(0x80 | (code & 0x3F));
                    }
                    continue;
                }
                default: c = (unsigned char)esc; break;
            }
        }
        if (len + 4 >= cap) { cap *= 2; out = realloc(out, cap); }
        out[len++] = (char)c;
    }
    if (*jp->p == '"') jp->p++;
    out[len] = '\0';
    return out;
}

static NovaJson *parse_val(JParser *jp);

static NovaJson *parse_val(JParser *jp) {
    skip_ws(jp);
    char c = *jp->p;
    if (!c) return NULL;
    if (c == '"') {
        char *s = parse_str_raw(jp);
        NovaJson *n = nj_new_string(s);
        free(s);
        return n;
    }
    if (c == '{') {
        jp->p++;
        NovaJson *obj = nj_new_object();
        skip_ws(jp);
        if (*jp->p == '}') { jp->p++; return obj; }
        while (*jp->p) {
            skip_ws(jp);
            char *k = parse_str_raw(jp);
            if (!k) break;
            skip_ws(jp);
            if (*jp->p == ':') jp->p++;
            NovaJson *v = parse_val(jp);
            if (v) nj_obj_set(obj, k, v);
            free(k);
            skip_ws(jp);
            if (*jp->p == ',') { jp->p++; continue; }
            if (*jp->p == '}') { jp->p++; break; }
            break;
        }
        return obj;
    }
    if (c == '[') {
        jp->p++;
        NovaJson *arr = nj_new_array();
        skip_ws(jp);
        if (*jp->p == ']') { jp->p++; return arr; }
        while (*jp->p) {
            NovaJson *v = parse_val(jp);
            if (v) nj_array_add(arr, v);
            skip_ws(jp);
            if (*jp->p == ',') { jp->p++; continue; }
            if (*jp->p == ']') { jp->p++; break; }
            break;
        }
        return arr;
    }
    if (strncmp(jp->p, "true", 4) == 0) { jp->p += 4; return nj_new_bool(true); }
    if (strncmp(jp->p, "false", 5) == 0) { jp->p += 5; return nj_new_bool(false); }
    if (strncmp(jp->p, "null", 4) == 0) { jp->p += 4; return nj_new_null(); }
    char *endp = NULL;
    double d = strtod(jp->p, &endp);
    if (endp && endp != jp->p) {
        jp->p = endp;
        return nj_new_number(d);
    }
    return NULL;
}

NovaJson *nj_parse(const char *text) {
    if (!text) return NULL;
    JParser jp = { text };
    return parse_val(&jp);
}

NovaJson *nj_parse_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 0 || sz > 32 * 1024 * 1024) { fclose(f); return NULL; }
    char *buf = malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t n = fread(buf, 1, (size_t)sz, f);
    buf[n] = '\0';
    fclose(f);
    NovaJson *res = nj_parse(buf);
    free(buf);
    return res;
}

typedef struct { char *buf; size_t len, cap; } JBuf;

static void jb_add(JBuf *jb, const char *s, size_t n) {
    if (jb->len + n + 1 >= jb->cap) {
        size_t nc = (jb->cap ? jb->cap * 2 : 256);
        while (nc <= jb->len + n + 1) nc *= 2;
        char *tmp = realloc(jb->buf, nc);
        if (!tmp) return;
        jb->buf = tmp;
        jb->cap = nc;
    }
    memcpy(jb->buf + jb->len, s, n);
    jb->len += n;
    jb->buf[jb->len] = '\0';
}

static void jb_str(JBuf *jb, const char *s) {
    jb_add(jb, "\"", 1);
    for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
        switch (*p) {
            case '"': jb_add(jb, "\\\"", 2); break;
            case '\\': jb_add(jb, "\\\\", 2); break;
            case '\n': jb_add(jb, "\\n", 2); break;
            case '\r': jb_add(jb, "\\r", 2); break;
            case '\t': jb_add(jb, "\\t", 2); break;
            default:
                if (*p < 0x20) {
                    char esc[8];
                    snprintf(esc, sizeof(esc), "\\u%04x", *p);
                    jb_add(jb, esc, 6);
                } else {
                    jb_add(jb, (const char *)p, 1);
                }
        }
    }
    jb_add(jb, "\"", 1);
}

static void jb_dump_node(JBuf *jb, const NovaJson *n, int indent) {
    if (!n || n->type == NJ_NULL) { jb_add(jb, "null", 4); return; }
    if (n->type == NJ_BOOL) { jb_add(jb, n->bval ? "true" : "false", n->bval ? 4 : 5); return; }
    if (n->type == NJ_NUMBER) {
        char num[64];
        if ((double)(long long)n->nval == n->nval) snprintf(num, sizeof(num), "%lld", (long long)n->nval);
        else snprintf(num, sizeof(num), "%.6g", n->nval);
        jb_add(jb, num, strlen(num));
        return;
    }
    if (n->type == NJ_STRING) { jb_str(jb, n->sval); return; }
    if (n->type == NJ_ARRAY) {
        jb_add(jb, "[", 1);
        for (size_t i = 0; i < n->count; i++) {
            if (i) jb_add(jb, ", ", 2);
            jb_dump_node(jb, n->items[i], indent);
        }
        jb_add(jb, "]", 1);
        return;
    }
    if (n->type == NJ_OBJECT) {
        if (n->count == 0) { jb_add(jb, "{}", 2); return; }
        jb_add(jb, "{\n", 2);
        for (size_t i = 0; i < n->count; i++) {
            for (int k = 0; k < indent + 2; k++) jb_add(jb, " ", 1);
            jb_str(jb, n->items[i]->key);
            jb_add(jb, ": ", 2);
            jb_dump_node(jb, n->items[i], indent + 2);
            if (i + 1 < n->count) jb_add(jb, ",", 1);
            jb_add(jb, "\n", 1);
        }
        for (int k = 0; k < indent; k++) jb_add(jb, " ", 1);
        jb_add(jb, "}", 1);
    }
}

char *nj_dump(const NovaJson *node) {
    JBuf jb = { malloc(256), 0, 256 };
    if (jb.buf) jb.buf[0] = '\0';
    jb_dump_node(&jb, node, 0);
    return jb.buf;
}

bool nj_write_file(const char *path, const NovaJson *node) {
    char *txt = nj_dump(node);
    if (!txt) return false;
    char tmp[1024];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) { free(txt); return false; }
    fwrite(txt, 1, strlen(txt), f);
    fputc('\n', f);
    fclose(f);
    free(txt);
    return rename(tmp, path) == 0;
}
