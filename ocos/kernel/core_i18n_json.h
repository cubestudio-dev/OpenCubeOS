/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS 3.0.0-WP-i18n-rebase-and-json-tool
 *
 * core_i18n_json.h - the kernel-side view of the same complete JSON
 * parser that ring-3 apps get as l1_json.h.
 *
 * DESIGN
 * ======
 * This is a real RFC 8259 parser, not a "find the key" string scraper.
 * The whole document is tokenised and built into a DOM tree, so ANY legal
 * JSON shape parses: nested objects and arrays to arbitrary depth, all
 * six value types, every escape sequence (\", \\, \/, \b, \f, \n, \r,
 * \t, \uXXXX including UTF-16 surrogate pairs), exponent numbers, and
 * whitespace in all legal positions.
 *
 * Two properties drove the design:
 *
 *  1. NO HEAP. Ring-3 apps here have no malloc - their BSS is mapped per
 *     exec and freed on exit. So the caller supplies the arena:
 *         static l1_json_t j;
 *         static char arena[12288];
 *     The parser never allocates; when the arena runs out it reports
 *     L1_JSON_ERR_NOMEM and the document is simply refused. That makes a
 *     hostile or oversized language file a clean failure instead of a
 *     crash, which is what a parser reading files off a disk needs.
 *
 *  2. HONEST ERRORS. Every failure carries an offset into the source and
 *     a category (unexpected char, unterminated string, bad escape, bad
 *     number, depth limit, trailing garbage...). A caller can say
 *     "line 3, column 17: expected ':'" instead of "parse failed".
 *
 * The tree is arena-allocated and immutable. Strings are NUL-terminated
 * AND carry their byte length, because JSON strings may legally contain
 * \u0000 - a C string cannot represent that, so the length is
 * authoritative and the terminator is a convenience.
 *
 * DEPTH: nesting is bounded by L1_JSON_MAX_DEPTH (default 32) rather than
 * by the arena alone, so a deeply nested document cannot exhaust the stack
 * via recursion. The limit is checked on the way down and reported as
 * L1_JSON_ERR_DEPTH.
 *
 * USAGE
 * =====
 *      l1_json_t  doc;
 *      char       err[128];
 *      static char arena[L1_JSON_ARENA_DEFAULT];
 *      int rc = l1_json_parse(text, len, &doc, arena, sizeof arena,
 *                             err, sizeof err);
 *      if (rc != L1_JSON_OK) { ...err has the reason + offset... }
 *
 *      const l1_json_t *v = l1_json_object_get(&doc, "name");
 *      if (v && v->type == L1_JSON_STRING)
 *              printf("%s (%u bytes)\n", v->u.str.ptr, v->u.str.len);
 *
 * Every accessor tolerates a NULL or wrong-type node by returning NULL/0,
 * so callers do not need to type-check before every lookup (they do need
 * to when the distinction matters).
 */
#ifndef OC_CORE_I18N_JSON_H
#define OC_CORE_I18N_JSON_H

#include "types.h"

/* Kernel build: the integer spellings come from types.h. `usize` is the
 * same width the L1 header's l1_json_usize uses, so one implementation can
 * be read with either vocabulary. */
typedef usize          l1_json_usize;
typedef long           l1_json_ssize;

/* ---- limits ------------------------------------------------------- */
#define L1_JSON_MAX_DEPTH        32
#define L1_JSON_ARENA_DEFAULT    8192

/* ---- result codes -------------------------------------------------- */
enum {
    L1_JSON_OK             = 0,
    L1_JSON_ERR_SYNTAX     = -1,   /* unexpected character / structure   */
    L1_JSON_ERR_UNTERM     = -2,   /* unterminated string or structure   */
    L1_JSON_ERR_ESCAPE     = -3,   /* invalid \x escape or bad \uXXXX    */
    L1_JSON_ERR_NUMBER     = -4,   /* malformed number                   */
    L1_JSON_ERR_DEPTH      = -5,   /* nesting deeper than MAX_DEPTH      */
    L1_JSON_ERR_NOMEM      = -6,   /* arena exhausted                    */
    L1_JSON_ERR_TRAILING   = -7,   /* junk after the top-level value     */
    L1_JSON_ERR_ARG        = -8,   /* NULL/invalid argument              */
    L1_JSON_ERR_EMPTY      = -9,   /* empty or whitespace-only input     */
};

/* ---- value types ---------------------------------------------------- */
typedef enum {
    L1_JSON_NULL = 0,
    L1_JSON_BOOL,
    L1_JSON_NUMBER,
    L1_JSON_STRING,
    L1_JSON_ARRAY,
    L1_JSON_OBJECT
} l1_json_type_t;

struct l1_json;
typedef struct l1_json l1_json_t;

/* One key/value pair of an object, and one slot of an array. Both use the
 * same link-list node so the tree is one struct type. */
typedef struct l1_json_member {
    const char          *key;      /* NUL-terminated; NULL in arrays    */
    l1_json_usize        key_len;  /* authoritative length              */
    l1_json_t           *value;
    struct l1_json_member *next;
} l1_json_member_t;

/* A parsed JSON value. The union holds the payload per type. */
struct l1_json {
    l1_json_type_t  type;

