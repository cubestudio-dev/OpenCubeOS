/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS 3.0.0-WP-i18n-rebase-and-json-tool
 *
 * core_i18n_lang.c - the dynamic language registry (see the header for the
 * contract and the design rationale).
 *
 * STRUCTURE
 * =========
 * A language image is ONE kmalloc'd block:
 *
 *   [ header | index[] | string bytes... ]
 *
 *   header  - name/code/fallback/path, key count, byte offsets
 *   index[] - one entry per key: {key_off, key_len, val_off, val_len},
 *             SORTED BY KEY so a lookup is a binary search
 *   bytes   - the decoded key and value bytes, NUL-terminated back to back
 *
 * Sorting at load time rather than on every lookup is the whole point: a
 * frame renders dozens of strings, so O(log n) per string matters.
 *
 * The JSON comes from core_i18n_json.c (the same complete parser the L1
 * json-tool exposes), so a language file may use the full JSON grammar -
 * nesting, arrays, every escape - and a malformed file is rejected whole
 * with a reason instead of half-loading.
 */
#include "core_i18n_lang.h"
#include "core_i18n_json.h"
#include "core_mm_heap.h"
#include "core_lib_string.h"
#include "core_lib_i18n.h"

/* the fs surface we read language files through */
#include "svc_fs_vfs.h"

/* The scan root. /etc is the persistent FAT32 config volume (mounted by the
 * time i18n_lang_init() runs), so a pack copied to /etc/lang survives a
 * reboot and needs no kernel reflash - which is the whole point of "add a
 * file, get a language". /lang is kept as a second candidate for images
 * that put packs at the root instead. */
#define LANG_DIR_DEFAULT "/config/lang"
#define LANG_DIR_ALT     "/lang"

/* Parse arena for one language pack. The tree keeps a member + a value
 * node per string plus the decoded key/value bytes, so a 600-string pack
 * needs well over 100 KiB. */
#define I18N_PARSE_ARENA (160 * 1024)

/* ---- one index entry ------------------------------------------------ */
typedef struct {
    u32 key_off;   /* offset into the image's byte area (from byte_base) */
    u32 key_len;
    u32 val_off;
    u32 val_len;
} i18n_idx_t;

struct i18n_lang {
    char  code[I18N_CODE_MAX];
    char  name[I18N_NAME_MAX];
    char  fallback[I18N_CODE_MAX];
    char  path[64];          /* source file, for provenance            */
    int   key_count;
    char *image;             /* the single owning allocation           */
    u32   bytes_len;         /* decoded byte area length               */
    const char *bytes;       /* image + byte_base                      */
    i18n_idx_t *index;       /* image + idx_base                       */
};

/* ---- registry state -------------------------------------------------- */
static i18n_lang_t *g_langs[I18N_MAX_LANGS];
static int          g_lang_count;
static char         g_current[I18N_CODE_MAX] = "en";
static int          g_early = 1;
static char         g_last_error[96];

/* the language the compiled-in tables answer for, always present */
static const char *DEFAULT_LANG = "en";

/* scratch for reading a language file (heap, allocated once per scan) */
/* A full-coverage pack for this kernel is ~75 KiB of JSON, so the read
 * buffer must be comfortably above that: it was 64 KiB and silently
 * TRUNCATED the file, which surfaced as "invalid JSON" on a perfectly valid
 * ru.json (the parser was right; the reader had handed it half a document). */
#define LANG_FILE_MAX (256 * 1024)

/* ------------------------------------------------------------------ */
/* small helpers                                                       */
/* ------------------------------------------------------------------ */

static u32 s_len(const char *s) {
    u32 n = 0;
    if (!s) return 0;
    while (s[n]) n++;
    return n;
}

static int s_eq(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *b) { if (*a != *b) return 0; a++; b++; }
    return *a == 0 && *b == 0;
}

static void s_copy(char *dst, u32 cap, const char *src) {
    u32 i = 0;
    if (!dst || cap == 0) return;
    if (src) { while (src[i] && i + 1 < cap) { dst[i] = src[i]; i++; } }
    dst[i] = 0;
}

static void set_error(const char *what, const char *detail) {
    u32 n = 0;
    if (what) while (what[n] && n + 1 < sizeof(g_last_error)) { g_last_error[n] = what[n]; n++; }
    if (detail) {
        if (n + 2 < sizeof(g_last_error)) { g_last_error[n++] = ':'; g_last_error[n++] = ' '; }
        u32 i = 0;
        while (detail[i] && n + 1 < sizeof(g_last_error)) g_last_error[n++] = detail[i++];
    }
    g_last_error[n] = 0;
}

