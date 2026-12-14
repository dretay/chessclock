/* Cube school: the n-cube, notation and lessons (puzzle.py, and solve3.py's Stage). See cube.h. */
#include "cube.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------- sequences */
void seq_clear(Seq *s) { s->n = 0; }
void seq_push(Seq *s, const char *m)
{
    if (s->n >= SEQ_MAX) { fprintf(stderr, "cubes: a sequence too long\n"); abort(); }
    snprintf(s->m[s->n++], MOVE_LEN, "%s", m);
}
void seq_split(Seq *s, const char *text)
{
    while (text && *text) {
        while (*text == ' ') text++;
        if (!*text) break;
        const char *e = text; while (*e && *e != ' ') e++;
        char m[MOVE_LEN]; int n = (int)(e - text); if (n >= MOVE_LEN) n = MOVE_LEN - 1;
        memcpy(m, text, (size_t)n); m[n] = 0; seq_push(s, m);
        text = e;
    }
}
void seq_cat(Seq *s, const Seq *t) { for (int i = 0; i < t->n; i++) seq_push(s, t->m[i]); }
void seq_join(const Seq *s, char *out, int size)
{
    int o = 0; out[0] = 0;
    for (int i = 0; i < s->n && o < size - 1; i++) o += snprintf(out + o, (size_t)(size - o), i ? " %s" : "%s", s->m[i]);
}
void move_base(const char *m, char *out)
{
    int n = (int)strlen(m);
    while (n && (m[n - 1] == '\'' || m[n - 1] == '2')) n--;
    memcpy(out, m, (size_t)n); out[n] = 0;
}
static bool ends(const char *s, const char *t) { size_t a = strlen(s), b = strlen(t); return a >= b && !strcmp(s + a - b, t); }
void move_invert(const char *m, char *out)
{
    if (ends(m, "2")) { snprintf(out, MOVE_LEN, "%s", m); return; }
    if (ends(m, "'")) { snprintf(out, MOVE_LEN, "%.*s", (int)strlen(m) - 1, m); return; }
    snprintf(out, MOVE_LEN, "%s'", m);
}
void seq_simplify(Seq *s)
{
    Seq out; out.n = 0;
    for (int i = 0; i < s->n; i++) {
        const char *m = s->m[i];
        char b1[MOVE_LEN], b2[MOVE_LEN]; move_base(m, b2);
        if (out.n) move_base(out.m[out.n - 1], b1);
        if (out.n && !strcmp(b1, b2)) {
            const char *l = out.m[out.n - 1];
            int a1 = ends(l, "2") ? 2 : ends(l, "'") ? 3 : 1, a2 = ends(m, "2") ? 2 : ends(m, "'") ? 3 : 1, t = (a1 + a2) % 4;
            out.n--;
            if (t) { char n[MOVE_LEN]; snprintf(n, sizeof n, "%s%s", b2, t == 1 ? "" : t == 2 ? "2" : "'"); seq_push(&out, n); }
        } else seq_push(&out, m);
    }
    *s = out;
}

/* ---------------------------------------------------------------- the cube */
const char *FACES = "UDFBRL";
const int8_t FACE_NORMAL[6][3] = { {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1}, {1,0,0}, {-1,0,0} };
static const int FACE_AXIS[6][2] = { {1,1}, {1,-1}, {2,1}, {2,-1}, {0,1}, {0,-1} };   /* (axis, side) */
int face_index(char f) { const char *p = f ? strchr(FACES, f) : NULL; return p ? (int)(p - FACES) : -1; }
char normal_face(const int8_t nv[3])
{
    for (int i = 0; i < 6; i++) if (!memcmp(FACE_NORMAL[i], nv, 3)) return FACES[i];
    return 0;
}
char opposite_face(char f) { static const char O[] = "DUBFLR"; int i = face_index(f); return i < 0 ? 0 : O[i]; }
void rot90(int8_t v[3], int axis, int q)
{
    int x = v[0], y = v[1], z = v[2], t;
    for (int i = 0; i < ((q % 4) + 4) % 4; i++) {
        if (axis == 0) { t = y; y = -z; z = t; }
        else if (axis == 1) { t = z; z = -x; x = t; }
        else { t = x; x = -y; y = t; }
    }
    v[0] = (int8_t)x; v[1] = (int8_t)y; v[2] = (int8_t)z;
}