    union {
        struct {
            int     is_true;       /* 1 = true, 0 = false           */
        } boolean;

        struct {
            int       is_int;      /* 1 when the literal had no '.' and no
                                    * exponent, i.e. an exact integer      */
            int       neg;         /* sign of the literal                  */
            long long ll;          /* magnitude's integer part (unsigned-
                                    * magnitude convention: always >= 0,
                                    * apply `neg` for the signed value)     */
            long long frac6;       /* fractional part scaled by 1e6
                                    * ("12.34" -> 340000)                   */
            int       exp10;       /* the decimal exponent as written, sign
                                    * included: "1e10" -> 10, "2.5e-3" -> -3 */
        } number;

        struct {
            const char    *ptr;    /* decoded bytes, NUL-terminated  */
            l1_json_usize  len;    /* decoded byte length (authoritative) */
        } str;

        struct {
            l1_json_member_t *head;
            l1_json_usize     count;
        } container;               /* array or object                */
    } u;
};

/* ---- parsing -------------------------------------------------------- */

/* Parse `len` bytes of `text` as one JSON document.
 *  doc       - output root (may be on the stack)
 *  arena     - caller-supplied scratch space for the tree and strings
 *  arena_len - its size in bytes
 *  err       - optional; on failure receives a human-readable reason
 *              including the byte offset
 * Returns L1_JSON_OK or one of the negative codes above. */
int l1_json_parse(const char *text, l1_json_usize len,
                  l1_json_t *doc, char *arena, l1_json_usize arena_len,
                  char *err, l1_json_usize err_len);

/* Convenience for NUL-terminated input (length computed with an internal
 * loop, so it still works freestanding). */
int l1_json_parse_str(const char *text, l1_json_t *doc,
                      char *arena, l1_json_usize arena_len,
                      char *err, l1_json_usize err_len);

/* ---- accessors (all NULL-safe, all type-checked) -------------------- */

/* Object lookup by key. Returns NULL when `obj` is not an object, the key
 * is absent, or arguments are NULL. First match wins (duplicate keys are
 * legal JSON; RFC 8259 leaves the behaviour to the implementation and we
 * keep the first, which is what most parsers do). */
const l1_json_t *l1_json_object_get(const l1_json_t *obj, const char *key);

/* Array element by 0-based index. NULL when out of range or not an array. */
const l1_json_t *l1_json_array_get(const l1_json_t *arr, l1_json_usize idx);

/* Typed accessors with defaults: get the value or the default. */
const char *l1_json_str (const l1_json_t *v, const char *dflt);
long long   l1_json_int (const l1_json_t *v, long long dflt);
int         l1_json_bool(const l1_json_t *v, int dflt);

/* NUMBERS WITHOUT A FLOATING-POINT ABI.
 *
 * The L1 build uses -mno-sse, which forbids returning a `double` in a
 * register (GCC: "SSE register return with SSE disabled"), so a normal
 * `double l1_json_num(...)` cannot exist in this environment. Rather than
 * force every caller to juggle a static, the number is exposed as exact
 * integer halves - which is also what this OS actually reads out of JSON
 * (build ids, sizes, counts, ports):
 *
 *   field            "12.34"        "1e10"          "-7"
 *   is_int           0              0               1
 *   neg              0              0               1
 *   ll               12             1               7
 *   frac6            340000         0               0
 *   exp10            0              10              0
 *
 * The value is  (-1)^neg x (ll + frac6/1e6) x 10^exp10, so nothing is lost
 * to binary floating point: a language file carrying "1e10" reconstructs
 * exactly, and an exact integer stays exact.
 *
 * Accessors:
 *   l1_json_num_is_int(v)   - 1 when the literal was a plain integer
 *   l1_json_num_ll(v,dflt)  - the signed integer value when is_int
 *   l1_json_num_frac(v)     - the fractional part x 1e6
 *   l1_json_num_exp(v)      - the decimal exponent as written
 */
int       l1_json_num_is_int(const l1_json_t *v);
long long l1_json_num_ll  (const l1_json_t *v, long long dflt);
long long l1_json_num_frac(const l1_json_t *v);
int       l1_json_num_exp (const l1_json_t *v);

/* Container sizes (0 for non-containers). */
l1_json_usize l1_json_array_len (const l1_json_t *arr);
l1_json_usize l1_json_object_len(const l1_json_t *obj);

/* Iteration: pass NULL to start; returns the next member or NULL at end.
 * Members of an array have key == NULL. */
const l1_json_member_t *l1_json_first (const l1_json_t *container);
const l1_json_member_t *l1_json_next  (const l1_json_member_t *m);

/* Type name for diagnostics ("object", "string", ...). */
const char *l1_json_type_name(const l1_json_t *v);

/* Error code to text (without the offset). */
const char *l1_json_strerror(int rc);

/* ---- serialisation (for json-tool round-trip testing) ---------------- */

/* Emit `v` as compact JSON into `out` (NUL-terminated). Returns the number
 * of bytes written excluding the terminator, or a negative code when the
 * buffer is too small (L1_JSON_ERR_NOMEM). Re-escaping is complete: the
 * output of this function re-parses to an equal tree. */
int l1_json_write(const l1_json_t *v, char *out, l1_json_usize out_len);

#endif /* OC_CORE_I18N_JSON_H */
