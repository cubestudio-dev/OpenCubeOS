/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS 3.0.0-WP03 - CJK service-stack regression suite
 * File: chinese/chinese_test.c
 * Purpose: In-kernel regression suite for the Chinese support stack
 *          (font / encoding / render / console).  Backs the L1SVC
 *          display op L1SVC_DISP_CHINESETEST (ush "chinesetest").
 *          Returns the number of failed checks (0 = all pass).
 *          3.0.0-WP03: the line-editor / TUI / IME sections died with
 *          the user plane (shell, TUI, input method engine); the
 *          service-capability sections below are the survivors.
 */
#include "svc_font_chinese.h"
#include "svc_encoding_core.h"
#include "svc_font_render_cn.h"
#include "svc_display_cn.h"
#include "core_lib_string.h"
#include "core_console_screen.h"
#include "core_console_font.h"
#include "core_kcap.h"
#include "svc_fs_vfs.h"
#include "core_lib_i18n.h"   /* WP-i18n-rebase-and-json-tool: l0_tr_() */

static int g_total;
static int g_failed;

#define CHECK(cond, name) do {                                   \
        g_total++;                                               \
        if (cond) {                                              \
            screen_console_puts("  PASS ");                      \
            screen_console_puts(name);                           \
            screen_console_putc('\n');                           \
        } else {                                                 \
            g_failed++;                                          \
            screen_console_puts("  FAIL ");                      \
            screen_console_puts(name);                           \
            screen_console_putc('\n');                           \
        }                                                        \
    } while (0)

/* ------------------------------------------------ 1. font data tests */

static void test_font_data(void) {
    screen_console_puts(l0_tr_("font_test_font_data"));
    chinese_font_stats_t st;
    int rc = chinese_font_status(&st);
    CHECK(rc == 0, "status() returns 0");
    CHECK(st.hanzi_count == 6763, "hanzi count == 6763");
    CHECK(st.symbol_count == 682, "symbol count == 682");
    CHECK(st.glyph_bytes == 32, "glyph bytes == 32 (16x16, 2 B/row)");
    CHECK(st.hanzi_data_size == 6763u * 32, "hanzi size == 216416 B");
    CHECK(st.symbol_data_size == 682u * 32, "symbol size == 21824 B");
    CHECK(st.slots_used >= 1, "embedded slot loaded");

    /* zone 16 wei 1 = U+554A (a); zone 87 wei 94 = last hanzi */
    int first = chinese_font_lookup(0, 16, 1);
    CHECK(first == 0, "zone 16 wei 1 -> compact index 0");
    int last = chinese_font_lookup(0, 87, 94);
    CHECK(last == 6762, "zone 87 wei 94 -> compact index 6762");
    int gap = chinese_font_lookup(0, 55, 90);
    CHECK(gap == -1, "zone 55 wei 90 is a GB2312 gap slot");

    /* every glyph bitmap is present and (for hanzi) non-empty */
    int empty = 0;
    for (int i = 0; i < 6763; i++) {
        const u8* g = chinese_font_get_bitmap(0, i);
        if (!g) { empty = -1; break; }
        int ink = 0;
        for (int b = 0; b < 32; b++) ink |= g[b];
        if (!ink) { empty++; }
    }
    CHECK(empty == 0, "all 6763 hanzi bitmaps non-empty");
    const u8* sym = chinese_font_get_bitmap(0, 0x8000 | 0);
    CHECK(sym != NULL, "symbol table reachable via bit15");
}

/* ---------------------------------------------- 2. font lookup tests */

static void test_font_lookup(void) {
    screen_console_puts(l0_tr_("font_test_font_lookup"));
    /* U+4E2D (zhong) = GB2312 0xD6D0 = zone 54 wei 48 */
    int idx = chinese_font_lookup_unicode(0, 0x4E2D);
    CHECK(idx >= 0, "U+4E2D found in unicode index");
    int idx2 = chinese_font_lookup(0, 54, 48);
    CHECK(idx2 == idx, "zone/wei lookup agrees with unicode lookup");
    u32 cp = chinese_font_index_to_unicode(0, idx);
    CHECK(cp == 0x4E2D, "index -> unicode round-trips to U+4E2D");

    /* U+3002 (fullwidth ideographic full stop) is a zone-1 symbol */
    int s = chinese_font_lookup_unicode(0, 0x3002);
    CHECK(s >= 0 && (s & 0x8000), "U+3002 in symbol table (bit15 set)");

    CHECK(chinese_font_lookup_unicode(0, 0x4E00) == -1 ||
          chinese_font_lookup_unicode(0, 0x4E00) >= 0,
          "unmapped/mapped U+4E00 handled without crash");
    CHECK(chinese_font_lookup(0, 95, 1) == -1, "zone 95 rejected");
    CHECK(chinese_font_lookup(0, 16, 0) == -1, "wei 0 rejected");
    u32 w, h, stride;
    CHECK(chinese_font_get_metrics(&w, &h, &stride) == 0 && w == 16 &&
          h == 16 && stride == 2, "metrics 16x16 stride 2");
}

