/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS 3.0.0-WP-i18n-rebase-and-json-tool
 *
 * core_i18n_json.c - the complete JSON parser, kernel build.
 *
 * This is the same implementation ring-3 gets as l1_json.c (extracted into
 * the kernel so the language loader and the L1 json-tool cannot disagree
 * about what JSON is). The helpers below use the kernel lib where one
 * exists (memset/memcpy/strlen come from core_lib_string.h).
 *
 * Implementation notes that matter
 * ================================
 * RECURSIVE DESCENT. `parse_value` dispatches on the first non-space byte
 * and recurses for containers. Depth is bounded explicitly (MAX_DEPTH)
 * because the arena alone would let a malicious "[[[[..." drive the call
 * stack to death before the arena ran out.
 *
 * ARENA. Two bump allocators over ONE caller buffer: objects/members grow
 * up from the bottom, decoded string bytes down from the top. They meet in
 * the middle; crossing means NOMEM. Alignment is enforced per allocation
 * so the member structs are safely addressable. Nothing is ever freed -
 * the arena is dead the moment the caller is done with the tree, which is
 * the right lifetime for a config file that is parsed once at startup.
 *
 * STRINGS. Decoded into the arena, NUL-terminated, with the true byte
 * length kept alongside. \u0000 is legal JSON and would truncate a naive
 * C string, so `len` is authoritative everywhere internal; the NUL exists
 * only so callers can treat the common case as a C string.
 *
 * UTF-8. \uXXXX is decoded to UTF-8. Surrogate pairs (D800-DBFF followed
 * by DC00-DFFF) are combined into one code point; a lone surrogate is
 * rejected as ERR_ESCAPE because emitting one would produce invalid UTF-8
 * (RFC 8259 requires well-formed pairs).
 *
 * NUMBERS. Parsed per RFC 8259 grammar (no leading +, no bare '.', no
 * leading zeros, exponent optional). The integer value is accumulated
 * exactly in long long while the digits fit; the double accumulates for
 * the fractional / exponent case. `is_int` records which happened so
 * callers that need exact integers (build numbers, ports) can rely on it.
 * We never call strtod/strtol: this is freestanding, there is no libc.
 */
#include "core_i18n_json.h"
#include "core_lib_string.h"

/* ------------------------------------------------------------------ */
/* tiny freestanding helpers (no libc in the L1 build)                 */
/* ------------------------------------------------------------------ */

static l1_json_usize j_strlen(const char *s) {
    l1_json_usize n = 0;
    if (!s) return 0;
    while (s[n]) n++;
    return n;
}

static int j_streq_n(const char *a, l1_json_usize alen, const char *b) {
    l1_json_usize i = 0;
    for (; i < alen; i++) {
        if (!b[i] || a[i] != b[i]) return 0;
    }
    return b[i] == 0;
}

static void j_memzero(void *p, l1_json_usize n) {
    unsigned char *q = (unsigned char *)p;
    for (l1_json_usize i = 0; i < n; i++) q[i] = 0;
}

/* Minimal snprintf-alike for the error messages: only "%s" and "%u" are
 * used, which keeps the implementation honest and small. */
static l1_json_usize j_put(const char *prefix, const char *what,
                           unsigned long num, int use_num,
                           char *err, l1_json_usize cap) {
    l1_json_usize n = 0;
    if (!err || cap == 0) return 0;
#define PUT(ch) do { if (n + 1 < cap) err[n++] = (char)(ch); } while (0)
    if (prefix) for (const char *p = prefix; *p; p++) PUT(*p);
    if (what)   for (const char *p = what; *p; p++) PUT(*p);
    if (use_num) {
        char tmp[24];
        int t = 0;
        if (num == 0) tmp[t++] = '0';
        while (num > 0 && t < (int)sizeof(tmp)) { tmp[t++] = (char)('0' + (num % 10)); num /= 10; }
        while (t > 0) PUT(tmp[--t]);
    }
#undef PUT
    err[n] = 0;
    return n;
}

/* ------------------------------------------------------------------ */
/* parser state                                                        */
/* ------------------------------------------------------------------ */