/* ------------------------------------------------------------------ */
/* language image construction                                         */
/* ------------------------------------------------------------------ */

/* Build one language from parsed JSON. Returns NULL on any problem and sets
 * g_last_error. `path` is recorded for provenance. */
static i18n_lang_t *lang_from_json(const l1_json_t *root, const char *path) {
    if (!root || root->type != L1_JSON_OBJECT) {
        set_error("not a JSON object", path);
        return (i18n_lang_t *)0;
    }

    const l1_json_t *jn = l1_json_object_get(root, "name");
    const l1_json_t *jc = l1_json_object_get(root, "code");
    const l1_json_t *jf = l1_json_object_get(root, "fallback");
    const l1_json_t *js = l1_json_object_get(root, "strings");

    if (!jc || jc->type != L1_JSON_STRING || jc->u.str.len == 0) {
        set_error("missing \"code\"", path);
        return (i18n_lang_t *)0;
    }
    if (jc->u.str.len >= I18N_CODE_MAX) {
        set_error("\"code\" too long", path);
        return (i18n_lang_t *)0;
    }
    if (!js || js->type != L1_JSON_OBJECT) {
        set_error("missing \"strings\" object", path);
        return (i18n_lang_t *)0;
    }
    if (js->u.container.count == 0) {
        set_error("\"strings\" is empty", path);
        return (i18n_lang_t *)0;
    }
    if (js->u.container.count > I18N_MAX_KEYS) {
        set_error("too many strings", path);
        return (i18n_lang_t *)0;
    }

    /* ---- pass 1: total decoded byte size ---------------------------- */
    u32 total = 0;
    u32 nkeys = 0;
    for (const l1_json_member_t *m = l1_json_first(js); m; m = l1_json_next(m)) {
        /* values must be strings; a nested object under "strings" is a
         * structural mistake in a language file, refuse it loudly */
        if (!m->value || m->value->type != L1_JSON_STRING) {
            set_error("non-string value in \"strings\"", m->key);
            return (i18n_lang_t *)0;
        }
        total += m->key_len + 1 + m->value->u.str.len + 1;
        nkeys++;
    }
    if (total > I18N_MAX_IMAGE_BYTES) {
        set_error("string table too large", path);
        return (i18n_lang_t *)0;
    }

    /* ---- allocate the single image --------------------------------- */
    u32 idx_bytes = nkeys * (u32)sizeof(i18n_idx_t);
    u32 hdr       = (u32)sizeof(i18n_lang_t);
    u32 total_alloc = hdr + idx_bytes + total;
    char *blk = (char *)kmalloc(total_alloc);
    if (!blk) {
        set_error("out of memory", path);
        return (i18n_lang_t *)0;
    }
    memset(blk, 0, total_alloc);

    i18n_lang_t *L = (i18n_lang_t *)blk;
    L->index = (i18n_idx_t *)(blk + hdr);
    L->bytes = blk + hdr + idx_bytes;
    L->image = blk;
    L->bytes_len = total;
    L->key_count = (int)nkeys;

    s_copy(L->code, sizeof L->code, jc->u.str.ptr);
    s_copy(L->name, sizeof L->name,
           (jn && jn->type == L1_JSON_STRING) ? jn->u.str.ptr : jc->u.str.ptr);
    s_copy(L->fallback, sizeof L->fallback,
           (jf && jf->type == L1_JSON_STRING) ? jf->u.str.ptr : DEFAULT_LANG);
    s_copy(L->path, sizeof L->path, path);

    /* ---- pass 2: copy the bytes, fill the index --------------------- */
    char *bp = (char *)L->bytes;   /* write cursor */
    u32 off = 0;
    u32 k = 0;
    for (const l1_json_member_t *m = l1_json_first(js); m; m = l1_json_next(m)) {
        i18n_idx_t *e = &L->index[k++];
        e->key_off = off;
        e->key_len = m->key_len;
        memcpy(bp + off, m->key, m->key_len);
        off += m->key_len;
        bp[off++] = 0;                     /* NUL terminator */
        e->val_off = off;
        e->val_len = (u32)m->value->u.str.len;
        memcpy(bp + off, m->value->u.str.ptr, m->value->u.str.len);
        off += m->value->u.str.len;
        bp[off++] = 0;
    }

    /* ---- sort the index by key (insertion sort: n <= 512 at load time,
     * and it is stable + allocation-free, which matters in a kernel) --- */
    for (u32 i = 1; i < nkeys; i++) {
        i18n_idx_t tmp = L->index[i];
        const char *tk = L->bytes + tmp.key_off;
        u32 j = i;
        while (j > 0) {
            const char *pk = L->bytes + L->index[j - 1].key_off;
            /* compare tk < pk */
            const char *a = tk, *b = pk;
            int less = 0;
            for (;;) {
                if (*a == 0 && *b == 0) break;
                if (*a == 0) { less = 1; break; }
                if (*b == 0) { less = 0; break; }
                if ((unsigned char)*a < (unsigned char)*b) { less = 1; break; }
                if ((unsigned char)*a > (unsigned char)*b) { less = 0; break; }
                a++; b++;
            }
            if (!less) break;
            L->index[j] = L->index[j - 1];
            j--;
        }
        L->index[j] = tmp;
    }

    return L;
}