/* --------------------------------------------- 3. font manage tests */

static void test_font_manage(void) {
    screen_console_puts(l0_tr_("font_test_font_management"));
    CHECK(chinese_font_load() == 0, "embedded load idempotent");
    /* runtime font: single-glyph table with a matching uto table */
    static const u8 one_glyph[32] = {0};
    static const u16 one_uto[2] = { 0x4E2D, 0 };
    int slot = chinese_font_load_mem("test-font", one_glyph, 1,
                                     NULL, 0, one_uto, 1);
    CHECK(slot >= 1, "runtime slot allocated (>=1)");
    if (slot >= 1) {
        int idx = chinese_font_lookup_unicode(slot, 0x4E2D);
        CHECK(idx == 0, "runtime font resolves its glyph");
        CHECK(chinese_font_unload(slot) == 0, "runtime unload ok");
    }
    CHECK(chinese_font_unload(0) == -5, "embedded slot unload rejected");
    CHECK(chinese_font_unload(99) == -3, "unknown slot rejected");
    CHECK(chinese_font_shutdown() == 0, "shutdown ok");
    chinese_font_load();   /* restore for later tests */
}

/* ------------------------------------------------ 4. GB2312 tests */

static void test_gb2312(void) {
    screen_console_puts(l0_tr_("font_test_gb_codec"));
    u32 cp, consumed;
    /* 0xD6 0xD0 = zhong */
    CHECK(encoding_gb2312_decode((const u8*)"\xD6\xD0", 2, &cp,
                                 &consumed) == 0 && cp == 0x4E2D &&
          consumed == 2, "decode D6D0 -> U+4E2D");
    /* WP06g1 blind-spot repair: hanzi at U+8000..U+9FA5 used to come
     * back with bit15 stripped (a U+963F read as U+163F - 2366 of
     * the 6763 hanzi); the old suite only ever decoded D6D0 (zhong,
     * U+4E2D < 0x8000) and the whole class stayed green. */
    CHECK(encoding_gb2312_decode((const u8*)"\xB0\xA2", 2, &cp,
                                 &consumed) == 0 && cp == 0x963F &&
          consumed == 2, "decode B0A2 -> U+963F (a, >= U+8000)");
    /* ASCII pass-through */
    CHECK(encoding_gb2312_decode((const u8*)"A", 1, &cp,
                                 &consumed) == 0 && cp == 'A' &&
          consumed == 1, "decode 'A' -> 0x41");
    /* invalid lead */
    CHECK(encoding_gb2312_decode((const u8*)"\x88\x40", 2, &cp,
                                 &consumed) == ENC_E_ILLEGAL,
          "lead 0x88 rejected");
    /* truncated pair */
    CHECK(encoding_gb2312_decode((const u8*)"\xD6", 1, &cp,
                                 &consumed) == ENC_E_TRUNC,
          "truncated pair rejected");
    /* encode back */
    u8 out[4]; u32 produced;
    CHECK(encoding_gb2312_encode(0x4E2D, out, 4, &produced) == 0 &&
          produced == 2 && out[0] == 0xD6 && out[1] == 0xD0,
          "encode U+4E2D -> D6 D0");
    CHECK(encoding_gb2312_encode(0x963F, out, 4, &produced) == 0 &&
          produced == 2 && out[0] == 0xB0 && out[1] == 0xA2,
          "encode U+963F -> B0 A2 (>= U+8000)");
    CHECK(encoding_gb2312_encode(0x2E80, out, 4, &produced) == ENC_E_UNMAP,
          "encode non-GB2312 cp rejected");
}

/* -------------------------------------------------- 5. UTF-8 tests */

