/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS 3.0.0-WP04 - L1 app "kill".
 * Moved verbatim from the ush `kill` builtin: sends SYS_KILL to the
 * numeric pid in argv[1].  WP-runtime-hardening i18n: the usage line
 * renders through tr_(); "kill: no such process" stays a literal -
 * it is the E2E anchor of an unknown pid.  WP-11b-fix5: the three
 * failure codes of sys_kill are told apart (oc_errno.h): a protected
 * process (-OC_EPERM), an illegal signal (-OC_EINVAL), no such process. */
#include "l1_api_syscall.h"
#include "oc_errno.h"   /* OC_EPERM / OC_EINVAL / OC_ESRCH (WP-11b-fix5) */

int app_main(int argc, char **argv) {
    /* ---------- kill <pid> ---------- */
    if (argc < 2) {
        puts_(tr_("kill_usage"));
        return 0;
    }
    long pid = (long)atoi_(argv[1]);
    long rc = sys_kill(pid);
    if (rc == -OC_EPERM) {
        /* WP-11b-fix5 (WP-03-P3-01): the refusal names its reason - the
         * syscall reports the protected process with -OC_EPERM */
        puts_(tr_("kill_refused"));
    } else if (rc == -OC_EINVAL) {
        puts_(tr_("kill_bad_signal"));
    } else if (rc < 0) {
        /* machine contract: the E2E greps this exact refusal line */
        puts_("kill: no such process\n");
    }
    return 0;
}
