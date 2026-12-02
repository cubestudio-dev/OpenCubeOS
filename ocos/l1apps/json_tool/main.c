/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS 3.0.0-WP-i18n-rebase-and-json-tool
 *
 * json-tool - parse, query and self-test JSON from the shell.
 *
 *   json-tool <file>              parse a file and summarise its structure
 *   json-tool -e '<text>'         parse inline text
 * * json-tool -q <file> <path>    print one value by dotted path
 *   json-tool -w <file>           parse then re-serialise (round-trip)
 *   json-tool --selftest          run the built-in conformance suite
 *
 * The self-test is the interesting part: it does not just parse one happy
 * document, it walks a matrix of RFC 8259 cases - nesting, arrays, every
 * escape, surrogate pairs, exponents, all the malformed shapes that must be
 * REJECTED - and it checks the rejections actually happen. A parser that
 * accepts everything would fail this suite.
 *
 * Freestanding: no libc, no malloc (BSS arena), output through the L1
 * syscall wrappers. All user-facing text goes through tr_().
 */
#include "l1_api_syscall.h"
#include "l1_json.h"

/* ------------------------------------------------------------------ */
/* output helpers                                                      */
/* ------------------------------------------------------------------ */

static void out_num(long long v) {
    char b[24];
    int n = 0;
    if (v < 0) { putc_('-'); v = -v; }
    if (v == 0) b[n++] = '0';
    while (v > 0 && n < (int)sizeof(b)) { b[n++] = (char)('0' + (v % 10)); v /= 10; }
    while (n > 0) putc_(b[--n]);
}

static void out_usize(l1_json_usize v) { out_num((long long)v); }

/* read a whole file into buf; returns bytes read or negative */
static long read_file(const char *path, char *buf, long cap) {
    long fd = sys_open(path, 0);
    if (fd < 0) return -1;
    long total = 0;
    for (;;) {
        long n = sys_read(fd, buf + total, cap - 1 - total);
        if (n <= 0) break;
        total += n;
        if (total >= cap - 1) break;
    }
    sys_close(fd);
    buf[total] = 0;
    return total;
}

/* ------------------------------------------------------------------ */
/* arena (BSS - mapped per exec, freed on exit)                        */
/* ------------------------------------------------------------------ */

#define ARENA_SZ 16384
static char g_arena[ARENA_SZ];
static char g_text[24576];
static char g_ser[24576];
static l1_json_t g_doc;

/* ------------------------------------------------------------------ */
/* structure summary + tree walk                                       */
/* ------------------------------------------------------------------ */

static int g_max_depth;

static void walk(const l1_json_t *v, int depth, int show) {
    if (depth > g_max_depth) g_max_depth = depth;
    if (show) {
        for (int i = 0; i < depth; i++) puts_("  ");
        puts_(l1_json_type_name(v));
        if (v->type == L1_JSON_STRING) {
            puts_(" \"");
            puts_(v->u.str.ptr);
            puts_("\"");
        } else if (v->type == L1_JSON_NUMBER && v->u.number.is_int) {
            puts_(" ");
            out_num(l1_json_int(v, 0));
        } else if (v->type == L1_JSON_BOOL) {
            puts_(v->u.boolean.is_true ? " true" : " false");
        } else if (v->type == L1_JSON_ARRAY) {
            puts_(" [");
            out_usize(l1_json_array_len(v));
            puts_("]");
        } else if (v->type == L1_JSON_OBJECT) {
            puts_(" {");
            out_usize(l1_json_object_len(v));
            puts_("}");
        }
        putc_('\n');
    }
    if (v->type == L1_JSON_OBJECT || v->type == L1_JSON_ARRAY) {
        for (const l1_json_member_t *m = l1_json_first(v); m; m = l1_json_next(m)) {
            if (show && m->key) {
                for (int i = 0; i < depth + 1; i++) puts_("  ");
                puts_(m->key);
                puts_(":\n");
            }
            walk(m->value, depth + 1, show);
        }
    }
}

