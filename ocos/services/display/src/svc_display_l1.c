/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS 3.0.0-WP03 - services/display L1 surface (SYS_L1SVC cat
 * "display"): the rendering/locale family.  3.0.0-WP03: the full-screen
 * TUI died with the user plane; the CJK capability files (font /
 * encoding / render / console_cn) are always compiled in (the
 * CONFIG_TUI / CONFIG_CHINESE knobs are gone); the IME op pair
 * (L1SVC_DISP_IME / L1SVC_DISP_IME_TEST) left in WP-03 with the
 * input-method engine.  3.0.0-WP04 G11b revives the pair (engine in
 * ime_engine.c, bodies in disp_cmds_cn.c; op ABI unchanged). */
#include "svc_framework.h"
#include "svc_sysapi_l1svc.h"
#include "svc_display_cmds.h"
#include "svc_display_lang.h"
#include "svc_display_serial_enc.h"   /* WP06g3-4.2: serial_encoding op */
#include "core_i18n_res.h"          /* WP-runtime-hardening 4.4: get_text op */
#include "svc_display_ime_session.h"
#include "core_lib_string.h"
#include "core_kcap.h"
#include "version_gen.h"

typedef int (*disp_cmd_fn_t)(const char *);

/* K-08 helper: append `s` into out[n..cap) and return the new length.
 * (A function, not a macro - the macro form tripped
 * -Werror=misleading-indentation on the guarded copy loop.) */
static int disp_uname_append(char *out, int cap, int n, const char *s) {
    int l = 0;
    while (s[l]) l++;
    if (n + l < cap - 1) {
        for (int i = 0; i < l; i++) out[n + i] = s[i];
        n += l;
    }
    return n;
}

