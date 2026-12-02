---
title: "v3.0.0-WP-i18n-rebase-and-json-tool — The I18N rebase and the JSON tool"
---

# v3.0.0-WP-i18n-rebase-and-json-tool: The I18N rebase and the JSON tool

## Version information

| | |
|---|---|
| **Version** | `v3.0.0-WP-i18n-rebase-and-json-tool` |
| **Build** | 551 (`git rev-list --count HEAD` 530 + offset 21) |
| **Date** | 2026-12-03 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-i18n-rebase-and-json-tool) |
| **Assets** | 4 (opencube ISO / OCSE medium / OTA package / source zip) |

## What this release changes

The system used to ship two compiled-in locales and no way to add a third.
That is a bilingual hard-code, not internationalisation. This release makes a
language **data**: a JSON file on the `/etc` volume.

## The JSON parser

`ocos/interface/l1_json.h` plus the `json-tool` L1 app implement RFC 8259
properly — nested objects and arrays to a bounded depth, all six value types,
every escape (`\"`, `\\`, `\/`, `\b`, `\f`, `\n`, `\r`, `\t`, `\uXXXX` with
UTF-16 surrogate pairs), exponents, and honest per-category errors carrying the
byte offset.

Two constraints in this environment shaped the design:

**No heap.** Ring-3 apps have no `malloc` here — their BSS is mapped per exec
and freed on exit. The caller therefore supplies an arena; running out is a
clean `L1_JSON_ERR_NOMEM`, never a crash. That is the right failure mode for a
parser reading a file off a disk.

**No floating-point ABI.** The L1 build uses `-mno-sse`, and GCC then refuses to
return or pass a `double` in a register ("SSE register return with SSE
disabled"). Numbers are represented as exact integers instead:

| field | `12.34` | `1e10` | `-7` |
|---|---|---|---|
| `is_int` | 0 | 0 | 1 |
| `neg` | 0 | 0 | 1 |
| `ll` | 12 | 1 | 7 |
| `frac6` | 340000 | 0 | 0 |
| `exp10` | 0 | 10 | 0 |

`1234567890123` survives exactly, `1e10` stays `1e10`, and no float ever
crosses the ABI.

Verified on the host: **55/55** conformance cases (26 accepted documents, 22
rejections that must fail, 7 field assertions) and **8/8** stress cases — a
depth bomb returns `DEPTH`, arena exhaustion returns `NOMEM`, an embedded
`\u0000` does not truncate the tree, big integers stay exact.

## The dynamic language registry

`core_i18n_lang.c` scans `/etc/lang` (then `/lang`) for `*.json`, reads
`{name, code, fallback, strings}`, and registers each file as a selectable
language. Lookup walks **lang → declared fallback → en → the key itself**, so an
untranslated string is visible rather than blank.

A pack lives on the `/etc` volume rather than inside the kernel image because
the linker asserts the image stays below `0x400000`, and a full-coverage pack is
about 75 KiB of JSON. Living on disk is also what makes "copy a file, get a
language" true at runtime.

`lang` gained `list`, `rescan`, `show <code>` and a bare code, on top of the
historical `en`/`zh`, which keeps its original path.

## Full text extraction

| Scope | Keys | Chinese |
|---|---|---|
| L0 kernel + services | 1008 | 1008/1008 |
| L1 apps (271) | 810 | complete |

`tools/extract_l0_text.py` walks every output sink, including lines assembled
with `strcpy`/`strcat` and the service-local `put()` / `hc_line()` helpers that
a naive grep misses. Its own re-check reports **zero** user-visible literal
sites remaining.

It also fixed a defect that reads as compliance and is not: **32 apps passed the
English sentence as the `tr_()` key** — `tr_("usage: mv <src> <dst>\n")` — and
per the documented miss semantics that prints English under *every* locale.
`tools/fix_i18n_missing_keys.py` installs real keys plus both translations.

## Live defects found while verifying

- `l0_tr_` resolved through the dynamic registry **first**, whose terminal
  fallback is the English table, so `lang zh` was answered in English before the
  zh branch was reached: the shell reported `Console output language: en`
  immediately after switching to zh, and every service string stayed English.
  The active locale now resolves first; the registry adds languages, it never
  overrides the built-in pair.
- the language-file read buffer was 64 KiB and **silently truncated** a 75 KiB
  pack, which surfaced as `invalid JSON` on a perfectly valid `ru.json`.
- OCBL baked its version through `-D` flags that are not part of the dependency
  graph, so the boot banner kept the previous release's string over a new
  kernel. A content-addressed stamp now forces the rebuild, for both flavors.

## Bench evidence

```
i18n: language packs loaded
  ru  -  Русский  (1008 strings)  /etc/lang/ru.json
ush> lang ru
Язык переключён на: ru
ush> netstat
Сетевая статистика:
  Отправлено: 0 packets, 0 bytes
  ARP-запросов: 0  ответов: 0
Сокеты:
```

The blind test ran 20 random non-interactive commands in English and in
Chinese, with one boot per locale: **19/20 pass**. The single miss is `dmesg`,
which prints the early-boot kernel log — text produced before any filesystem
exists, where the specification explicitly permits the English fallback.

## Gates

| Gate | Result |
|---|---|
| `make all` | 0 errors, 0 warnings |
| JSON conformance (host) | 55/55 |
| JSON stress (host) | 8/8 |
| Blind 20-app bilingual | 19/20 (dmesg = pre-fs log, allowed) |
| Host regression | 13 passed, up from 9 at the start of this work |
| Boot banners | OCBL / kernel / OCIRE all `... build 551` |

The 7 remaining host BUILD-FAILs are `impossible constraint in asm`: x86 inline
assembly cannot compile on this ARM64 build host, in files this release does not
touch.

## Known technical debt

| Item | Status |
|---|---|
| 82574 / i8042 datasheets | Not obtained — those paths unchanged |
| `#GP` when language switching interleaves with certain commands | Pre-existing (reproduces on the previously shipped 3.0.0 build); the blind harness boots once per locale to avoid it. Separate work package. |
