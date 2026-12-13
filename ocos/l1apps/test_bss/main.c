/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */

/* test_bss.c - zero-filled segment (.bss) correctness test (replaces the
 * stale `test_bss` row that had been listed in the L1 regression battery
 * since v2.x with no source and no binary behind it).
 *
 * What it proves: a program's .bss really is zeroed by the loader and
 * really is writable afterwards.
 *
 * This matters because .bss is the one segment the ELF file does NOT
 * carry bytes for - the loader has to map it and zero it itself.  A
 * loader that maps .bss without zeroing hands the program whatever the
 * previous owner of those frames left behind: stale kernel data leaks
 * into ring 3, and any structure a program assumes starts at zero is
 * wrong from the first instruction.  A loader that maps .bss read-only,
 * or forgets to map it at all, faults on the first store.  Both bugs are
 * invisible to tests that only touch .data.
 *
 * The three things checked, in order:
 *   1. every byte of a freshly-mapped .bss array reads back as zero;
 *   2. writing it makes it stick (the page is genuinely writable, not a
 *      shared zero page that silently drops stores);
 *   3. a second array, never touched, is still zero - so the check is not
 *      passing merely because one page happened to be clean, and the
 *      store above did not scribble past its own array.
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

/* Deliberately multi-page (16 KiB = 4 pages) so a loader that zeroes only
 * the first page is caught. */
#define BSS_WORDS (16 * 1024 / 8)
static volatile unsigned long bss_a[BSS_WORDS];
static volatile unsigned long bss_b[BSS_WORDS];

int app_main(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    emit(tr_("start"));

    /* 1. fresh .bss must read as zero, all pages. */
    for (unsigned long i = 0; i < BSS_WORDS; i++) {
        if (bss_a[i] != 0) {
            emit(tr_("not_zero"));
            emit(tr_("fail"));
            return 1;
        }
    }
    emit(tr_("bss_zero"));

    /* 2. stores must stick (writable, not a drop-on-write zero page). */
    for (unsigned long i = 0; i < BSS_WORDS; i++)
        bss_a[i] = 0xA5A5000000000000UL | i;
    for (unsigned long i = 0; i < BSS_WORDS; i++) {
        if (bss_a[i] != (0xA5A5000000000000UL | i)) {
            emit(tr_("store_dropped"));
            emit(tr_("fail"));
            return 1;
        }
    }
    emit(tr_("bss_writable"));

    /* 3. the untouched neighbour is still zero. */
    for (unsigned long i = 0; i < BSS_WORDS; i++) {
        if (bss_b[i] != 0) {
            emit(tr_("neighbour_corrupt"));
            emit(tr_("fail"));
            return 1;
        }
    }

    emit(tr_("pass"));
    return 0;
}