/* binary search one key in a language image; NULL when absent */
static const i18n_idx_t *lang_lookup(const i18n_lang_t *L, const char *key) {
    if (!L || !key) return (const i18n_idx_t *)0;
    u32 klen = s_len(key);
    int lo = 0, hi = L->key_count - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        const i18n_idx_t *e = &L->index[mid];
        const char *mk = L->bytes + e->key_off;
        /* compare key vs mk */
        int c = 0;
        u32 i = 0;
        for (;;) {
            unsigned char a = (unsigned char)key[i];
            unsigned char b = (i < e->key_len) ? (unsigned char)mk[i] : 0;
            if (a == 0 && b == 0) { c = 0; break; }
            if (a == 0) { c = -1; break; }
            if (b == 0) { c = 1; break; }
            if (a != b) { c = (a < b) ? -1 : 1; break; }
            i++;
        }
        (void)klen;
        if (c == 0) return e;
        if (c < 0) hi = mid - 1;
        else       lo = mid + 1;
    }
    return (const i18n_idx_t *)0;
}

/* ------------------------------------------------------------------ */
/* registry                                                           */
/* ------------------------------------------------------------------ */

int i18n_lang_count(void) { return g_lang_count; }

const i18n_lang_t *i18n_lang_at(int index) {
    if (index < 0 || index >= g_lang_count) return (const i18n_lang_t *)0;
    return g_langs[index];
}

const i18n_lang_t *i18n_lang_find(const char *code) {
    if (!code) return (const i18n_lang_t *)0;
    for (int i = 0; i < g_lang_count; i++)
        if (s_eq(g_langs[i]->code, code)) return g_langs[i];
    return (const i18n_lang_t *)0;
}

const char *i18n_lang_current(void) { return g_current; }
int i18n_lang_is_early(void) { return g_early; }
const char *i18n_lang_last_error(void) { return g_last_error; }
const char *i18n_lang_default_dir(void) { return LANG_DIR_DEFAULT; }

const char *i18n_lang_name(const i18n_lang_t *L)     { return L ? L->name : ""; }
const char *i18n_lang_code(const i18n_lang_t *L)     { return L ? L->code : ""; }
const char *i18n_lang_fallback(const i18n_lang_t *L) { return L ? L->fallback : DEFAULT_LANG; }
const char *i18n_lang_path(const i18n_lang_t *L)     { return L ? L->path : ""; }
int i18n_lang_key_count(const i18n_lang_t *L)        { return L ? L->key_count : 0; }

/* Register (or replace) one language. Takes ownership of L. */
static int lang_register(i18n_lang_t *L) {
    if (!L) return -1;
    /* replace an existing entry with the same code, so a re-scan refreshes
     * rather than duplicating */
    for (int i = 0; i < g_lang_count; i++) {
        if (s_eq(g_langs[i]->code, L->code)) {
            kfree(g_langs[i]->image);
            g_langs[i] = L;
            return 0;
        }
    }
    if (g_lang_count >= I18N_MAX_LANGS) {
        set_error("registry full", L->code);
        kfree(L->image);
        return -1;
    }
    g_langs[g_lang_count++] = L;
    return 0;
}

void i18n_lang_reset(void) {
    for (int i = 0; i < g_lang_count; i++) {
        if (g_langs[i]) { kfree(g_langs[i]->image); g_langs[i] = (i18n_lang_t *)0; }
    }
    g_lang_count = 0;
    g_early = 1;
    s_copy(g_current, sizeof g_current, DEFAULT_LANG);
}