/* count nodes of each type */
static void count_types(const l1_json_t *v, l1_json_usize *objs,
                        l1_json_usize *arrs, l1_json_usize *strs,
                        l1_json_usize *nums, l1_json_usize *booln,
                        l1_json_usize *nulls) {
    switch (v->type) {
    case L1_JSON_OBJECT: (*objs)++; break;
    case L1_JSON_ARRAY:  (*arrs)++; break;
    case L1_JSON_STRING: (*strs)++; break;
    case L1_JSON_NUMBER: (*nums)++; break;
    case L1_JSON_BOOL:   (*booln)++; break;
    case L1_JSON_NULL:   (*nulls)++; break;
    }
    if (v->type == L1_JSON_OBJECT || v->type == L1_JSON_ARRAY)
        for (const l1_json_member_t *m = l1_json_first(v); m; m = l1_json_next(m))
            count_types(m->value, objs, arrs, strs, nums, booln, nulls);
}

/* dotted-path lookup: a.b.0.c  (numeric segment = array index) */
static const l1_json_t *path_get(const l1_json_t *v, const char *path) {
    const l1_json_t *cur = v;
    char seg[128];
    const char *p = path;
    while (*p && cur) {
        int n = 0;
        while (*p && *p != '.' && n < (int)sizeof(seg) - 1) seg[n++] = *p++;
        seg[n] = 0;
        if (*p == '.') p++;
        if (!seg[0]) continue;
        int all_digits = 1;
        for (int i = 0; i < n; i++)
            if (seg[i] < '0' || seg[i] > '9') { all_digits = 0; break; }
        if (all_digits && cur->type == L1_JSON_ARRAY) {
            l1_json_usize idx = 0;
            for (int i = 0; i < n; i++) idx = idx * 10 + (l1_json_usize)(seg[i] - '0');
            cur = l1_json_array_get(cur, idx);
        } else {
            cur = l1_json_object_get(cur, seg);
        }
    }
    return cur;
}

/* ------------------------------------------------------------------ */
/* self-test suite                                                     */
/* ------------------------------------------------------------------ */

static int g_pass, g_fail;

static void t_report(const char *name, int ok) {
    if (ok) { g_pass++; puts_(tr_("json_test_pass")); }
    else    { g_fail++; puts_(tr_("json_test_fail")); }
    puts_("  ");
    puts_(name);
    putc_('\n');
}

/* expect a document to parse; optionally check one field */
static void t_ok(const char *name, const char *text) {
    char err[128];
    int rc = l1_json_parse_str(text, &g_doc, g_arena, ARENA_SZ, err, sizeof err);
    t_report(name, rc == L1_JSON_OK);
    if (rc != L1_JSON_OK) { puts_("      "); puts_(err); putc_('\n'); }
}

/* expect a document to be REJECTED with a specific code */
static void t_fail(const char *name, const char *text, int want) {
    char err[128];
    int rc = l1_json_parse_str(text, &g_doc, g_arena, ARENA_SZ, err, sizeof err);
    int ok = (rc == want || (want == L1_JSON_ERR_SYNTAX &&
                             rc >= L1_JSON_ERR_SYNTAX && rc <= L1_JSON_ERR_EMPTY &&
                             rc != L1_JSON_OK));
    /* for the strict cases require the exact code */
    if (want != L1_JSON_ERR_SYNTAX) ok = (rc == want);
    t_report(name, ok && rc != L1_JSON_OK);
    if (!ok) {
        puts_("      got "); out_num(rc); puts_(" want "); out_num(want);
        puts_(" ("); puts_(l1_json_strerror(rc)); puts_(")\n");
    }
}

static int check_str_field(const char *text, const char *key, const char *want) {
    char err[128];
    if (l1_json_parse_str(text, &g_doc, g_arena, ARENA_SZ, err, sizeof err) != L1_JSON_OK)
        return 0;
    const char *got = l1_json_str(l1_json_object_get(&g_doc, key), 0);
    if (!got || !want) return got == want;
    while (*got && *want && *got == *want) { got++; want++; }
    return *got == 0 && *want == 0;
}