static int disp_l1_dispatch(u32 op, const char *arg, char *out, int cap) {
    if (!out || cap <= 0) return -1;
    if (op == L1SVC_DISP_IME && arg && arg[0] == '-' && arg[1] == 'i') {
        /* 3.0.0-WP04 G11b: "ime -i" is the INTERACTIVE compose line -
         * its live '\r' redraws (pending pinyin + candidate strip)
         * must reach the console/serial in real time, exactly as in
         * v2.2.0, and its keystrokes come from the PS/2 keyboard
         * queue.  Route it DIRECTLY, not through the core_kcap capture
         * (which would swallow the redraw stream until the syscall
         * returns) - the same live-output rule the G11a sshd op uses.
         * The op text stays empty; the compose loop's own console
         * output is the transcript.  The plain status form ("ime"
         * without -i) stays on the captured path below. */
        out[0] = 0;
        return disp_cmd_ime(arg);
    }
    disp_cmd_fn_t fn = 0;
    switch (op) {
        case L1SVC_DISP_STATS:       fn = disp_cmd_stats; break;
        /* L1SVC_DISP_UNAME: the K-08 fix (WP-severe-fix-and-closure)
         * moved the op OFF the kcap console capture.  The banner fetch
         * (ush's startup syscall) used to ride the capture through the
         * splash-handoff window - the hook chain being restored there
         * raced the capture install, and the fetch occasionally landed
         * EMPTY (the "(run 'uname -r' ...)" fallback, KNOWN_ISSUES
         * K-08).  The op is a pure buffer fill now, like LANG_GET
         * below: the string shapes are byte-identical with what
         * disp_cmd_uname always printed, written straight into `out`.
         * No console hook, no capture, no race - the FIRST-syscall
         * window can no longer lose the version string.  (The wrapper
         * apps print `out` themselves, so the interactive `uname`
         * command is unchanged.) */
        case L1SVC_DISP_UNAME: {
            int show_all = 0, show_s = 0, show_r = 0, show_m = 0;
            if (arg && arg[0] == '-' && arg[1]) {
                for (int i = 1; arg[i] && arg[i] != ' '; i++) {
                    if (arg[i] == 'a') show_all = 1;
                    else if (arg[i] == 's') show_s = 1;
                    else if (arg[i] == 'r') show_r = 1;
                    else if (arg[i] == 'm') show_m = 1;
                }
            } else {
                show_s = 1;  /* default */
            }
            int n = 0;
            if (show_all) {
                n = disp_uname_append(out, cap, n,
                                      "Open Cube OS " OC_RELEASE_VERSION " x86_64\n");
            } else {
                if (show_s) n = disp_uname_append(out, cap, n, "Open Cube OS\n");
                if (show_r) n = disp_uname_append(out, cap, n, OC_RELEASE_VERSION "\n");
                if (show_m) n = disp_uname_append(out, cap, n, "x86_64\n");
            }
            out[n] = 0;
            return 0;
        }
        case L1SVC_DISP_CLEAR:       fn = disp_cmd_clear; break;
        case L1SVC_DISP_LANG:        fn = disp_cmd_lang_dyn; break;
        /* WP06g3-4.2: the serial line output encoding - the single
         * setting every console byte's COM1 tee follows. */
        case L1SVC_DISP_SERIAL_ENC:  fn = disp_cmd_serial_encoding; break;
        case L1SVC_DISP_CHINESE:     fn = disp_cmd_chinese; break;
        case L1SVC_DISP_CHINESETEST: fn = disp_cmd_chinesetest; break;
        case L1SVC_DISP_FONT:        fn = disp_cmd_font; break;
        case L1SVC_DISP_FONT_TEST:   fn = disp_cmd_font_test; break;
        case L1SVC_DISP_ENCODING:    fn = disp_cmd_encoding; break;
        case L1SVC_DISP_ENC_TEST:    fn = disp_cmd_encoding_test; break;
        case L1SVC_DISP_IME:         fn = disp_cmd_ime; break;
        case L1SVC_DISP_IME_TEST:    fn = disp_cmd_ime_test; break;
        /* 3.0.0-WP06g2: the programmatic locale query - the i18n
         * runtime in every L1 app (i18n_lang_zh()) asks this once per
         * process instead of parsing human output.  Emits exactly
         * "en" or "zh" (NUL-terminated, no newline). */
        case L1SVC_DISP_LANG_GET: {
            const char *name = disp_lang_name();
            int i = 0;
            while (name[i] && i < cap - 1) { out[i] = name[i]; i++; }
            out[i] = 0;
            return 0;
        }
        /* WP-runtime-hardening 4.4: the MSG_ID resource lookup - the
         * L1-side get_text().  The arg line is the DECIMAL message id;
         * the out buffer receives the active-locale text (NUL-terminated,
         * truncated to cap-1).  A bad id yields "?" - never an error,
         * so callers never branch on the lookup. */
        case L1SVC_DISP_GETTEXT: {
            int id = -1;
            if (arg && arg[0] >= '0' && arg[0] <= '9') {
                id = 0;
                const char* p = arg;
                while (*p >= '0' && *p <= '9')
                    id = id * 10 + (*p++ - '0');
            }
            const char* t = get_text((msg_id_t)id);
            int i = 0;
            while (t[i] && i < cap - 1) { out[i] = t[i]; i++; }
            out[i] = 0;
            return i;
        }
        /* WP-runtime-hardening 4.5: the serial-probe wizard op.  The
         * arg picks the step:
         *   "emit"  - print the two labeled sample lines (UTF-8 raw,
         *             GBK transcoded) straight to COM1 + console
         *   "set 1" - set utf8 + persist serial.encoding=utf8
         *   "set 2" - set gbk  + persist serial.encoding=gbk
         * The wizard (l1apps/serial-probe) drives the interaction. */
        case L1SVC_DISP_SER_PROBE:
            return disp_cmd_serial_probe(arg);
        /* 3.0.0-WP06g2: the SYSTEM IME session - the editors' engine.
         * BEGIN/END reset the session; KEY feeds one key code (the
         * arg line is the decimal key code) and returns the action
         * protocol line (see ime_session.h: "0" passthrough / "1"
         * strip update / "2" commit / "3" commit + passthrough).
         * Routed DIRECTLY, not through the text capture: nothing
         * here prints (the editor renders the strip itself). */
        case L1SVC_DISP_IME_BEGIN:
            ime_session_reset();
            out[0] = 0;
            return 0;
        case L1SVC_DISP_IME_END:
            ime_session_reset();
            out[0] = 0;
            return 0;
        case L1SVC_DISP_IME_KEY: {
            /* arg = decimal key code (may be NULL for a no-op probe) */
            int key = 0;
            if (arg && arg[0]) {
                int neg = 0;
                const char *p = arg;
                if (*p == '-') { neg = 1; p++; }
                while (*p >= '0' && *p <= '9')
                    key = key * 10 + (*p++ - '0');
                if (neg) key = -key;
            }
            char proto[256];
            int act = ime_session_key(key, proto, (int)sizeof(proto));
            int i = 0;
            while (proto[i] && i < cap - 1) { out[i] = proto[i]; i++; }
            out[i] = 0;
            return act >= 0 ? 0 : -1;
        }
        default: return -1;
    }
    return core_kcap_run_fn(fn, arg, out, cap) == 0 ? 0 : -1;
}

/* v2.0.0: display service identity (console/font/locale family);
 * console bring-up stays in kmain. */
OC_SERVICE_DECL_L1("display", "display service (console + fonts + locale + ring-3 surface)",
                   (oc_service_init_fn_t)0, (oc_service_late_fn_t)0,
                   disp_l1_dispatch);