int i18n_lang_set(const char *code) {
    if (!code || !code[0]) return -1;
    /* "en" and "zh" are ALWAYS valid: both have compiled-in tables, so they
     * work with no language pack on disk at all (that is the documented
     * early-boot fallback). Every other code must be registered. */
    if (s_eq(code, DEFAULT_LANG) || s_eq(code, "zh")) {
        s_copy(g_current, sizeof g_current, code);
        return 0;
    }
    if (!i18n_lang_find(code)) return -1;
    s_copy(g_current, sizeof g_current, code);
    return 0;
}

/* ------------------------------------------------------------------ */
/* translation with the fallback chain                                 */
/* ------------------------------------------------------------------ */

/* look up `key` in one language image; returns the value pointer or NULL */
static const char *lookup_in(const i18n_lang_t *L, const char *key) {
    const i18n_idx_t *e = lang_lookup(L, key);
    return e ? (L->bytes + e->val_off) : (const char *)0;
}

/* Walk lang -> fallback -> "en". The compiled-in table is the terminal
 * authority: while early (or for any key no image carries) it answers, so
 * a missing translation degrades to the built-in English text rather than
 * to a raw key. */
static const char *tr_chain(const char *start_code, const char *key) {
    if (!key || !key[0]) return "";

    const char *code = start_code ? start_code : g_current;
    for (int hop = 0; hop < 4 && code; hop++) {
        const i18n_lang_t *L = i18n_lang_find(code);
        if (L) {
            const char *v = lookup_in(L, key);
            if (v) return v;
            code = L->fallback;
        } else {
            break;
        }
    }

    /* compiled-in tables: zh has its own table, everything else falls to en */
    if (s_eq(code ? code : start_code, "zh")) {
        const char *v = l0_tr_zh_direct(key);
        if (v) return v;
    }
    {
        const char *v = l0_tr_en_direct(key);
        if (v) return v;
    }
    return key;
}

const char *i18n_tr(const char *key) { return tr_chain(g_current, key); }

const char *i18n_tr_in(const char *code, const char *key) {
    if (!code || !code[0]) code = DEFAULT_LANG;
    return tr_chain(code, key);
}

/* ------------------------------------------------------------------ */
/* directory scan + file load                                          */
/* ------------------------------------------------------------------ */

/* read a whole file through the VFS into buf; returns length or negative */
static int read_whole_file(const char *path, char *buf, u32 cap) {
    int fd = fs_vfs_open(path, 0);
    if (fd < 0) return -1;
    int total = 0;
    for (;;) {
        int n = fs_vfs_read(fd, buf + total, (int)(cap - 1 - (u32)total));
        if (n <= 0) break;
        total += n;
        if ((u32)total >= cap - 1) break;
    }
    fs_vfs_close(fd);
    buf[total] = 0;
    return total;
}

/* does `name` end in ".json"? */
static int has_json_suffix(const char *name) {
    u32 n = s_len(name);
    if (n < 6) return 0;                       /* at least "x.json" */
    const char *s = name + n - 5;
    return s[0] == '.' && s[1] == 'j' && s[2] == 's' && s[3] == 'o' && s[4] == 'n';
}

/* Build "/lang/<name>" into out. */
static void join_path(char *out, u32 cap, const char *dir, const char *name) {
    u32 n = 0;
    if (dir) for (u32 i = 0; dir[i] && n + 1 < cap; i++) out[n++] = dir[i];
    if (n > 0 && out[n - 1] != '/' && n + 1 < cap) out[n++] = '/';
    if (name) for (u32 i = 0; name[i] && n + 1 < cap; i++) out[n++] = name[i];
    out[n] = 0;
}

/* The file buffer is large (a language pack can be tens of KiB) and the
 * arena is small, so it is allocated once per scan from the heap and freed
 * on the way out - not a static, which would cost 64 KiB of kernel BSS. */