static int check_int_field(const char *text, const char *key, long long want) {
    char err[128];
    if (l1_json_parse_str(text, &g_doc, g_arena, ARENA_SZ, err, sizeof err) != L1_JSON_OK)
        return 0;
    return l1_json_int(l1_json_object_get(&g_doc, key), -999999) == want;
}

static void selftest(void) {
    g_pass = g_fail = 0;

    puts_(tr_("json_selftest_head"));
    putc_('\n');

    /* ---- valid documents ---------------------------------------- */
    t_ok("empty object", "{}");
    t_ok("empty array", "[]");
    t_ok("null", "null");
    t_ok("true", "true");
    t_ok("false", "false");
    t_ok("integer", "42");
    t_ok("negative integer", "-17");
    t_ok("zero", "0");
    t_ok("float", "3.25");
    t_ok("negative float", "-0.5");
    t_ok("exponent", "1e10");
    t_ok("exponent negative", "2.5e-3");
    t_ok("exponent plus", "1E+5");
    t_ok("string", "\"hello\"");
    t_ok("string escapes", "\"a\\nb\\tc\\\"d\\\\e\\/f\"");
    t_ok("string control escapes", "\"\\b\\f\\r\"");
    t_ok("unicode escape", "\"\\u0041\"");
    t_ok("unicode BMP", "\"\\u4E2D\\u6587\"");
    t_ok("unicode surrogate pair", "\"\\uD83D\\uDE00\"");
    t_ok("nested object", "{\"a\":{\"b\":{\"c\":1}}}");
    t_ok("nested array", "[[1,2],[3,[4,5]]]");
    t_ok("mixed nesting", "{\"a\":[1,{\"b\":[true,null,\"x\"]}]}");
    t_ok("whitespace everywhere", "  {  \"a\"  :  [ 1 , 2 ]  }  ");
    t_ok("array of objects", "[{\"a\":1},{\"b\":2}]");
    t_ok("deep 20 levels", "[[[[[[[[[[[[[[[[[[[[1]]]]]]]]]]]]]]]]]]]]");
    t_ok("language file shape",
         "{\"name\":\"English\",\"code\":\"en\",\"strings\":{\"hello\":\"Hello\"}}");

    /* ---- field values ------------------------------------------- */
    t_report("field: string value",
             check_str_field("{\"k\":\"v\"}", "k", "v"));
    t_report("field: escaped newline",
             check_str_field("{\"k\":\"a\\nb\"}", "k", "a\nb"));
    t_report("field: unicode A",
             check_str_field("{\"k\":\"\\u0041\"}", "k", "A"));
    t_report("field: int value",
             check_int_field("{\"k\":123}", "k", 123));
    t_report("field: negative int",
             check_int_field("{\"k\":-456}", "k", -456));

    /* ---- things that MUST be rejected --------------------------- */
    t_fail("reject: empty input", "", L1_JSON_ERR_EMPTY);
    t_fail("reject: whitespace only", "   ", L1_JSON_ERR_EMPTY);
    t_fail("reject: bare word", "hello", L1_JSON_ERR_SYNTAX);
    t_fail("reject: single quotes", "{'a':1}", L1_JSON_ERR_SYNTAX);
    t_fail("reject: trailing comma obj", "{\"a\":1,}", L1_JSON_ERR_SYNTAX);
    t_fail("reject: trailing comma arr", "[1,]", L1_JSON_ERR_SYNTAX);
    t_fail("reject: missing colon", "{\"a\" 1}", L1_JSON_ERR_SYNTAX);
    t_fail("reject: unterminated obj", "{\"a\":1", L1_JSON_ERR_UNTERM);
    t_fail("reject: unterminated arr", "[1,2", L1_JSON_ERR_UNTERM);
    t_fail("reject: unterminated string", "\"abc", L1_JSON_ERR_UNTERM);
    t_fail("reject: bad escape", "\"\\q\"", L1_JSON_ERR_ESCAPE);
    t_fail("reject: bad unicode hex", "\"\\uZZZZ\"", L1_JSON_ERR_ESCAPE);
    t_fail("reject: lone high surrogate", "\"\\uD800\"", L1_JSON_ERR_ESCAPE);
    t_fail("reject: lone low surrogate", "\"\\uDC00\"", L1_JSON_ERR_ESCAPE);
    t_fail("reject: leading zero", "0123", L1_JSON_ERR_NUMBER);
    t_fail("reject: plus prefix", "+5", L1_JSON_ERR_SYNTAX);
    t_fail("reject: bare dot", ".5", L1_JSON_ERR_SYNTAX);
    t_fail("reject: trailing dot", "5.", L1_JSON_ERR_NUMBER);
    t_fail("reject: no digits exponent", "1e", L1_JSON_ERR_NUMBER);
    t_fail("reject: trailing garbage", "{} x", L1_JSON_ERR_TRAILING);
    t_fail("reject: two values", "1 2", L1_JSON_ERR_TRAILING);
    t_fail("reject: raw control char", "\"a\nb\"", L1_JSON_ERR_SYNTAX);
    t_fail("reject: depth bomb", "[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[1]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]",
           L1_JSON_ERR_DEPTH);

    /* ---- round-trip --------------------------------------------- */
    {
        char err[128];
        const char *src = "{\"a\":[1,2,{\"b\":\"x\\ny\"}],\"c\":true,\"d\":null}";
        int rc = l1_json_parse_str(src, &g_doc, g_arena, ARENA_SZ, err, sizeof err);
        int ok = 0;
        if (rc == L1_JSON_OK) {
            int n = l1_json_write(&g_doc, g_ser, sizeof g_ser);
            if (n > 0) {
                l1_json_t again;
                static char arena2[ARENA_SZ];
                if (l1_json_parse_str(g_ser, &again, arena2, sizeof arena2,
                                      err, sizeof err) == L1_JSON_OK)
                    ok = 1;
            }
        }
        t_report("round-trip re-parses", ok);
    }

    putc_('\n');
    puts_(tr_("json_summary"));
    puts_(" ");
    out_num(g_pass);
    puts_(tr_("json_passed_of"));
    out_num(g_pass + g_fail);
    putc_('\n');

    if (g_fail == 0) puts_(tr_("json_selftest_ok"));
    else {
        puts_(tr_("json_selftest_bad"));
        putc_('\n');
    }
}