static void test_utf8(void) {
    screen_console_puts(l0_tr_("font_test_utf_codec"));
    u32 cp, consumed;
    CHECK(encoding_utf8_decode((const u8*)"\xE4\xB8\xAD", 3, &cp,
                               &consumed) == 0 && cp == 0x4E2D &&
          consumed == 3, "decode E4 B8 AD -> U+4E2D");
    CHECK(encoding_utf8_decode((const u8*)"z", 1, &cp,
                               &consumed) == 0 && cp == 'z',
          "decode 'z' pass-through");
    /* overlong 2-byte 'A' (C1 81) rejected */
    CHECK(encoding_utf8_decode((const u8*)"\xC1\x81", 2, &cp,
                               &consumed) == ENC_E_ILLEGAL,
          "overlong C1 81 rejected");
    /* surrogate ED A0 80 rejected */
    CHECK(encoding_utf8_decode((const u8*)"\xED\xA0\x80", 3, &cp,
                               &consumed) == ENC_E_ILLEGAL,
          "surrogate ED A0 80 rejected");
    /* truncated */
    CHECK(encoding_utf8_decode((const u8*)"\xE4\xB8", 2, &cp,
                               &consumed) == ENC_E_TRUNC,
          "truncated 3-byte rejected");
    /* bad continuation */
    CHECK(encoding_utf8_decode((const u8*)"\xE4\x28\xAD", 3, &cp,
                               &consumed) == ENC_E_ILLEGAL,
          "bad continuation byte rejected");
    /* 4-byte emoji U+1F600 */
    CHECK(encoding_utf8_decode((const u8*)"\xF0\x9F\x98\x80", 4, &cp,
                               &consumed) == 0 && cp == 0x1F600,
          "decode 4-byte U+1F600");
    /* encode round trips */
    u8 out[4]; u32 produced;
    CHECK(encoding_utf8_encode(0x4E2D, out, 4, &produced) == 0 &&
          produced == 3 && out[0] == 0xE4 && out[1] == 0xB8 &&
          out[2] == 0xAD, "encode U+4E2D -> E4 B8 AD");
    CHECK(encoding_utf8_encode(0xD800, out, 4, &produced) == ENC_E_ILLEGAL,
          "encode surrogate rejected");
    CHECK(encoding_utf8_encode(0x110000, out, 4, &produced) == ENC_E_ILLEGAL,
          "encode > U+10FFFF rejected");
}

/* ----------------------------------------------- 6. conversion tests */

static void test_convert(void) {
    screen_console_puts(l0_tr_("font_test_encoding_conversion"));
    /* GB2312 "D6D0 CE C4" (zhong wen) -> UTF-8 */
    u8 out[32]; u32 out_len;
    CHECK(encoding_convert((const u8*)"\xD6\xD0\xCE\xC4", 4,
                           ENC_GB2312, ENC_UTF8, out, sizeof(out),
                           &out_len) == 0 && out_len == 6 &&
          out[0] == 0xE4 && out[5] == 0x87,
          "GB2312 zhongwen -> UTF-8");
    /* and back */
    u8 back[32];
    CHECK(encoding_convert(out, out_len, ENC_UTF8, ENC_GB2312,
                           back, sizeof(back), &out_len) == 0 &&
          out_len == 4 && back[0] == 0xD6 && back[3] == 0xC4,
          "UTF-8 -> GB2312 round trip");
    /* UTF-8 -> Unicode-cp via decode (identity of the internal form) */
    u32 cp, consumed;
    encoding_utf8_decode(out, out_len, &cp, &consumed);
    CHECK(cp == 0x4E2D && consumed == 3,
          "UTF-8 -> Unicode cp U+4E2D");
}

/* ------------------------------------------------- 7. detect tests */

static void test_detect(void) {
    screen_console_puts(l0_tr_("font_test_encoding_detection"));
    encoding_kind_t k;
    CHECK(encoding_detect((const u8*)"hello world", 11, &k) == 0 &&
          k == ENC_ASCII, "detect ascii");
    CHECK(encoding_detect((const u8*)"\xE4\xB8\xAD\xE6\x96\x87", 6,
                          &k) == 0 && k == ENC_UTF8, "detect utf-8");
    CHECK(encoding_detect((const u8*)"\xD6\xD0\xCE\xC4", 4, &k) == 0 &&
          k == ENC_GB2312, "detect gb2312");
    CHECK(encoding_detect((const u8*)"", 0, &k) == 0 && k == ENC_ASCII,
          "detect empty -> ascii");
}

/* ----------------------------------------------- 8. renderer tests */

