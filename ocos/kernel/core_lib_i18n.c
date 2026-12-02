/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS 3.0.0-WP06g2 - the L0-side i18n runtime.
 *
 * The lookup logic for l0_tr_() (see l0_i18n.h for the contract and
 * the resource chain).  The locale selector is the display service's
 * disp_lang_get() - the very `lang` command this batch makes real. */
#include "core_i18n_lang.h"
#include "core_lib_string.h"
#include "core_lib_i18n.h"

static const struct l0_i18n_kv *lookup(const struct l0_i18n_kv *tab,
                                       int n, const char *key) {
    int lo = 0, hi = n - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        int c = strcmp(tab[mid].k, key);
        if (c == 0) return &tab[mid];
        if (c < 0) lo = mid + 1;
        else       hi = mid - 1;
    }
    return (const struct l0_i18n_kv *)0;
}

/* WP-i18n-rebase-and-json-tool: l0_tr_() is now the single funnel for
 * kernel-service text, and it prefers the DYNAMIC registry over the
 * compiled-in tables.
 *
 * The resolution order is
 *
 *     active language image  ->  its declared fallback  ->  "en" image
 *        ->  compiled-in zh (when the active locale is zh)
 *        ->  compiled-in en  ->  the key itself
 *
 * Two properties matter:
 *
 *  - Once a language pack is loaded, its strings WIN. That is what makes
 *    "drop in ru.json, run lang ru, the UI is Russian" true without
 *    editing a single C file.
 *
 *  - When nothing is loaded (early boot, or a system with no packs) the
 *    compiled-in tables answer exactly as before, so the documented
 *    early-boot English fallback keeps working and no existing behaviour
 *    changes on a system that ships no external language.
 */
const char *l0_tr_(const char *key) {
    if (!key || !key[0]) return "";

    /* RESOLUTION ORDER (rewritten after a live regression)
     *
     * The first cut of this function asked the dynamic registry FIRST and
     * fell back to the compiled tables only when the registry returned the
     * key. That short-circuited the Chinese locale: the registry's own
     * terminal fallback is the English table, so `lang zh` was answered in
     * English before the zh branch was ever reached - `lang` then reported
     * "Console output language: en" right after switching to zh, and every
     * service string stayed English (caught by the 20-app blind test, not by
     * a build gate).
     *
     * The correct order puts the ACTIVE LOCALE first, because that is what
     * the user selected, and only then consults the dynamic registry:
     *
     *   1. active locale "zh"          -> compiled zh table
     *   2. active locale "xx" (loaded) -> that language image, then its
     *                                     declared fallback chain
     *   3. anything else               -> compiled en table
     *   4. no entry anywhere           -> the key itself
     *
     * The dynamic registry therefore ADDS languages; it never overrides the
     * built-in pair, which keeps `lang zh` behaving exactly as it did before
     * this work package while still making a dropped-in ru.json work.
     */
    const char *cur = i18n_lang_current();

    if (cur && cur[0] == 'z' && cur[1] == 'h' && cur[2] == 0) {
        const char *v = l0_tr_zh_direct(key);
        if (v) return v;
        v = l0_tr_en_direct(key);
        if (v) return v;
        return key;
    }

    if (cur && cur[0]) {
        /* a language the registry knows (ru, fr, ...): its own chain first */
        const i18n_lang_t *L = i18n_lang_find(cur);
        if (L) {
            const char *v = i18n_tr_in(cur, key);
            if (v && v != key) return v;
        }
    }

    {
        const char *v = l0_tr_en_direct(key);
        if (v) return v;
    }
    return key;
}

const char *l0_tr_en_direct(const char *key) {
    if (!key || !key[0]) return (const char *)0;
    const struct l0_i18n_kv *e = lookup(L0_I18N_EN, L0_I18N_EN_N, key);
    return (e && e->v[0]) ? e->v : (const char *)0;
}

const char *l0_tr_zh_direct(const char *key) {
    if (!key || !key[0]) return (const char *)0;
    const struct l0_i18n_kv *e = lookup(L0_I18N_ZH, L0_I18N_ZH_N, key);
    return (e && e->v[0]) ? e->v : (const char *)0;
}
