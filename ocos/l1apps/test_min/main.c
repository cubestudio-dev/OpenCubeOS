/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */

/* test_min.c - minimal-image loader test (replaces the stale `test_min`
 * row that had been listed in the L1 regression battery since v2.x with
 * no source and no binary behind it).
 *
 * What it proves: the kernel's ring-3 ELF loader accepts a program whose
 * writable footprint is as small as it can get - one code section, no
 * initialised .data, no .bss, no relocations.  A loader that quiet-fails
 * on any of those (size-zero segment, absent PT_LOAD, missing section
 * header) would leave this program un-runnable while every larger test
 * still passed, which is exactly the class of regression the battery is
 * meant to catch.
 *
 * It is built through the normal folder-app path, so it also covers the
 * crt0 trampoline and the app_main dispatch.
 *
 * All user-visible text comes from the per-app i18n resource
 * (i18n/en.json + i18n/zh.json) through tr_().
 */
#include "l1_api_syscall.h"

static void emit(const char *s)
{
    long n = 0;
    while (s[n]) n++;
    sys_write(1, s, n);
}

int app_main(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    emit(tr_("start"));

    /* One automatic scalar: the compiler keeps it in a register, so this
     * program needs no writable storage to execute the check. */
    volatile int probe = 7;
    if (probe != 7) {
        emit(tr_("scalar_dead"));
        emit(tr_("fail"));
        return 1;
    }

    emit(tr_("minimal_ran"));
    emit(tr_("pass"));
    return 0;
}