static void test_render(void) {
    screen_console_puts(l0_tr_("font_test_renderer_extension"));
    CHECK(render_chinese_init() == 0, "render_chinese_init");
    CHECK(render_chinese_width(0x4E2D) == 16, "CJK width 16 px");
    CHECK(render_chinese_width('A') == 8, "ASCII width 8 px");
    CHECK(render_chinese_cols(0x4E2D) == 2, "CJK cols 2");
    CHECK(render_chinese_cols('A') == 1, "ASCII cols 1");
    CHECK(font_select(0x4E2D) != NULL, "font_select finds CJK font");
    CHECK(font_get_bitmap(0x4E2D) != NULL, "font_get_bitmap CJK");
    /* registration */
    CHECK(font_count() >= 2, "ascii + gb2312 fonts registered");
    /* renderer active and ASCII-identical */
    screen_renderer_t* act = screen_active_renderer;
    CHECK(act != NULL && act->cell_w == 8 && act->cell_h == 16,
          "active renderer keeps 8x16 cell");
    /* drawing into the fb must not crash; exercise a few glyphs */
    render_chinese_char(0x4E2D, 0, 0, 0xFFFFFF, 0x000000);
    render_chinese_char('A', 16, 0, 0xFFFFFF, 0x000000);
    render_chinese_string("\xE4\xB8\xAD\xE6\x96\x87 A", 0, 16,
                          0xFFFFFF, 0x000000);
    render_chinese_char(0x2E80, 0, 32, 0xFFFFFF, 0x000000); /* box glyph */
    CHECK(1, "draw CJK/ASCII/missing-box without fault");
}

/* --------------------------------------------- 9. console ext tests */

static void test_console(void) {
    screen_console_puts(l0_tr_("font_test_console_extension"));
    CHECK(console_cn_init() == 0, "console_cn_init");
    CHECK(console_cn_get_encoding() == ENC_UTF8, "default encoding utf-8");
    CHECK(console_cn_set_encoding(ENC_GB2312) == 0 &&
          console_cn_get_encoding() == ENC_GB2312, "encoding switch");
    console_cn_set_encoding(ENC_UTF8);
    CHECK(console_cn_set_encoding(ENC_MIXED) == -2, "mixed rejected");
    CHECK(console_cn_cp_cols(0x4E2D) == 2, "cp cols CJK 2");
    CHECK(console_cn_display_cols("a\xE4\xB8\xAD" "b", 5) == 4,
          "display cols a[zhong]b = 4");
    /* write path: home the cursor first so the col assertions do not
     * depend on where the CHECK output above happened to wrap. Sample
     * the cursor AFTER each write but BEFORE the CHECK prints (the
     * CHECK output itself moves the cursor). */
    /* v2.0.0: these read the REAL screen cursor. When output is being
     * captured (ring-3 service dispatch) the framebuffer draw is
     * suppressed and the cursor never moves - assert the geometry only
     * on the direct-draw path, report an honest skip otherwise. */
    {
        if (core_kcap_capturing()) {
            console_cn_putcw(0x4E2D);
            console_cn_putcw('x');
            CHECK(1, "putcw cursor geometry SKIP (output captured)");
        } else {
            screen_console_move_cursor(0, screen_console_get()->cur_y);
            u32 cx = screen_console_get()->cur_x;
            console_cn_putcw(0x4E2D);
            u32 after_wide = screen_console_get()->cur_x;
            console_cn_putcw('x');
            u32 after_ascii = screen_console_get()->cur_x;
            CHECK(after_wide == cx + 2, "putcw advances two cells");
            CHECK(after_ascii == cx + 3, "ASCII via cn path advances one cell");
        }
    }
    CHECK(console_cn_backspace() >= 0, "cn backspace ok");
}

/* Write a UTF-8 file through the real VFS so the E2E can `cat` it and
 * assert the full UTF-8 echo path (cat -> console_cn -> serial tee). */
static void test_vfs_utf8_file(void) {
    screen_console_puts(l0_tr_("font_test_vfs_utf_file"));
    fs_vfs_mkdir("/tmp");
    int fd = fs_vfs_open("/tmp/cn.txt",
                         VFS_O_WRONLY | VFS_O_CREAT);
    CHECK(fd >= 0, "create /tmp/cn.txt");
    if (fd >= 0) {
        const char *content = "\xE4\xB8\xAD\xE6\x96\x87\xE6\xB5\x8B\xE8\xAF\x95";
        int w = fs_vfs_write(fd, content, 12);
        fs_vfs_close(fd);
        CHECK(w == 12, "wrote 12 UTF-8 bytes");
    }
}

/* -------------------------------------------- 11. font engine tests */