typedef struct {
    const char  *s;          /* source bytes                        */
    l1_json_usize len;
    l1_json_usize pos;       /* cursor                              */

    char        *arena;
    l1_json_usize arena_len;
    l1_json_usize up;        /* bump pointer (grows up)             */
    l1_json_usize down;      /* bump pointer (grows down)           */

    char        *err;
    l1_json_usize err_len;
    int          depth;
} jp_t;

static int jp_fail(jp_t *p, int code, const char *what) {
    j_put(what, " at offset ", (unsigned long)p->pos, 1, p->err, p->err_len);
    return code;
}

/* allocate `n` bytes aligned to 8, growing up */
static void *jp_alloc(jp_t *p, l1_json_usize n) {
    l1_json_usize aligned = (p->up + 7u) & ~(l1_json_usize)7u;
    if (aligned + n > p->down) return (void *)0;
    void *r = p->arena + aligned;
    p->up = aligned + n;
    j_memzero(r, n);
    return r;
}

/* allocate `n` bytes growing DOWN (string storage) */
static char *jp_alloc_down(jp_t *p, l1_json_usize n) {
    if (p->down < p->up + n) return (char *)0;
    p->down -= n;
    return p->arena + p->down;
}

/* skip JSON whitespace: space, tab, LF, CR only (RFC 8259 2) */
static void jp_ws(jp_t *p) {
    while (p->pos < p->len) {
        char c = p->s[p->pos];
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') p->pos++;
        else break;
    }
}

static int jp_peek(jp_t *p) {
    return (p->pos < p->len) ? (unsigned char)p->s[p->pos] : -1;
}

/* ------------------------------------------------------------------ */
/* UTF-8 emission                                                      */
/* ------------------------------------------------------------------ */

/* Encode one code point; returns bytes written (1..4) or 0 on a value
 * that cannot be encoded (lone surrogate / > 0x10FFFF). */
static int utf8_put(unsigned u, char *out) {
    if (u <= 0x7F) { out[0] = (char)u; return 1; }
    if (u <= 0x7FF) {
        out[0] = (char)(0xC0 | (u >> 6));
        out[1] = (char)(0x80 | (u & 0x3F));
        return 2;
    }
    if (u >= 0xD800 && u <= 0xDFFF) return 0;          /* surrogate: illegal */
    if (u <= 0xFFFF) {
        out[0] = (char)(0xE0 | (u >> 12));
        out[1] = (char)(0x80 | ((u >> 6) & 0x3F));
        out[2] = (char)(0x80 | (u & 0x3F));
        return 3;
    }
    if (u <= 0x10FFFF) {
        out[0] = (char)(0xF0 | (u >> 18));
        out[1] = (char)(0x80 | ((u >> 12) & 0x3F));
        out[2] = (char)(0x80 | ((u >> 6) & 0x3F));
        out[3] = (char)(0x80 | (u & 0x3F));
        return 4;
    }
    return 0;                                          /* out of range */
}

