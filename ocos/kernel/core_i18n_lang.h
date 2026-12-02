/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS 3.0.0-WP-i18n-rebase-and-json-tool
 *
 * core_i18n_lang.h - the dynamic language registry.
 *
 * THE PROBLEM THIS SOLVES
 * =======================
 * Before this package the kernel had exactly two locales, compiled in:
 * L0_I18N_EN and L0_I18N_ZH, generated from etc/i18n/l0/{en,zh}.json by
 * tools/gen_l0_i18n.py. `lang` could only accept the literal words "en"
 * and "zh", disp_lang_set() mapped every other string back to English, and
 * adding a third language meant editing C, the generator, the switch and
 * the build. That is a bilingual hard-code, not internationalisation.
 *
 * The registry below is the runtime replacement. A language is now DATA:
 *
 *   /lang/<code>.json
 *   -------------------------------------------------------------
 *   {
 *     "name":     "Русский",          <- what the UI shows
 *     "code":     "ru",               <- the token `lang ru` takes
 *     "fallback": "en",               <- optional chain, default "en"
 *     "strings":  { "<key>": "<value>", ... }
 *   }
 *
 * Scanning /lang/ at startup (and on every `lang list`) registers each
 * file it finds. Nothing about "ru" is special-cased anywhere: drop the
 * file in and `lang ru` works; remove it and the entry disappears.
 *
 * WHY THE STRINGS LIVE IN A HEAP IMAGE, NOT IN THE FILE
 * ====================================================
 * The JSON file has to be parsed and its strings decoded from \uXXXX
 * escapes, and the file buffer itself is transient (it is read into a
 * scratch buffer that is reused). So the loader extracts each entry into a
 * compact language image: a growing arena holding the decoded key/value
 * bytes plus a sorted index over them. That image is what lookups binary
 * search, and it outlives the file buffer.
 *
 * The image is a single kmalloc'd block per language, so unloading is one
 * kfree and there is no per-string bookkeeping to leak.
 *
 * FALLBACK CHAIN
 * ==============
 * lookup(key, lang):  lang -> lang.fallback -> "en" -> the key itself.
 * The last step is deliberate: an untranslated string shows its key rather
 * than empty text, which makes a missing translation obvious in a
 * screenshot instead of invisible.
 *
 * EARLY BOOT
 * ==========
 * The registry starts EMPTY and `g_i18n_early` is true until
 * i18n_lang_init() runs. While it is empty, lookups fall through to the
 * compiled-in L0_I18N_EN/ZH tables - the documented early-boot English
 * fallback. Once the filesystem is up, i18n_lang_init() loads every .json file in /lang
 * and the compiled tables stop being consulted for any language that has a
 * loaded image, so the "fs is ready but we still use hard-coded English"
 * state cannot persist.
 */
#ifndef OC_CORE_I18N_LANG_H
#define OC_CORE_I18N_LANG_H

#include "types.h"

#define I18N_MAX_LANGS      8      /* registry slots                    */
#define I18N_MAX_KEYS       1024   /* strings per language image        */
/* A full-coverage language pack for this kernel is ~50 KiB of JSON and
 * decodes to roughly 60 KiB of strings, so the image cap must be above
 * that. Sized for a complete pack plus headroom, not for a sample. */
#define I18N_MAX_IMAGE_BYTES 262144 /* decoded bytes per language image */
#define I18N_CODE_MAX       8      /* "ru", "pt-BR"                     */
#define I18N_NAME_MAX       32     /* display name                      */

/* One loaded language. Opaque to callers; the registry owns them. */
typedef struct i18n_lang i18n_lang_t;

/* ---- lifecycle ------------------------------------------------------ */

/* Scan `dir` (typically "/lang") and register every "<code>.json". Returns
 * the number of languages registered by THIS call (0 when the directory is
 * absent, which is not an error - a system without language packs simply
 * keeps the compiled-in default). Idempotent: re-scanning replaces an
 * existing entry with the same code instead of duplicating it. */
int i18n_lang_scan(const char *dir);

/* Called once the filesystem is mounted. Scans the default directory
 * (/lang), applies the configured locale, and clears the early-boot flag
 * so the compiled-in tables stop being the authority. Returns the number
 * of languages loaded, or a negative error. */
int i18n_lang_init(void);

/* The directory scanned by i18n_lang_init(). */
const char *i18n_lang_default_dir(void);

/* ---- queries -------------------------------------------------------- */

/* Number of registered languages (0 before init). */
int i18n_lang_count(void);

/* Language at index [0, count) for enumeration; NULL out of range. */
const i18n_lang_t *i18n_lang_at(int index);

/* Find by code ("ru"). NULL when not registered. */
const i18n_lang_t *i18n_lang_find(const char *code);

/* The active language code ("en" when nothing is loaded). */
const char *i18n_lang_current(void);

/* Switch the active language. Returns 0 when the code is registered and
 * active, -1 when unknown (the active language is left untouched so a typo
 * cannot strand the UI in an unloaded locale). */
int i18n_lang_set(const char *code);

/* Translate `key` in the ACTIVE language, walking the fallback chain and
 * finally returning `key` itself. Never NULL (for a NULL key it returns ""). */
const char *i18n_tr(const char *key);

/* Translate in a SPECIFIC language (used by `lang show <code>` previews).
 * Same chain, same final fallback to the key. */
const char *i18n_tr_in(const char *code, const char *key);

/* Number of strings in a language image (0 for NULL/unknown). */
int i18n_lang_key_count(const i18n_lang_t *lang);

/* Display name ("Русский"); the code when the file omitted it. */
const char *i18n_lang_name(const i18n_lang_t *lang);

/* Code ("ru"). */
const char *i18n_lang_code(const i18n_lang_t *lang);

/* Fallback code the image declared, or "en". */
const char *i18n_lang_fallback(const i18n_lang_t *lang);

/* Source file the language came from (for `lang list` provenance). */
const char *i18n_lang_path(const i18n_lang_t *lang);

/* ---- status ---------------------------------------------------------- */

/* 1 while the compiled-in tables are still the authority (pre-init), 0
 * once at least one external language has been loaded. Exposed so `lang`
 * can report the boot state honestly. */
int i18n_lang_is_early(void);

/* Human-readable reason of the last scan failure ("" when the last scan
 * succeeded). Used by `lang list` to explain a rejected file. */
const char *i18n_lang_last_error(void);

/* Drop every loaded language (used by tests and by a full re-scan). */
void i18n_lang_reset(void);


/* ---- embedded packs (tools/gen_lang_packs.py) -----------------------
 * Language packs compiled into the kernel image, so a shipped language is
 * available on a boot with no filesystem. i18n_lang_init() registers these
 * FIRST, then scans /lang; a disk pack with the same code replaces the
 * embedded one. */
typedef struct {
    const char *code;
    const char *json;      /* not NUL-terminated in general */
    u32         len;
} i18n_embedded_pack_t;

extern const i18n_embedded_pack_t g_i18n_embedded_packs[];
extern const int g_i18n_embedded_pack_count;

/* Load the embedded packs only (no filesystem needed). Returns the number
 * registered. Called by i18n_lang_init(); also usable on its own. */
int i18n_lang_load_embedded(void);

#endif /* OC_CORE_I18N_LANG_H */
