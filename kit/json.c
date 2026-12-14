/* JSON, read (the Python apps' saved state, for the C app that takes over from them): k_json_parse makes a tree of the
 * text, which it changes (the strings are unescaped where they are, and point into it); k_json_free frees the tree,
 * not the text. Numbers are doubles; \u escapes become UTF-8. */
#include <stdlib.h>
#include <string.h>
#include "kit.h"

typedef struct { char *p; int depth; bool bad; } jp;

static void ws(jp *j) { while (*j->p == ' ' || *j->p == '\t' || *j->p == '\n' || *j->p == '\r') j->p++; }

static char *utf8(char *o, unsigned c)
{
    if (c < 0x80) *o++ = (char)c;
    else if (c < 0x800) { *o++ = (char)(0xC0 | c >> 6); *o++ = (char)(0x80 | (c & 63)); }
    else if (c < 0x10000) { *o++ = (char)(0xE0 | c >> 12); *o++ = (char)(0x80 | (c >> 6 & 63)); *o++ = (char)(0x80 | (c & 63)); }
    else { *o++ = (char)(0xF0 | c >> 18); *o++ = (char)(0x80 | (c >> 12 & 63)); *o++ = (char)(0x80 | (c >> 6 & 63)); *o++ = (char)(0x80 | (c & 63)); }
    return o;
}
static int hex4(const char *s)
{
    int v = 0;
    for (int i = 0; i < 4; i++) {
        char c = s[i]; v <<= 4;
        if (c >= '0' && c <= '9') v |= c - '0'; else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10; else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10; else return -1;
    }
    return v;
}

static char *string(jp *j)                                /* (at the opening quote) */
{
    char *s = ++j->p, *o = s;
    for (;;) {
        char c = *j->p++;
        if (!c) { j->bad = true; return NULL; }
        if (c == '"') break;
        if (c != '\\') { *o++ = c; continue; }
        c = *j->p++;
        switch (c) {
        case 'n': *o++ = '\n'; break; case 't': *o++ = '\t'; break; case 'r': *o++ = '\r'; break;
        case 'b': *o++ = '\b'; break; case 'f': *o++ = '\f'; break;
        case 'u': {
            int u = hex4(j->p);
            if (u < 0) { j->bad = true; return NULL; }
            j->p += 4;
            unsigned cp = (unsigned)u;
            if (u >= 0xD800 && u < 0xDC00 && j->p[0] == '\\' && j->p[1] == 'u') {   /* (a surrogate pair) */
                int lo = hex4(j->p + 2);
                if (lo >= 0xDC00 && lo < 0xE000) { cp = 0x10000 + ((unsigned)(u - 0xD800) << 10) + (unsigned)(lo - 0xDC00); j->p += 6; }
            }
            o = utf8(o, cp); break;
        }
        case 0: j->bad = true; return NULL;
        default: *o++ = c;                                /* (\" \\ \/) */
        }
    }
    *o = 0;
    return s;
}

static kjson *value(jp *j)
{
    ws(j);
    if (j->bad || ++j->depth > 64) { j->bad = true; return NULL; }
    kjson *v = calloc(1, sizeof *v);
    if (!v) { j->bad = true; return NULL; }
    char c = *j->p;
    if (c == '{' || c == '[') {
        const char close = c == '{' ? '}' : ']';
        v->type = c == '{' ? KJ_OBJ : KJ_ARR;
        j->p++; ws(j);
        kjson **tail = &v->kid;
        if (*j->p == close) j->p++;
        else for (;;) {
            char *key = NULL;
            if (v->type == KJ_OBJ) {
                ws(j);
                if (*j->p != '"' || !(key = string(j))) { j->bad = true; break; }
                ws(j);
                if (*j->p++ != ':') { j->bad = true; break; }
            }
            kjson *k = value(j);
            if (!k) break;
            k->key = key; *tail = k; tail = &k->next; v->n++;
            ws(j);
            if (*j->p == ',') { j->p++; continue; }
            if (*j->p == close) { j->p++; break; }
            j->bad = true; break;
        }
    } else if (c == '"') { v->type = KJ_STR; v->str = string(j); }
    else if (!strncmp(j->p, "true", 4)) { v->type = KJ_TRUE; v->num = 1; j->p += 4; }
    else if (!strncmp(j->p, "false", 5)) { v->type = KJ_FALSE; j->p += 5; }
    else if (!strncmp(j->p, "null", 4)) { v->type = KJ_NULL; j->p += 4; }
    else if (!strncmp(j->p, "NaN", 3)) { v->type = KJ_NUM; v->num = 0; j->p += 3; }   /* (Python writes these) */
    else {
        char *end; v->type = KJ_NUM; v->num = strtod(j->p, &end);
        if (end == j->p) j->bad = true;
        j->p = end;
    }
    j->depth--;
    if (j->bad) { k_json_free(v); return NULL; }
    return v;
}

kjson *k_json_parse(char *text)
{
    jp j = { text, 0, false };
    kjson *v = value(&j);
    if (v) { ws(&j); if (*j.p) { k_json_free(v); v = NULL; } }
    return v;
}

void k_json_free(kjson *v)
{
    while (v) { kjson *next = v->next; k_json_free(v->kid); free(v); v = next; }
}

const kjson *k_json_get(const kjson *o, const char *key)
{
    if (!o || o->type != KJ_OBJ) return NULL;
    for (const kjson *k = o->kid; k; k = k->next) if (!strcmp(k->key, key)) return k;
    return NULL;
}
const kjson *k_json_at(const kjson *a, int i)
{
    if (!a || a->type != KJ_ARR || i < 0) return NULL;
    const kjson *k = a->kid;
    while (k && i--) k = k->next;
    return k;
}
int k_json_len(const kjson *a) { return a && (a->type == KJ_ARR || a->type == KJ_OBJ) ? a->n : 0; }
double k_json_num(const kjson *v, double dflt) { return v && (v->type == KJ_NUM || v->type == KJ_TRUE || v->type == KJ_FALSE) ? v->num : dflt; }
bool k_json_bool(const kjson *v, bool dflt) { return !v || v->type == KJ_NULL ? dflt : v->type == KJ_TRUE || (v->type == KJ_NUM && v->num != 0); }
const char *k_json_str(const kjson *v, const char *dflt) { return v && v->type == KJ_STR ? v->str : dflt; }