static int hex_val(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* Read exactly 4 hex digits at p->pos, advancing. -1 on bad input. */
static long jp_hex4(jp_t *p) {
    if (p->pos + 4 > p->len) return -1;
    long v = 0;
    for (int i = 0; i < 4; i++) {
        int h = hex_val((unsigned char)p->s[p->pos + i]);
        if (h < 0) return -1;
        v = (v << 4) | h;
    }
    p->pos += 4;
    return v;
}

/* ------------------------------------------------------------------ */
/* string parsing                                                      */
/* ------------------------------------------------------------------ */

/* Parse a JSON string starting at the opening quote. Decodes escapes into
 * the arena. On success fills out_ptr/out_len. */
static int jp_string(jp_t *p, const char **out_ptr, l1_json_usize *out_len) {
    if (jp_peek(p) != '"') return jp_fail(p, L1_JSON_ERR_SYNTAX, "expected string");
    p->pos++;                                   /* past opening quote */

    /* Worst case the decoded string is no longer than the raw text, so
     * reserve that much at the top; unused tail is waste, not a bug, and
     * keeps the decoder single-pass with no realloc. */
    l1_json_usize start = p->pos;
    l1_json_usize raw = 0;
    /* measure the raw extent first (needed for the reservation) */
    {
        l1_json_usize q = p->pos;
        while (q < p->len) {
            char c = p->s[q];
            if (c == '\\') { if (q + 1 < p->len) { q += 2; continue; } else break; }
            if (c == '"') break;
            q++;
        }
        raw = q - start;
    }

    char *buf = jp_alloc_down(p, raw + 1);
    if (!buf) return jp_fail(p, L1_JSON_ERR_NOMEM, "string does not fit arena");

    l1_json_usize n = 0;
    for (;;) {
        if (p->pos >= p->len) return jp_fail(p, L1_JSON_ERR_UNTERM, "unterminated string");
        unsigned char c = (unsigned char)p->s[p->pos];
        if (c == '"') { p->pos++; break; }
        if (c < 0x20)
            return jp_fail(p, L1_JSON_ERR_SYNTAX, "raw control char in string");
        if (c != '\\') { buf[n++] = (char)c; p->pos++; continue; }

        /* escape */
        p->pos++;
        if (p->pos >= p->len) return jp_fail(p, L1_JSON_ERR_UNTERM, "unterminated escape");
        char e = p->s[p->pos++];
        switch (e) {
        case '"':  buf[n++] = '"';  break;
        case '\\': buf[n++] = '\\'; break;
        case '/':  buf[n++] = '/';  break;
        case 'b':  buf[n++] = '\b'; break;
        case 'f':  buf[n++] = '\f'; break;
        case 'n':  buf[n++] = '\n'; break;
        case 'r':  buf[n++] = '\r'; break;
        case 't':  buf[n++] = '\t'; break;
        case 'u': {
            long u = jp_hex4(p);
            if (u < 0) return jp_fail(p, L1_JSON_ERR_ESCAPE, "bad \\u escape");
            unsigned uu = (unsigned)u;
            /* surrogate pair handling */
            if (uu >= 0xD800 && uu <= 0xDBFF) {
                if (p->pos + 1 < p->len && p->s[p->pos] == '\\' &&
                    p->s[p->pos + 1] == 'u') {
                    l1_json_usize save = p->pos;
                    p->pos += 2;
                    long lo = jp_hex4(p);
                    if (lo < 0) return jp_fail(p, L1_JSON_ERR_ESCAPE, "bad low surrogate");
                    if (lo >= 0xDC00 && lo <= 0xDFFF) {
                        unsigned cp = 0x10000u
                                    + (((unsigned)uu - 0xD800u) << 10)
                                    + ((unsigned)lo - 0xDC00u);
                        int k = utf8_put(cp, buf + n);
                        if (!k) return jp_fail(p, L1_JSON_ERR_ESCAPE, "bad surrogate pair");
                        n += (l1_json_usize)k;
                        break;
                    }
                    p->pos = save;      /* not a low surrogate: lone high */
                }
                return jp_fail(p, L1_JSON_ERR_ESCAPE, "lone high surrogate");
            }
            if (uu >= 0xDC00 && uu <= 0xDFFF)
                return jp_fail(p, L1_JSON_ERR_ESCAPE, "lone low surrogate");
            int k = utf8_put(uu, buf + n);
            if (!k) return jp_fail(p, L1_JSON_ERR_ESCAPE, "unencodable code point");
            n += (l1_json_usize)k;
            break;
        }
        default:
            return jp_fail(p, L1_JSON_ERR_ESCAPE, "invalid escape character");
        }
    }
    buf[n] = 0;
    *out_ptr = buf;
    *out_len = n;
    return L1_JSON_OK;
}

/* ------------------------------------------------------------------ */
/* number parsing                                                      */
/* ------------------------------------------------------------------ */

/* RFC 8259 number:  -?(0|[1-9][0-9]*)(\.[0-9]+)?([eE][+-]?[0-9]+)?
 *
 * Everything is accumulated as INTEGERS - no `double` appears anywhere in
 * this parser. That is a hard requirement here, not a stylistic choice: the
 * L1 toolchain compiles with -mno-sse, and GCC then refuses to pass or
 * return a floating-point value in a register ("SSE register return with
 * SSE disabled"). Keeping the representation integral also means
 * "12345678901234" survives exactly instead of being rounded through a
 * binary double, and 1e10 stays 1e10 instead of a float approximation.
 *
 * Representation (see l1_json.h):
 *   ll      integer part magnitude          "12.34" -> 12
 *   frac6   fraction scaled to 6 digits     "12.34" -> 340000
 *   exp10   exponent as written, signed     "1e10"  -> 10
 *   neg     literal sign
 *
 * Single pass: every digit is classified while the cursor moves, so the
 * integer part, the fraction and the exponent are all accumulated without
 * re-scanning the literal.
 */
static int jp_number(jp_t *p, l1_json_t *out) {
    int neg = 0, is_int = 1;
    long long ip = 0, f6 = 0;
    int fdig = 0;                 /* fraction digits consumed (max 6)  */
    int exp_sign = 1, exp_val = 0, exp_seen = 0;

    if (jp_peek(p) == '-') { neg = 1; p->pos++; }

    /* ---- integer part ---- */
    int c = jp_peek(p);
    if (c < 0) return jp_fail(p, L1_JSON_ERR_NUMBER, "number ends early");
    if (c == '0') {
        p->pos++;
        int d = jp_peek(p);
        if (d >= '0' && d <= '9')
            return jp_fail(p, L1_JSON_ERR_NUMBER, "leading zero in number");
    } else if (c >= '1' && c <= '9') {
        while ((c = jp_peek(p)) >= '0' && c <= '9') {
            /* saturate rather than wrap if the magnitude is absurd */
            if (ip <= (0x7FFFFFFFFFFFFFFFLL - 9) / 10) ip = ip * 10 + (c - '0');
            p->pos++;
        }
    } else {
        return jp_fail(p, L1_JSON_ERR_NUMBER, "no digits in number");
    }

    /* ---- fraction ---- */
    if (jp_peek(p) == '.') {
        is_int = 0;
        p->pos++;
        int d = jp_peek(p);
        if (d < '0' || d > '9')
            return jp_fail(p, L1_JSON_ERR_NUMBER, "no digit after decimal point");
        while ((d = jp_peek(p)) >= '0' && d <= '9') {
            if (fdig < 6) {                      /* keep 6 significant digits */
                f6 = f6 * 10 + (d - '0');
                fdig++;
            }
            p->pos++;
        }
        /* scale up to a full 1e6 so frac6 always means "millionths" */
        while (fdig < 6) { f6 *= 10; fdig++; }
    }

    /* ---- exponent ---- */
    if (jp_peek(p) == 'e' || jp_peek(p) == 'E') {
        is_int = 0; exp_seen = 1;
        p->pos++;
        if (jp_peek(p) == '+') p->pos++;
        else if (jp_peek(p) == '-') { exp_sign = -1; p->pos++; }
        int d = jp_peek(p);
        if (d < '0' || d > '9')
            return jp_fail(p, L1_JSON_ERR_NUMBER, "no digit in exponent");
        while ((d = jp_peek(p)) >= '0' && d <= '9') {
            if (exp_val < 100000) exp_val = exp_val * 10 + (d - '0');
            p->pos++;
        }
    }

    out->type = L1_JSON_NUMBER;
    out->u.number.is_int = is_int;
    out->u.number.neg    = neg;
    out->u.number.ll     = ip;
    out->u.number.frac6  = f6;
    out->u.number.exp10  = exp_seen ? (exp_sign * exp_val) : 0;
    return L1_JSON_OK;
}

/* ------------------------------------------------------------------ */
/* literals                                                            */
/* ------------------------------------------------------------------ */

static int jp_literal(jp_t *p, const char *word) {
    l1_json_usize n = j_strlen(word);
    if (p->pos + n > p->len) return 0;
    for (l1_json_usize i = 0; i < n; i++)
        if (p->s[p->pos + i] != word[i]) return 0;
    p->pos += n;
    return 1;
}

/* ------------------------------------------------------------------ */
/* values (recursive descent)                                          */
/* ------------------------------------------------------------------ */

static int jp_value(jp_t *p, l1_json_t *out);

static int jp_array(jp_t *p, l1_json_t *out) {
    p->pos++;                                   /* '[' */
    out->type = L1_JSON_ARRAY;
    out->u.container.head = (l1_json_member_t *)0;
    out->u.container.count = 0;

    l1_json_member_t **tail = &out->u.container.head;
    jp_ws(p);
    if (jp_peek(p) == ']') { p->pos++; return L1_JSON_OK; }

    for (;;) {
        l1_json_member_t *m = (l1_json_member_t *)jp_alloc(p, sizeof(*m));
        if (!m) return jp_fail(p, L1_JSON_ERR_NOMEM, "array element does not fit arena");
        l1_json_t *v = (l1_json_t *)jp_alloc(p, sizeof(*v));
        if (!v) return jp_fail(p, L1_JSON_ERR_NOMEM, "array value does not fit arena");
        int rc = jp_value(p, v);
        if (rc != L1_JSON_OK) return rc;
        m->key = (const char *)0;
        m->key_len = 0;
        m->value = v;
        m->next = (l1_json_member_t *)0;
        *tail = m;
        tail = &m->next;
        out->u.container.count++;

        jp_ws(p);
        int c = jp_peek(p);
        if (c == ',') { p->pos++; jp_ws(p); continue; }
        if (c == ']') { p->pos++; return L1_JSON_OK; }
        if (c < 0) return jp_fail(p, L1_JSON_ERR_UNTERM, "unterminated array");
        return jp_fail(p, L1_JSON_ERR_SYNTAX, "expected ',' or ']' in array");
    }
}

static int jp_object(jp_t *p, l1_json_t *out) {
    p->pos++;                                   /* '{' */
    out->type = L1_JSON_OBJECT;
    out->u.container.head = (l1_json_member_t *)0;
    out->u.container.count = 0;

    l1_json_member_t **tail = &out->u.container.head;
    jp_ws(p);
    if (jp_peek(p) == '}') { p->pos++; return L1_JSON_OK; }

    for (;;) {
        jp_ws(p);
        const char *k = (const char *)0;
        l1_json_usize klen = 0;
        int rc = jp_string(p, &k, &klen);
        if (rc != L1_JSON_OK) return rc;

        jp_ws(p);
        if (jp_peek(p) != ':')
            return jp_fail(p, L1_JSON_ERR_SYNTAX, "expected ':' after object key");
        p->pos++;
        jp_ws(p);

        l1_json_member_t *m = (l1_json_member_t *)jp_alloc(p, sizeof(*m));
        if (!m) return jp_fail(p, L1_JSON_ERR_NOMEM, "object member does not fit arena");
        l1_json_t *v = (l1_json_t *)jp_alloc(p, sizeof(*v));
        if (!v) return jp_fail(p, L1_JSON_ERR_NOMEM, "object value does not fit arena");
        rc = jp_value(p, v);
        if (rc != L1_JSON_OK) return rc;
        m->key = k;
        m->key_len = klen;
        m->value = v;
        m->next = (l1_json_member_t *)0;
        *tail = m;
        tail = &m->next;
        out->u.container.count++;

        jp_ws(p);
        int c = jp_peek(p);
        if (c == ',') { p->pos++; continue; }
        if (c == '}') { p->pos++; return L1_JSON_OK; }
        if (c < 0) return jp_fail(p, L1_JSON_ERR_UNTERM, "unterminated object");
        return jp_fail(p, L1_JSON_ERR_SYNTAX, "expected ',' or '}' in object");
    }
}

static int jp_value(jp_t *p, l1_json_t *out) {
    jp_ws(p);
    int c = jp_peek(p);
    if (c < 0) return jp_fail(p, L1_JSON_ERR_EMPTY, "unexpected end of input");

    if (c == '{' || c == '[') {
        if (p->depth >= L1_JSON_MAX_DEPTH)
            return jp_fail(p, L1_JSON_ERR_DEPTH, "nesting deeper than limit");
        p->depth++;
        int rc = (c == '{') ? jp_object(p, out) : jp_array(p, out);
        p->depth--;
        return rc;
    }
    if (c == '"') {
        const char *s = (const char *)0;
        l1_json_usize n = 0;
        int rc = jp_string(p, &s, &n);
        if (rc != L1_JSON_OK) return rc;
        out->type = L1_JSON_STRING;
        out->u.str.ptr = s;
        out->u.str.len = n;
        return L1_JSON_OK;
    }
    if (c == 't') {
        if (!jp_literal(p, "true")) return jp_fail(p, L1_JSON_ERR_SYNTAX, "bad literal");
        out->type = L1_JSON_BOOL; out->u.boolean.is_true = 1; return L1_JSON_OK;
    }
    if (c == 'f') {
        if (!jp_literal(p, "false")) return jp_fail(p, L1_JSON_ERR_SYNTAX, "bad literal");
        out->type = L1_JSON_BOOL; out->u.boolean.is_true = 0; return L1_JSON_OK;
    }
    if (c == 'n') {
        if (!jp_literal(p, "null")) return jp_fail(p, L1_JSON_ERR_SYNTAX, "bad literal");
        out->type = L1_JSON_NULL; return L1_JSON_OK;
    }
    if (c == '-' || (c >= '0' && c <= '9'))
        return jp_number(p, out);

    return jp_fail(p, L1_JSON_ERR_SYNTAX, "unexpected character");
}

/* ------------------------------------------------------------------ */
/* public entry points                                                 */
/* ------------------------------------------------------------------ */

static int do_parse(const char *text, l1_json_usize len, l1_json_t *doc,
                    char *arena, l1_json_usize arena_len,
                    char *err, l1_json_usize err_len) {
    if (!text || !doc || !arena || arena_len < 64) {
        j_put("invalid argument", (const char *)0, 0, 0, err, err_len);
        return L1_JSON_ERR_ARG;
    }
    jp_t p;
    p.s = text;
    p.len = len;
    p.pos = 0;
    p.arena = arena;
    p.arena_len = arena_len;
    p.up = 0;
    p.down = arena_len;
    p.err = err;
    p.err_len = err_len;
    p.depth = 0;
    if (err && err_len) err[0] = 0;

    /* empty / whitespace-only input is a distinct, useful diagnosis */
    jp_ws(&p);
    if (p.pos >= p.len) {
        j_put("empty document", (const char *)0, 0, 0, err, err_len);
        return L1_JSON_ERR_EMPTY;
    }

    j_memzero(doc, sizeof(*doc));
    int rc = jp_value(&p, doc);
    if (rc != L1_JSON_OK) return rc;

    /* one top-level value only: trailing non-whitespace is an error */
    jp_ws(&p);
    if (p.pos < p.len) {
        j_put("trailing data after value at offset ",
              (const char *)0, (unsigned long)p.pos, 0, err, err_len);
        return L1_JSON_ERR_TRAILING;
    }
    return L1_JSON_OK;
}

int l1_json_parse(const char *text, l1_json_usize len,
                  l1_json_t *doc, char *arena, l1_json_usize arena_len,
                  char *err, l1_json_usize err_len) {
    return do_parse(text, len, doc, arena, arena_len, err, err_len);
}

int l1_json_parse_str(const char *text, l1_json_t *doc,
                      char *arena, l1_json_usize arena_len,
                      char *err, l1_json_usize err_len) {
    return do_parse(text, j_strlen(text), doc, arena, arena_len, err, err_len);
}
/* ------------------------------------------------------------------ */
/* accessors                                                           */
/* ------------------------------------------------------------------ */

const char *l1_json_type_name(const l1_json_t *v) {
    if (!v) return "none";
    switch (v->type) {
    case L1_JSON_NULL:   return "null";
    case L1_JSON_BOOL:   return "boolean";
    case L1_JSON_NUMBER: return "number";
    case L1_JSON_STRING: return "string";
    case L1_JSON_ARRAY:  return "array";
    case L1_JSON_OBJECT: return "object";
    }
    return "unknown";
}

const char *l1_json_strerror(int rc) {
    switch (rc) {
    case L1_JSON_OK:           return "ok";
    case L1_JSON_ERR_SYNTAX:   return "syntax error";
    case L1_JSON_ERR_UNTERM:   return "unterminated string or container";
    case L1_JSON_ERR_ESCAPE:   return "bad escape sequence";
    case L1_JSON_ERR_NUMBER:   return "malformed number";
    case L1_JSON_ERR_DEPTH:    return "nesting too deep";
    case L1_JSON_ERR_NOMEM:    return "arena exhausted";
    case L1_JSON_ERR_TRAILING: return "trailing data after value";
    case L1_JSON_ERR_ARG:      return "invalid argument";
    case L1_JSON_ERR_EMPTY:    return "empty document";
    }
    return "unknown error";
}

const l1_json_t *l1_json_object_get(const l1_json_t *obj, const char *key) {
    if (!obj || obj->type != L1_JSON_OBJECT || !key) return (const l1_json_t *)0;
    l1_json_usize klen = j_strlen(key);
    for (const l1_json_member_t *m = obj->u.container.head; m; m = m->next) {
        /* key_len is authoritative; a key containing \u0000 still matches
         * correctly because we compare by length, not by strcmp */
        if (m->key_len == klen && j_streq_n(m->key, klen, key)) return m->value;
    }
    return (const l1_json_t *)0;
}

const l1_json_t *l1_json_array_get(const l1_json_t *arr, l1_json_usize idx) {
    if (!arr || arr->type != L1_JSON_ARRAY) return (const l1_json_t *)0;
    const l1_json_member_t *m = arr->u.container.head;
    while (m && idx > 0) { m = m->next; idx--; }
    return m ? m->value : (const l1_json_t *)0;
}

const char *l1_json_str(const l1_json_t *v, const char *dflt) {
    if (v && v->type == L1_JSON_STRING) return v->u.str.ptr;
    return dflt;
}

long long l1_json_int(const l1_json_t *v, long long dflt) {
    if (v && v->type == L1_JSON_NUMBER) {
        long long m = v->u.number.ll;
        return v->u.number.neg ? -m : m;
    }
    return dflt;
}

int l1_json_num_is_int(const l1_json_t *v) {
    return (v && v->type == L1_JSON_NUMBER) ? v->u.number.is_int : 0;
}

long long l1_json_num_ll(const l1_json_t *v, long long dflt) {
    if (!v || v->type != L1_JSON_NUMBER) return dflt;
    return v->u.number.neg ? -v->u.number.ll : v->u.number.ll;
}

long long l1_json_num_frac(const l1_json_t *v) {
    if (!v || v->type != L1_JSON_NUMBER) return 0;
    return v->u.number.frac6;
}

int l1_json_num_exp(const l1_json_t *v) {
    if (!v || v->type != L1_JSON_NUMBER) return 0;
    return v->u.number.exp10;
}

int l1_json_bool(const l1_json_t *v, int dflt) {
    if (v && v->type == L1_JSON_BOOL) return v->u.boolean.is_true;
    return dflt;
}

l1_json_usize l1_json_array_len(const l1_json_t *arr) {
    if (arr && arr->type == L1_JSON_ARRAY) return arr->u.container.count;
    return 0;
}

l1_json_usize l1_json_object_len(const l1_json_t *obj) {
    if (obj && obj->type == L1_JSON_OBJECT) return obj->u.container.count;
    return 0;
}

const l1_json_member_t *l1_json_first(const l1_json_t *container) {
    if (!container) return (const l1_json_member_t *)0;
    if (container->type != L1_JSON_OBJECT && container->type != L1_JSON_ARRAY)
        return (const l1_json_member_t *)0;
    return container->u.container.head;
}

const l1_json_member_t *l1_json_next(const l1_json_member_t *m) {
    return m ? m->next : (const l1_json_member_t *)0;
}

/* ------------------------------------------------------------------ */
/* serialisation                                                       */
/* ------------------------------------------------------------------ */

typedef struct {
    char         *out;
    l1_json_usize cap;
    l1_json_usize n;
    int           overflow;
} wr_t;

static void w_ch(wr_t *w, char c) {
    if (w->n + 1 >= w->cap) { w->overflow = 1; return; }
    w->out[w->n++] = c;
}

static void w_str(wr_t *w, const char *s) {
    if (!s) return;
    while (*s) { w_ch(w, *s); s++; }
}

static void w_uint(wr_t *w, unsigned long v) {
    char tmp[24]; int t = 0;
    if (v == 0) tmp[t++] = '0';
    while (v > 0 && t < (int)sizeof(tmp)) { tmp[t++] = (char)('0' + (v % 10)); v /= 10; }
    while (t > 0) w_ch(w, tmp[--t]);
}

static void w_escaped(wr_t *w, const char *s, l1_json_usize len) {
    for (l1_json_usize i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        switch (c) {
        case '"':  w_ch(w, '\\'); w_ch(w, '"');  break;
        case '\\': w_ch(w, '\\'); w_ch(w, '\\'); break;
        case '\b': w_ch(w, '\\'); w_ch(w, 'b');  break;
        case '\f': w_ch(w, '\\'); w_ch(w, 'f');  break;
        case '\n': w_ch(w, '\\'); w_ch(w, 'n');  break;
        case '\r': w_ch(w, '\\'); w_ch(w, 'r');  break;
        case '\t': w_ch(w, '\\'); w_ch(w, 't');  break;
        default:
            if (c < 0x20) {
                static const char hex[] = "0123456789abcdef";
                w_ch(w, '\\'); w_ch(w, 'u'); w_ch(w, '0'); w_ch(w, '0');
                w_ch(w, hex[(c >> 4) & 0xF]); w_ch(w, hex[c & 0xF]);
            } else {
                w_ch(w, (char)c);
            }
        }
    }
}

static void w_value(wr_t *w, const l1_json_t *v);

static void w_container(wr_t *w, const l1_json_t *v) {
    int is_obj = (v->type == L1_JSON_OBJECT);
    w_ch(w, is_obj ? '{' : '[');
    const l1_json_member_t *m = v->u.container.head;
    int first = 1;
    for (; m; m = m->next) {
        if (!first) w_ch(w, ',');
        first = 0;
        if (is_obj) {
            w_ch(w, '"');
            w_escaped(w, m->key, m->key_len);
            w_ch(w, '"'); w_ch(w, ':');
        }
        w_value(w, m->value);
    }
    w_ch(w, is_obj ? '}' : ']');
}

static void w_value(wr_t *w, const l1_json_t *v) {
    if (!v) { w_str(w, "null"); return; }
    switch (v->type) {
    case L1_JSON_NULL: w_str(w, "null"); break;
    case L1_JSON_BOOL: w_str(w, v->u.boolean.is_true ? "true" : "false"); break;
    case L1_JSON_NUMBER: {
        if (v->u.number.neg) w_ch(w, '-');
        w_uint(w, (unsigned long)v->u.number.ll);
        if (v->u.number.frac6 > 0) {
            /* emit exactly 6 fractional digits, then trim trailing zeros so
             * "12.34" round-trips as "12.34" rather than "12.340000" */
            char fd[8];
            long long f = v->u.number.frac6;
            for (int i = 5; i >= 0; i--) { fd[i] = (char)('0' + (f % 10)); f /= 10; }
            int end = 6;
            while (end > 0 && fd[end - 1] == '0') end--;
            if (end > 0) {
                w_ch(w, '.');
                for (int i = 0; i < end; i++) w_ch(w, fd[i]);
            }
        }
        if (v->u.number.exp10 != 0) {
            w_ch(w, 'e');
            int e = v->u.number.exp10;
            if (e < 0) { w_ch(w, '-'); e = -e; }
            w_uint(w, (unsigned long)e);
        }
        break;
    }
    case L1_JSON_STRING:
        w_ch(w, '"'); w_escaped(w, v->u.str.ptr, v->u.str.len); w_ch(w, '"');
        break;
    case L1_JSON_ARRAY:
    case L1_JSON_OBJECT:
        w_container(w, v);
        break;
    }
}

int l1_json_write(const l1_json_t *v, char *out, l1_json_usize out_len) {
    if (!out || out_len == 0) return L1_JSON_ERR_ARG;
    wr_t w;
    w.out = out; w.cap = out_len; w.n = 0; w.overflow = 0;
    w_value(&w, v);
    if (w.overflow) { out[0] = 0; return L1_JSON_ERR_NOMEM; }
    out[w.n] = 0;
    return (int)w.n;
}