void cube_init(Cube *c, int n)
{
    memset(c, 0, sizeof *c);
    c->n = n; c->k2 = n - 1;
    for (int f = 0; f < 6; f++) {
        const int8_t *nv = FACE_NORMAL[f];
        int ax = nv[0] ? 0 : nv[1] ? 1 : 2, o0 = ax == 0 ? 1 : 0, o1 = ax == 2 ? 1 : 2;
        for (int a = -c->k2; a <= c->k2; a += 2) for (int b = -c->k2; b <= c->k2; b += 2) {
            Sticker *s = &c->s[c->ns++];
            s->p[ax] = (int8_t)(c->k2 * nv[ax]); s->p[o0] = (int8_t)a; s->p[o1] = (int8_t)b;
            memcpy(s->nv, nv, 3); s->f = FACES[f];
        }
    }
}
static uint8_t layer_bit(const Cube *c, int coord) { return (uint8_t)(1u << ((coord + c->k2) / 2)); }
bool cube_move(const Cube *c, const char *name, Move *m)
{
    char base[MOVE_LEN]; move_base(name, base);
    int q = ends(name, "2") || ends(name, "2'") ? 2 : ends(name, "'") ? -1 : 1, k = c->k2;
    m->layers = 0;
    if (!base[0]) return false;
    if (!base[1] && strchr("xyz", base[0])) {
        m->axis = base[0] - 'x'; m->q = -q;
        for (int v = -k; v <= k; v += 2) m->layers |= layer_bit(c, v);
        return true;
    }
    if (!base[1] && strchr("MES", base[0])) {
        int side = base[0] == 'S' ? 1 : -1;
        m->axis = base[0] == 'M' ? 0 : base[0] == 'E' ? 1 : 2; m->q = -q * side;
        if (c->n % 2) m->layers = layer_bit(c, 0);
        else for (int v = -k + 2; v < k - 1; v += 2) m->layers |= layer_bit(c, v);
        return true;
    }
    if (base[0] >= '0' && base[0] <= '9') {
        int n = base[0] - '0', f = face_index(base[1]); if (f < 0) return false;
        m->axis = FACE_AXIS[f][0]; int side = FACE_AXIS[f][1];
        for (int i = 0; i < n; i++) m->layers |= layer_bit(c, side * (k - 2 * i));
        m->q = -q * side; return true;
    }
    char up = base[0] >= 'a' && base[0] <= 'z' ? (char)(base[0] - 32) : base[0];
    int f = face_index(up); if (f < 0) return false;
    m->axis = FACE_AXIS[f][0]; int side = FACE_AXIS[f][1];
    size_t bl = strlen(base);
    if (base[bl - 1] == 'w') { m->layers = layer_bit(c, side * k); if (c->n > 2) m->layers |= layer_bit(c, side * (k - 2)); }
    else if (base[0] >= 'a' && base[0] <= 'z') m->layers = layer_bit(c, side * (k - 2));
    else m->layers = layer_bit(c, side * k);
    m->q = -q * side;
    return true;
}
void cube_apply_move(Cube *c, const Move *m)
{
    for (int i = 0; i < c->ns; i++) {
        Sticker *s = &c->s[i];
        if (layer_bit(c, s->p[m->axis]) & m->layers) { rot90(s->p, m->axis, m->q); rot90(s->nv, m->axis, m->q); }
    }
}
void cube_apply(Cube *c, const char *text)
{
    Seq s; s.n = 0; seq_split(&s, text); cube_apply_seq(c, &s);
}
void cube_apply_seq(Cube *c, const Seq *s)
{
    for (int i = 0; i < s->n; i++) {
        Move m;
        if (!cube_move(c, s->m[i], &m)) { fprintf(stderr, "cubes: can't read the move %s\n", s->m[i]); abort(); }
        cube_apply_move(c, &m);
    }
}
char cube_colour_at(const Cube *c, const int8_t p[3], const int8_t nv[3])
{
    for (int i = 0; i < c->ns; i++) if (!memcmp(c->s[i].p, p, 3) && !memcmp(c->s[i].nv, nv, 3)) return c->s[i].f;
    return 0;
}
char cube_colour_at3(const Cube *c, int px, int py, int pz, int nx, int ny, int nz)
{
    int8_t p[3] = { (int8_t)px, (int8_t)py, (int8_t)pz }, nv[3] = { (int8_t)nx, (int8_t)ny, (int8_t)nz };
    return cube_colour_at(c, p, nv);
}
int cube_pieces(const Cube *c, Piece *out)
{
    int n = 0;
    for (int i = 0; i < c->ns; i++) {
        const Sticker *s = &c->s[i];
        int j = 0; while (j < n && memcmp(out[j].p, s->p, 3)) j++;
        if (j == n) { memcpy(out[n].p, s->p, 3); out[n].n = 0; n++; }
        if (out[j].n < 3) { memcpy(out[j].nv[out[j].n], s->nv, 3); out[j].f[out[j].n] = s->f; out[j].n++; }
    }
    return n;
}
const Piece *pieces_at(const Piece *ps, int n, int x, int y, int z)
{
    for (int i = 0; i < n; i++) if (ps[i].p[0] == x && ps[i].p[1] == y && ps[i].p[2] == z) return &ps[i];
    return NULL;
}
static int cmp_char(const void *a, const void *b) { return *(const char *)a - *(const char *)b; }
void piece_sorted(const Piece *p, char *out)
{
    memcpy(out, p->f, (size_t)p->n); out[p->n] = 0; qsort(out, (size_t)p->n, 1, cmp_char);
}
char cube_centre(const Cube *c, char face)
{
    const int8_t *nv = FACE_NORMAL[face_index(face)];
    if (c->n % 2 == 0) {
        if (!c->ref[0]) return face;
        char ref[4]; snprintf(ref, sizeof ref, "%s", c->ref); qsort(ref, strlen(ref), 1, cmp_char);
        Piece ps[CUBE_STICKERS]; int n = cube_pieces(c, ps);
        for (int i = 0; i < n; i++) {
            char s[4]; piece_sorted(&ps[i], s);
            if (strcmp(s, ref)) continue;
            for (int j = 0; j < ps[i].n; j++) {
                if (!memcmp(ps[i].nv[j], nv, 3)) return ps[i].f[j];
                int8_t neg[3] = { (int8_t)-nv[0], (int8_t)-nv[1], (int8_t)-nv[2] };
                if (!memcmp(ps[i].nv[j], neg, 3)) return opposite_face(ps[i].f[j]);
            }
        }
        return face;
    }
    int8_t p[3] = { (int8_t)(c->k2 * nv[0]), (int8_t)(c->k2 * nv[1]), (int8_t)(c->k2 * nv[2]) };
    return cube_colour_at(c, p, nv);
}
bool cube_solved(const Cube *c)
{
    char seen[6] = { 0 };
    for (int i = 0; i < c->ns; i++) {
        int f = face_index(normal_face(c->s[i].nv));
        if (!seen[f]) seen[f] = c->s[i].f; else if (seen[f] != c->s[i].f) return false;
    }
    return true;
}
void turn_spec(const Cube *c, const Move *m, float axis[3], float *lo, float *hi, float *angle)
{
    axis[0] = axis[1] = axis[2] = 0; axis[m->axis] = 1;
    int mn = 99, mx = -99;
    for (int v = -c->k2; v <= c->k2; v += 2) if (layer_bit(c, v) & m->layers) { if (v < mn) mn = v; if (v > mx) mx = v; }
    *lo = mn / 2.0f - 0.25f; *hi = mx / 2.0f + 0.25f; *angle = m->q * (float)M_PI / 2;
}

