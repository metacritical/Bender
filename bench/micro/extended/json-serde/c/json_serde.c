/* AI-authored (agent-generated) C implementation of the json-serde benchmark (workload of PLB's
 * bench/algorithm/json-serde programs; same structure as the Bender port).  Contains its own small
 * RFC 8259 parser and compact serializer (no third-party JSON library).  Objects keep insertion order.
 * Numbers print as integers when integral and < 1e15, otherwise the shortest of %.15g/%.16g/%.17g that
 * round-trips (matches the other ports).  KNOWN NON-EQUIVALENCE: reference programs print md5 of the
 * serialisations; this program prints the two serialisations (one per line) and the harness md5s them.
 * Usage: json_serde NAME N   (reads NAME.json from the cwd): parse+serialize once, then parse N times into
 * an array and serialize the array. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

enum { T_NULL, T_FALSE, T_TRUE, T_NUM, T_STR, T_ARR, T_OBJ };

typedef struct Val {
    int type;
    double num;
    char *str;                 /* string value / (object) unused */
    size_t n, cap;             /* array / object element count */
    struct Val **items;        /* array elements or object values */
    char **keys;               /* object keys */
} Val;

static void *xrealloc(void *p, size_t n) { p = realloc(p, n); if (!p) abort(); return p; }
static Val *newval(int type) { Val *v = calloc(1, sizeof(Val)); if (!v) abort(); v->type = type; return v; }

typedef struct { const char *s; size_t i; } P;
typedef struct { char *p; size_t n, cap; } Buf;

static void bput(Buf *b, const char *s, size_t n) {
    if (b->n + n + 1 > b->cap) { b->cap = (b->n + n + 1) * 2; b->p = xrealloc(b->p, b->cap); }
    memcpy(b->p + b->n, s, n); b->n += n;
}
static void bch(Buf *b, char c) { bput(b, &c, 1); }

static void ws(P *p) { while (p->s[p->i] == ' ' || p->s[p->i] == '\n' || p->s[p->i] == '\r' || p->s[p->i] == '\t') p->i++; }

static void utf8(Buf *b, unsigned cp) {
    if (cp < 0x80) bch(b, (char)cp);
    else if (cp < 0x800) { bch(b, (char)(0xC0 | cp >> 6)); bch(b, (char)(0x80 | (cp & 63))); }
    else if (cp < 0x10000) { bch(b, (char)(0xE0 | cp >> 12)); bch(b, (char)(0x80 | ((cp >> 6) & 63))); bch(b, (char)(0x80 | (cp & 63))); }
    else { bch(b, (char)(0xF0 | cp >> 18)); bch(b, (char)(0x80 | ((cp >> 12) & 63))); bch(b, (char)(0x80 | ((cp >> 6) & 63))); bch(b, (char)(0x80 | (cp & 63))); }
}

static unsigned hex4(const char *s) { unsigned v = 0; for (int i = 0; i < 4; i++) { char c = s[i]; v = v * 16 + (c <= '9' ? c - '0' : (c | 32) - 'a' + 10); } return v; }

static char *parse_string(P *p) {
    Buf b = {0};
    p->i++;
    for (;;) {
        char c = p->s[p->i++];
        if (c == '"') break;
        if (c != '\\') { bch(&b, c); continue; }
        c = p->s[p->i++];
        switch (c) {
        case 'n': bch(&b, '\n'); break; case 't': bch(&b, '\t'); break; case 'r': bch(&b, '\r'); break;
        case 'b': bch(&b, '\b'); break; case 'f': bch(&b, '\f'); break;
        case 'u': {
            unsigned cp = hex4(p->s + p->i); p->i += 4;
            if (cp >= 0xD800 && cp < 0xDC00 && p->s[p->i] == '\\' && p->s[p->i + 1] == 'u') {
                unsigned lo = hex4(p->s + p->i + 2); p->i += 6;
                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
            }
            utf8(&b, cp); break; }
        default: bch(&b, c);
        }
    }
    bch(&b, 0);
    return b.p;
}

static void push(Val *v, Val *item, char *key) {
    if (v->n == v->cap) {
        v->cap = v->cap ? v->cap * 2 : 4;
        v->items = xrealloc(v->items, v->cap * sizeof(Val *));
        if (v->type == T_OBJ) v->keys = xrealloc(v->keys, v->cap * sizeof(char *));
    }
    v->items[v->n] = item;
    if (v->type == T_OBJ) v->keys[v->n] = key;
    v->n++;
}

