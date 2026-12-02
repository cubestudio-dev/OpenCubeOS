/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS 3.0.0-WP-i18n-rebase-and-json-tool
 *
 * svc_display_lang_dyn.c - the dynamic half of the `lang` command.
 *
 * The historical disp_cmd_lang() (svc_display_lang.c) knew exactly two
 * words, "en" and "zh", because the kernel had exactly two compiled-in
 * tables. This file adds the data-driven surface on top of the language
 * registry:
 *
 *   lang                - current language + how it was resolved
 *   lang list           - every registered language (code, name, keys, path)
 *   lang <code>         - switch to any registered language
 *   lang -a <code>      - same as above, spelled out
 *   lang rescan         - re-scan /lang (pick up a file copied in at runtime)
 *   lang show <code>    - preview a language without switching to it
 *
 * The dispatch order matters: `rescan` / `list` / `show` are checked before
 * the plain-code path so a language that happens to be called "list" cannot
 * shadow the subcommand.
 */
#include "svc_display_lang.h"
#include "core_lib_i18n.h"
#include "core_i18n_lang.h"
#include "core_lib_string.h"
#include "core_lib_config.h"
#include "core_console_screen.h"
#include "svc_display_cn.h"

/* ------------------------------------------------------------------ */
/* output helpers                                                      */
/* ------------------------------------------------------------------ */

static void p(const char *s)     { if (s) console_cn_puts(s); }
static void pc(char c)           { console_cn_putcw(c); }
static void pn(u64 v) {
    char b[24];
    u64_to_str(v, b);
    console_cn_puts(b);
}

static int tok_is(const char *t, const char *w) {
    while (*t && *w) { if (*t != *w) return 0; t++; w++; }
    return *t == 0 && *w == 0;
}

/* ------------------------------------------------------------------ */
/* listing                                                             */
/* ------------------------------------------------------------------ */

static void lang_list(void) {
    p(l0_tr_("lang_list_head"));
    pc('\n');

    /* The compiled-in pair is always available even before any pack loads;
     * listing it first makes the built-in/external distinction visible. */
    p("  en");
    p("  -  ");
    p(l0_tr_("lang_builtin"));
    if (tok_is(i18n_lang_current(), "en")) p("  [*]");
    pc('\n');
    p("  zh");
    p("  -  ");
    p(l0_tr_("lang_builtin"));
    if (tok_is(i18n_lang_current(), "zh")) p("  [*]");
    pc('\n');

    int n = i18n_lang_count();
    for (int i = 0; i < n; i++) {
        const i18n_lang_t *L = i18n_lang_at(i);
        if (!L) continue;
        p("  ");
        p(i18n_lang_code(L));
        p("  -  ");
        p(i18n_lang_name(L));
        p("  (");
        pn((u64)i18n_lang_key_count(L));
        p(l0_tr_("lang_keys_suffix"));
        p(")  ");
        p(i18n_lang_path(L));
        if (tok_is(i18n_lang_current(), i18n_lang_code(L))) p("  [*]");
        pc('\n');
    }

    if (i18n_lang_is_early()) {
        p(l0_tr_("lang_state_early"));
        pc('\n');
    }
    const char *err = i18n_lang_last_error();
    if (err && err[0]) {
        p(l0_tr_("lang_last_error"));
        p(err);
        pc('\n');
    }
}

/* ------------------------------------------------------------------ */
/* preview one language without switching                              */
/* ------------------------------------------------------------------ */

