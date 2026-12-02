/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS 3.0.0-WP06g2 - the L0-side i18n runtime interface.
 *
 * Kernel-service USER-FACING strings render through l0_tr_() keyed by
 * the resources in etc/i18n/l0/{en,zh}.json (generated into
 * l0_i18n_data.c by tools/gen_l0_i18n.py - nothing is hand-written in
 * C).  The locale selector is the display service's disp_lang_get()
 * (the `lang` command); a zh miss falls back to en, an en miss falls
 * back to the key itself, so a missing entry is visible as the key
 * string and never a crash.
 *
 * This is the L0 twin of the per-app ocos/interface/l1_i18n_api.h (L1
 * apps embed their own tables through gen_userprogs.py); L0 keeps ONE shared
 * table because all services link into the same kernel image. */
#ifndef OC_L0_I18N_H
#define OC_L0_I18N_H

#include "types.h"

struct l0_i18n_kv {
    const char *k;
    const char *v;
};

/* Generated tables (tools/gen_l0_i18n.py, key-sorted). */
extern const struct l0_i18n_kv L0_I18N_EN[];
extern const int               L0_I18N_EN_N;
extern const struct l0_i18n_kv L0_I18N_ZH[];
extern const int               L0_I18N_ZH_N;

/* Translate one key under the ACTIVE display locale.
 * zh table first when the locale is zh (miss -> en), en otherwise,
 * the key itself as the last resort. */
const char *l0_tr_(const char *key);

/* The active locale name ("en" / "zh") for status lines. */
const char *l0_i18n_lang_name(void);


/* ---- Console-language contract (NAK dependency direction) -----------
 * The console output language is a kernel-console concept consumed by
 * the i18n core (the message-column selector).  The STATE lives in
 * services/display (disp_lang.c, the ring-3 switch surface); this
 * kernel-side declaration is the contract the lib layer includes, so
 * core/ never needs a services/ include.  Values are the historical
 * SHELL_LANG_* (config data compatibility). */
#define DISP_LANG_EN 0
#define DISP_LANG_ZH 1
int disp_lang_get(void);


/* WP-i18n-rebase-and-json-tool: one-table lookups used by the dynamic
 * language registry as its terminal fallback. NULL when the key is absent
 * (so the caller can continue down its own chain). */
const char *l0_tr_en_direct(const char *key);
const char *l0_tr_zh_direct(const char *key);

#endif /* OC_L0_I18N_H */