/* ------------------------------------------------------------------ */
/* main                                                                */
/* ------------------------------------------------------------------ */

int app_main(int argc, char **argv) {
    if (argc < 2) {
        puts_(tr_("json_usage"));
        return 1;
    }

    /* --selftest */
    if (strcmp_(argv[1], "--selftest") == 0) {
        selftest();
        return (g_fail == 0) ? 0 : 1;
    }

    /* -e <inline text> */
    if (strcmp_(argv[1], "-e") == 0) {
        if (argc < 3) { puts_(tr_("json_usage")); return 1; }
        char err[128];
        int rc = l1_json_parse_str(argv[2], &g_doc, g_arena, ARENA_SZ,
                                   err, sizeof err);
        if (rc != L1_JSON_OK) {
            puts_(tr_("json_parse_error"));
            puts_(": ");
            puts_(l1_json_strerror(rc));
            putc_('\n');
            return 1;
        }
        puts_(tr_("json_parsed_ok"));
        putc_('\n');
        g_max_depth = 0;
        l1_json_usize o = 0, a = 0, s = 0, n = 0, b = 0, z = 0;
        count_types(&g_doc, &o, &a, &s, &n, &b, &z);
        puts_(tr_("json_objects")); puts_(": "); out_usize(o); putc_('\n');
        puts_(tr_("json_arrays"));  puts_(": "); out_usize(a); putc_('\n');
        puts_(tr_("json_strings")); puts_(": "); out_usize(s); putc_('\n');
        puts_(tr_("json_numbers")); puts_(": "); out_usize(n); putc_('\n');
        puts_(tr_("json_bools"));   puts_(": "); out_usize(b); putc_('\n');
        puts_(tr_("json_nulls"));   puts_(": "); out_usize(z); putc_('\n');
        walk(&g_doc, 0, 1);
        return 0;
    }

    /* -q <file> <path> */
    if (strcmp_(argv[1], "-q") == 0) {
        if (argc < 4) { puts_(tr_("json_usage")); return 1; }
        long n = read_file(argv[2], g_text, sizeof g_text);
        if (n < 0) { puts_(tr_("json_cannot_open")); puts_(": "); puts_(argv[2]); putc_('\n'); return 1; }
        char err[128];
        int rc = l1_json_parse(g_text, (l1_json_usize)n, &g_doc, g_arena,
                               ARENA_SZ, err, sizeof err);
        if (rc != L1_JSON_OK) {
            puts_(tr_("json_parse_error")); puts_(": "); puts_(err); putc_('\n');
            return 1;
        }
        const l1_json_t *v = path_get(&g_doc, argv[3]);
        if (!v) { puts_(tr_("json_key_missing")); putc_('\n'); return 1; }
        if (v->type == L1_JSON_STRING) puts_(v->u.str.ptr);
        else if (v->type == L1_JSON_NUMBER) {
            if (v->u.number.is_int) out_num(l1_json_int(v, 0));
            else puts_("(float)");
        } else if (v->type == L1_JSON_BOOL) puts_(v->u.boolean.is_true ? "true" : "false");
        else if (v->type == L1_JSON_NULL) puts_("null");
        else puts_(l1_json_type_name(v));
        putc_('\n');
        return 0;
    }

    /* -w <file>: parse then re-serialise */
    if (strcmp_(argv[1], "-w") == 0) {
        if (argc < 3) { puts_(tr_("json_usage")); return 1; }
        long n = read_file(argv[2], g_text, sizeof g_text);
        if (n < 0) { puts_(tr_("json_cannot_open")); putc_('\n'); return 1; }
        char err[128];
        int rc = l1_json_parse(g_text, (l1_json_usize)n, &g_doc, g_arena,
                               ARENA_SZ, err, sizeof err);
        if (rc != L1_JSON_OK) {
            puts_(tr_("json_parse_error")); puts_(": "); puts_(err); putc_('\n');
            return 1;
        }
        int w = l1_json_write(&g_doc, g_ser, sizeof g_ser);
        if (w < 0) { puts_(tr_("json_write_error")); putc_('\n'); return 1; }
        puts_(g_ser);
        putc_('\n');
        return 0;
    }

    /* <file>: parse and print the tree */
    {
        long n = read_file(argv[1], g_text, sizeof g_text);
        if (n < 0) {
            puts_(tr_("json_cannot_open")); puts_(": "); puts_(argv[1]); putc_('\n');
            return 1;
        }
        char err[128];
        int rc = l1_json_parse(g_text, (l1_json_usize)n, &g_doc, g_arena,
                               ARENA_SZ, err, sizeof err);
        if (rc != L1_JSON_OK) {
            puts_(tr_("json_parse_error")); puts_(": ");
            puts_(l1_json_strerror(rc)); putc_('\n');
            puts_(err); putc_('\n');
            return 1;
        }
        puts_(tr_("json_parsed_ok")); putc_('\n');
        g_max_depth = 0;
        l1_json_usize o = 0, a = 0, s = 0, nn = 0, b = 0, z = 0;
        count_types(&g_doc, &o, &a, &s, &nn, &b, &z);
        puts_(tr_("json_objects")); puts_(": "); out_usize(o); putc_('\n');
        puts_(tr_("json_arrays"));  puts_(": "); out_usize(a); putc_('\n');
        puts_(tr_("json_strings")); puts_(": "); out_usize(s); putc_('\n');
        puts_(tr_("json_numbers")); puts_(": "); out_usize(nn); putc_('\n');
        puts_(tr_("json_bools"));   puts_(": "); out_usize(b); putc_('\n');
        puts_(tr_("json_nulls"));   puts_(": "); out_usize(z); putc_('\n');
        walk(&g_doc, 0, 0);
        puts_(tr_("json_depth")); puts_(": "); out_num(g_max_depth); putc_('\n');
        return 0;
    }
}