static Val *parse_value(P *p) {
    ws(p);
    char c = p->s[p->i];
    if (c == '{') {
        Val *v = newval(T_OBJ);
        p->i++; ws(p);
        if (p->s[p->i] == '}') { p->i++; return v; }
        for (;;) {
            ws(p);
            char *k = parse_string(p);
            ws(p); p->i++;                         /* ':' */
            Val *x = parse_value(p);
            push(v, x, k);
            ws(p);
            if (p->s[p->i++] == ',') continue;
            return v;                              /* '}' */
        }
    }
    if (c == '[') {
        Val *v = newval(T_ARR);
        p->i++; ws(p);
        if (p->s[p->i] == ']') { p->i++; return v; }
        for (;;) {
            push(v, parse_value(p), NULL);
            ws(p);
            if (p->s[p->i++] == ',') continue;
            return v;                              /* ']' */
        }
    }
    if (c == '"') { Val *v = newval(T_STR); v->str = parse_string(p); return v; }
    if (c == 't') { p->i += 4; return newval(T_TRUE); }
    if (c == 'f') { p->i += 5; return newval(T_FALSE); }
    if (c == 'n') { p->i += 4; return newval(T_NULL); }
    char *end;
    Val *v = newval(T_NUM);
    v->num = strtod(p->s + p->i, &end);
    p->i = (size_t)(end - p->s);
    return v;
}

static void put_string(Buf *b, const char *s) {
    bch(b, '"');
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"') bput(b, "\\\"", 2);
        else if (c == '\\') bput(b, "\\\\", 2);
        else if (c == '\n') bput(b, "\\n", 2);
        else if (c == '\t') bput(b, "\\t", 2);
        else if (c == '\r') bput(b, "\\r", 2);
        else if (c < 32) { char t[8]; int k = snprintf(t, sizeof t, "\\u%04x", c); bput(b, t, (size_t)k); }
        else bch(b, (char)c);
    }
    bch(b, '"');
}

static void put_number(Buf *b, double x) {
    char t[40];
    int k;
    if (x == (double)(int64_t)x && x < 1e15 && x > -1e15) k = snprintf(t, sizeof t, "%lld", (long long)x);
    else {
        k = snprintf(t, sizeof t, "%.15g", x);
        if (strtod(t, NULL) != x) k = snprintf(t, sizeof t, "%.16g", x);
        if (strtod(t, NULL) != x) k = snprintf(t, sizeof t, "%.17g", x);
    }
    bput(b, t, (size_t)k);
}

static void serialize(Buf *b, const Val *v) {
    switch (v->type) {
    case T_NULL: bput(b, "null", 4); break;
    case T_TRUE: bput(b, "true", 4); break;
    case T_FALSE: bput(b, "false", 5); break;
    case T_NUM: put_number(b, v->num); break;
    case T_STR: put_string(b, v->str); break;
    case T_ARR:
        bch(b, '[');
        for (size_t i = 0; i < v->n; i++) { if (i) bch(b, ','); serialize(b, v->items[i]); }
        bch(b, ']'); break;
    default:
        bch(b, '{');
        for (size_t i = 0; i < v->n; i++) { if (i) bch(b, ','); put_string(b, v->keys[i]); bch(b, ':'); serialize(b, v->items[i]); }
        bch(b, '}');
    }
}

int main(int argc, char **argv) {
    const char *name = argc > 1 ? argv[1] : "sample";
    int n = argc > 2 ? atoi(argv[2]) : 10;
    char path[512];
    snprintf(path, sizeof path, "%s.json", name);
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); return 1; }
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    char *text = malloc((size_t)sz + 1);
    if (fread(text, 1, (size_t)sz, f) != (size_t)sz) return 1;
    text[sz] = 0; fclose(f);

    P p = { text, 0 };
    Val *data = parse_value(&p);
    Buf out = {0};
    serialize(&out, data);
    bch(&out, '\n');
    fwrite(out.p, 1, out.n, stdout);

    Val *list = newval(T_ARR);
    for (int i = 0; i < n; i++) { P q = { text, 0 }; push(list, parse_value(&q), NULL); }
    out.n = 0;
    serialize(&out, list);
    bch(&out, '\n');
    fwrite(out.p, 1, out.n, stdout);
    return 0;
}