/* ---------------------------------------------------------------- lessons */
char *str_dup(const char *s) { size_t n = strlen(s) + 1; char *d = malloc(n); memcpy(d, s, n); return d; }
char *str_fmt(const char *fmt, ...)
{
    va_list a; va_start(a, fmt); int n = vsnprintf(NULL, 0, fmt, a); va_end(a);
    char *s = malloc((size_t)n + 1); va_start(a, fmt); vsnprintf(s, (size_t)n + 1, fmt, a); va_end(a);
    return s;
}
Stage *stages_add(Stages *ss, const char *key, const char *title, const char *body)
{
    if (ss->n == ss->cap) { ss->cap = ss->cap ? ss->cap * 2 : 16; ss->st = realloc(ss->st, sizeof *ss->st * (size_t)ss->cap); }
    Stage *st = &ss->st[ss->n++]; memset(st, 0, sizeof *st);
    snprintf(st->key, sizeof st->key, "%s", key);
    st->title = str_dup(title); st->body = str_dup(body);
    return st;
}
void stage_add(Stage *st, const char *caption, const Seq *moves, const char *focus)
{
    if (!moves->n) return;
    if (st->np == st->cap) { st->cap = st->cap ? st->cap * 2 : 8; st->parts = realloc(st->parts, sizeof *st->parts * (size_t)st->cap); }
    Part *p = &st->parts[st->np++];
    p->caption = str_dup(caption);
    p->moves = malloc(sizeof(int) + sizeof p->moves->m[0] * (size_t)moves->n);     /* (just the moves it has) */
    p->moves->n = moves->n; memcpy(p->moves->m, moves->m, sizeof moves->m[0] * (size_t)moves->n);
    snprintf(p->focus, sizeof p->focus, "%s", focus ? focus : "");
}
int stage_moves(const Stage *st) { int n = 0; for (int i = 0; i < st->np; i++) n += st->parts[i].moves->n; return n; }
void stages_free(Stages *ss)
{
    for (int i = 0; i < ss->n; i++) {
        Stage *st = &ss->st[i];
        for (int j = 0; j < st->np; j++) { free(st->parts[j].caption); free(st->parts[j].moves); }
        free(st->parts); free(st->title); free(st->body);
    }
    free(ss->st); ss->st = NULL; ss->n = ss->cap = 0;
}