static void lang_show(const char *code) {
    const i18n_lang_t *L = i18n_lang_find(code);
    if (!L) {
        p(l0_tr_("lang_unknown"));
        p(code ? code : "");
        pc('\n');
        return;
    }
    p(l0_tr_("lang_show_head"));
    p("  ");
    p(i18n_lang_name(L));
    p(" (");
    p(i18n_lang_code(L));
    p(")  ");
    pn((u64)i18n_lang_key_count(L));
    p(l0_tr_("lang_keys_suffix"));
    pc('\n');
    p(l0_tr_("lang_fallback"));
    p("  ");
    p(i18n_lang_fallback(L));
    pc('\n');

    /* Prove the strings really come from this file: render the same probe
     * keys through it. These are the keys every language pack is expected
     * to carry (the lang command's own vocabulary). */
    static const char *probe[] = {
        "disp_lang_cur", "disp_lang_set", "lang_list_head", "lang_unknown"
    };
    for (u32 i = 0; i < sizeof(probe) / sizeof(probe[0]); i++) {
        p("    ");
        p(probe[i]);
        p(" = ");
        p(i18n_tr_in(i18n_lang_code(L), probe[i]));
        pc('\n');
    }
}

/* ------------------------------------------------------------------ */
/* dispatch                                                            */
/* ------------------------------------------------------------------ */

int disp_cmd_lang_dyn(const char *args) {
    const char *a = args;
    while (a && *a == ' ') a++;

    /* no argument: report the active language and its resolution */
    if (!a || !a[0]) {
        p(l0_tr_("disp_lang_cur"));
        p(i18n_lang_current());
        pc('\n');
        return 0;
    }

    /* ---- subcommands ---- */
    if (tok_is(a, "list"))    { lang_list(); return 0; }
    if (tok_is(a, "rescan")) {
        int n = i18n_lang_scan(i18n_lang_default_dir());
        p(l0_tr_("lang_rescan_done"));
        p("  ");
        pn((u64)(n < 0 ? 0 : n));
        pc('\n');
        return n < 0 ? 1 : 0;
    }
    if (a[0] == '-' && a[1] == 'a' && (a[2] == ' ' || a[2] == 0)) {
        a += 2;
        while (*a == ' ') a++;
        if (!*a) { p(l0_tr_("disp_lang_usage")); pc('\n'); return 1; }
    }
    if (a[0] == 's' && a[1] == 'h' && a[2] == 'o' && a[3] == 'w' &&
        (a[4] == ' ' || a[4] == 0)) {
        const char *code = a + 4;
        while (*code == ' ') code++;
        if (!*code) { p(l0_tr_("disp_lang_usage")); pc('\n'); return 1; }
        lang_show(code);
        return 0;
    }

    /* ---- treat the whole token as a language code ---- */
    {
        char code[I18N_CODE_MAX];
        int n = 0;
        while (a[n] && a[n] != ' ' && n < I18N_CODE_MAX - 1) { code[n] = a[n]; n++; }
        code[n] = 0;

        /* the historical two are handled by the old path so their config
         * persistence behaviour is preserved exactly */
        if (tok_is(code, "en") || tok_is(code, "zh")) {
            int rc2 = disp_cmd_lang(args);
            /* Keep the TWO locale states in sync. disp_lang_get() drives the
             * legacy compiled-table path; i18n_lang_current() drives the
             * dynamic registry. Before this call the pair could disagree -
             * `lang en` flipped disp_lang to EN while i18n_tr() still
             * resolved through "ru", so a following bare `lang` reported the
             * language you had just left. */
            if (rc2 == 0) i18n_lang_set(code);
            return rc2;
        }

        if (i18n_lang_set(code) != 0) {
            p(l0_tr_("lang_unknown"));
            p(code);
            pc('\n');
            return 1;
        }
        int wr = lib_config_write("shell.lang", code);
        p(l0_tr_("disp_lang_set"));
        p(code);
        if (wr == 0) {
            p(lib_config_backend_fat() == 1 ? l0_tr_("disp_lang_persist_ok")
                                            : l0_tr_("disp_lang_persist_ram"));
        } else {
            p(" (in-memory only; config write rc=");
            pn((u64)(wr < 0 ? -wr : wr));
            p(")");
        }
        pc('\n');
        return 0;
    }
}