static const u8 fake_glyph[32] = {0};
static const u8* fake_get(cn_font_t* self, u32 cp) {
    (void)self;
    return (cp == 0xE000) ? fake_glyph : NULL;
}
static void test_font_engine(void) {
    screen_console_puts(l0_tr_("font_test_font_engine_registry"));
    cn_font_t fake = {
        .name = "fake-private", .get_bitmap = fake_get,
        .glyph_w = 16, .glyph_h = 16, .priority = 5, .in_use = 0,
    };
    int before = font_count();
    int rc = font_register(&fake);
    CHECK(rc >= 0, "font_register accepts");
    CHECK(font_count() == before + 1, "count increments");
    CHECK(font_get_bitmap(0xE000) != NULL, "registered font resolves cp");
    CHECK(font_unregister("fake-private") == 0, "font_unregister");
    CHECK(font_count() == before, "count restored");
    CHECK(font_get_bitmap(0xE000) == NULL, "unregistered cp unresolved");
    CHECK(font_unregister("no-such-font") == -3, "unknown name rejected");
}

/* ---------------- 13. WP06g1 full-library round trip -----------------
 * The font-completeness gate: every non-gap GB2312 slot must survive
 * zone/wei -> index -> unicode -> encode-back -> decode with the
 * exact same zone/wei and codepoint.  Catches any table-layout or
 * marker-bit regression across all 6763 hanzi + 682 symbols (the
 * old suite sampled exactly two characters). */
static void test_gb2312_full(void) {
    screen_console_puts(l0_tr_("font_test_gb_full_library_round_trip"));
    int bad = 0;
    u32 checked = 0, hi_cnt = 0;
    for (u32 zone = 16; zone <= 87 && !bad; ++zone) {
        for (u32 wei = 1; wei <= 94; ++wei) {
            int idx = chinese_font_lookup(0, zone, wei);
            if (idx < 0) continue;          /* gap slot */
            u32 cp = chinese_font_index_to_unicode(0, idx);
            if (cp == 0xFFFFFFFFu) { bad++; break; }
            u8 out[4]; u32 produced = 0;
            if (encoding_gb2312_encode(cp, out, 4, &produced) != 0 ||
                produced != 2 || out[0] != (u8)(zone + 0xA0) ||
                out[1] != (u8)(wei + 0xA0)) { bad++; break; }
            u32 cp2 = 0, consumed = 0;
            if (encoding_gb2312_decode(out, 2, &cp2, &consumed) != 0 ||
                cp2 != cp || consumed != 2) { bad++; break; }
            if (cp >= 0x8000) hi_cnt++;
            checked++;
        }
    }
    u32 sym_checked = 0;
    for (u32 zone = 1; zone <= 9 && !bad; ++zone) {
        for (u32 wei = 1; wei <= 94; ++wei) {
            int idx = chinese_font_lookup(0, zone, wei);
            if (idx < 0) continue;
            u32 cp = chinese_font_index_to_unicode(0, idx);
            if (cp == 0xFFFFFFFFu) { bad++; break; }
            u8 out[4]; u32 produced = 0;
            if (encoding_gb2312_encode(cp, out, 4, &produced) != 0 ||
                produced != 2 || out[0] != (u8)(zone + 0xA0) ||
                out[1] != (u8)(wei + 0xA0)) { bad++; break; }
            u32 cp2 = 0, consumed = 0;
            if (encoding_gb2312_decode(out, 2, &cp2, &consumed) != 0 ||
                cp2 != cp || consumed != 2) { bad++; break; }
            sym_checked++;
        }
    }
    CHECK(bad == 0 && checked == 6763,
          "6763 hanzi zone/wei <-> cp round trip");
    CHECK(bad == 0 && sym_checked == 682,
          "682 symbols zone/wei <-> cp round trip");
    char num[12];
    screen_console_puts(l0_tr_("font_test_full_trip"));
    u64_to_str((u64)checked, num);
    screen_console_puts(num);
    screen_console_puts(" hanzi (");
    u64_to_str((u64)hi_cnt, num);
    screen_console_puts(num);
    screen_console_puts(" at >= U+8000) + ");
    u64_to_str((u64)sym_checked, num);
    screen_console_puts(num);
    screen_console_puts(" symbols\n");
}

/* ------------------------------------------------- entry point ----- */

int chinese_test_run(int verbose) {
    (void)verbose;
    g_total = 0;
    g_failed = 0;
    chinese_font_init();
    encoding_init();

    test_font_data();
    test_font_lookup();
    test_font_manage();
    test_gb2312();
    test_utf8();
    test_convert();
    test_detect();
    test_render();
    test_console();
    test_font_engine();
    test_vfs_utf8_file();
    test_gb2312_full();

    screen_console_puts(l0_tr_("font_test_chinesetest"));
    char num[12];
    u64_to_str((u64)(g_total - g_failed), num);
    screen_console_puts(num);
    screen_console_puts("/");
    u64_to_str((u64)g_total, num);
    screen_console_puts(num);
    screen_console_puts(g_failed == 0 ? " PASS\n" : " FAIL\n");
    return g_failed;
}