int i18n_lang_scan(const char *dir) {
    if (!dir || !dir[0]) dir = LANG_DIR_DEFAULT;
    g_last_error[0] = 0;

    char *filebuf = (char *)kmalloc(LANG_FILE_MAX);
    if (!filebuf) { set_error("out of memory for scan", dir); return -1; }

    /* the JSON tree arena is separate from the file buffer */
    /* Must hold the parse tree for a FULL language pack (617 keys ~
 * 617 x (member + value + decoded strings + index) above 100 KiB),
 * not just the sample file this was first tested with. */
    char *arena = (char *)kmalloc(I18N_PARSE_ARENA);
    if (!arena) { kfree(filebuf); set_error("out of memory for arena", dir); return -1; }

    int loaded = 0;
    int scanned = 0;
    fs_vfs_dirent_t de;

    for (int idx = 0; ; idx++) {
        if (fs_vfs_readdir(dir, idx, &de) != 0) break;   /* end of listing */
        scanned++;
        if (de.type != VFS_TYPE_FILE) continue;
        if (!has_json_suffix(de.name)) continue;

        char path[96];
        join_path(path, sizeof path, dir, de.name);

        int n = read_whole_file(path, filebuf, LANG_FILE_MAX);
        if (n <= 0) { set_error("cannot read", path); continue; }

        /* parse with the complete JSON parser */
        static l1_json_t root;
        char err[128];
        int rc = l1_json_parse(filebuf, (l1_json_usize)n, &root,
                               arena, I18N_PARSE_ARENA, err, sizeof err);
        if (rc != L1_JSON_OK) {
            set_error("invalid JSON", path);
            continue;
        }

        i18n_lang_t *L = lang_from_json(&root, path);
        if (!L) continue;                    /* g_last_error already set */
        if (lang_register(L) == 0) loaded++;
    }

    kfree(arena);
    kfree(filebuf);

    if (scanned == 0) {
        /* Both cases are non-fatal (the compiled-in tables answer), but the
         * operator needs to know which one happened: a path that does not
         * resolve (wrong dir, or /etc not mounted yet) vs one that resolves
         * and is genuinely empty (the pack was never installed). */
        fs_vfs_dirent_t probe;
        int r0 = fs_vfs_readdir(dir, 0, &probe);
        set_error(r0 != 0 ? "readdir failed for " : "empty language dir ", dir);
        return 0;
    }
    return loaded;
}

/* Register the packs compiled into the kernel image. These need no
 * filesystem, so this runs first and guarantees the shipped languages are
 * always present. */
int i18n_lang_load_embedded(void) {
    int n = 0;
    /* Must hold the parse tree for a FULL language pack (617 keys ~
 * 617 x (member + value + decoded strings + index) above 100 KiB),
 * not just the sample file this was first tested with. */
    char *arena = (char *)kmalloc(I18N_PARSE_ARENA);
    if (!arena) { set_error("out of memory for arena", "embedded"); return -1; }

    static l1_json_t root;
    char err[128];
    for (int i = 0; i < g_i18n_embedded_pack_count; i++) {
        const i18n_embedded_pack_t *pk = &g_i18n_embedded_packs[i];
        if (!pk->json || pk->len == 0) continue;
        int rc = l1_json_parse(pk->json, (l1_json_usize)pk->len, &root,
                               arena, I18N_PARSE_ARENA, err, sizeof err);
        if (rc != L1_JSON_OK) {
            set_error("embedded pack invalid JSON", pk->code);
            continue;
        }
        char path[48];
        s_copy(path, sizeof path, "builtin:");
        {
            u32 base = s_len(path), k = 0;
            while (pk->code[k] && base + k + 1 < sizeof path) {
                path[base + k] = pk->code[k];
                k++;
            }
            path[base + k] = 0;
        }
        i18n_lang_t *L = lang_from_json(&root, path);
        if (L && lang_register(L) == 0) n++;
    }
    kfree(arena);
    return n;
}

int i18n_lang_init(void) {
    /* 1. embedded packs: work with no filesystem at all */
    int embedded = i18n_lang_load_embedded();
    if (embedded < 0) embedded = 0;

    /* 2. disk packs: /lang can add a language the build never knew about,
     *    or replace an embedded one with the same code */
    char first_err[96];
    int disk = i18n_lang_scan(LANG_DIR_DEFAULT);
    /* Keep the first scan's diagnosis: if the default root listed entries
     * but none of them loaded, THAT is the failure to report - falling
     * through to the alternate root used to replace it with a useless
     * "/lang missing" message and hide a real pack/parse error. */
    {
        int i = 0;
        while (i18n_lang_last_error()[i] && i < 95) {
            first_err[i] = i18n_lang_last_error()[i];
            i++;
        }
        first_err[i] = 0;
    }
    if (disk == 0 && (first_err[0] == 'r' && first_err[1] == 'e')) {
        /* only a readdir failure justifies trying the alternate root */
        disk = i18n_lang_scan(LANG_DIR_ALT);
    }
    if (disk < 0) disk = 0;

    g_early = 0;
    return embedded + disk;
}
