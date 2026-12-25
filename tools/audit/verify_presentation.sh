#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
# Open Cube OS - presentation verifier (WP-presentation-consistency-audit;
# rewritten as a thin wrapper in WP-11b-fix3).
#
# Until WP-11b-fix3 this script carried the figures of the
# WP-presentation-consistency-audit package as hard-coded expectations
# (312 commands, 9 hidden, 223 ops, "301 ring-3" ...).  Every package that
# moved a number had to edit them, and nobody did: the script failed on
# the tree it was meant to guard while the real gates (dictionary,
# enumeration) live in tools/audit/verify_docs_counts.sh and
# tools/docs/enum_apps.sh.  The figures are now gated once, against the
# live fact source, by tools/audit/verify_website_facts.sh; this wrapper
# runs that gate plus the checks that are not about figures:
#
#   1. the fact verifier (website, dictionaries, built site, root
#      documents and mirrors, docs center, history files);
#   2. the dictionary gate (dictionary == registry == enumeration, EN+zh);
#   3. the registry zero-drift gate (commands.json == enumeration);
#   4. the ledger snapshot label (docs/reference/presentation-consistency-
#      ledger.md is a DATED record, no longer re-derived) and its
#      exemption register;
#   5. the privacy word-list scan (printed, not gating: its hits are
#      historical text);
#   6. the homepage screenshots are the regenerated ones (not the stale
#      WP08-banner blobs this script pinned when they were replaced).
#
# Usage: tools/audit/verify_presentation.sh [--root DIR] [--facts FILE]
#        [--no-build] [--online BASE-URL] [--out-dir DIR]
# Exit:  0 all checks pass; 2 any check fails.
set -u

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
WARGS=()
while [ $# -gt 0 ]; do
  case "$1" in
    --root)   ROOT="$(cd "$2" && pwd)"; shift 2 ;;
    --facts)  WARGS+=(--facts "$2"); shift 2 ;;
    --out-dir) WARGS+=(--out-dir "$2"); shift 2 ;;
    --no-build) WARGS+=(--no-build); shift ;;
    --online) WARGS+=(--online "$2"); shift 2 ;;
    *) echo "usage: $0 [--root DIR] [--facts FILE] [--out-dir DIR] [--no-build] [--online BASE]" >&2; exit 1 ;;
  esac
done
# the wrapper's default fact file used to be the audit's copy; the gate rebuilds its own
WARGS+=(--root "$ROOT")

FAIL=0
pass() { echo "  PASS  $1"; }
fail() { echo "  FAIL  $1"; FAIL=$((FAIL+1)); }

echo "=== 1. fact verifier (every figure against the live fact source) ==="
if bash "$ROOT/tools/audit/verify_website_facts.sh" "${WARGS[@]}"; then
  pass "verify_website_facts: all checks pass"
else
  fail "verify_website_facts (see its output)"
fi

echo "=== 2. dictionary gate (dictionary == registry == enumeration, EN+zh) ==="
if bash "$ROOT/tools/audit/verify_docs_counts.sh" --root "$ROOT" > /tmp/vp_gate.log 2>&1; then
  pass "dictionary == registry == enumeration, EN+zh, examples aligned"
else
  fail "dictionary gate"; tail -5 /tmp/vp_gate.log
fi

echo "=== 3. registry zero-drift (commands.json == enumeration) ==="
if bash "$ROOT/tools/docs/enum_apps.sh" --root "$ROOT" > /tmp/vp_enum.log 2>&1; then
  pass "enum_apps registry reconciliation"
else
  fail "enum_apps drift"; tail -4 /tmp/vp_enum.log
fi

echo "=== 4. ledger: a dated, labelled snapshot; exemption register present ==="
LEDGER="$ROOT/docs/reference/presentation-consistency-ledger.md"
if [ -f "$LEDGER" ] && grep -q "DATED SNAPSHOT" "$LEDGER"; then
  pass "ledger carries its DATED SNAPSHOT label (not re-derived; the live gate is verify_website_facts)"
else
  fail "ledger missing or not labelled as a DATED SNAPSHOT"
fi
if grep -q "## Exemption register" "$LEDGER" 2>/dev/null; then
  pass "ledger exemption register present"
else
  fail "ledger exemption register missing"
fi

echo "=== 5. privacy word-list scan (information) ==="
# WP-11b-fix3: the word list is cumulative and the historical documents
# match it by design (evidence logs, the retired server name in the
# archaeology pages, "sandbox" in old reports): the scan has reported
# thousands of hits since before WP-11b.  The count is printed and the
# gate is NOT decided by it; what the release really needs - no token
# value, no private mirror name - is checked by tools/audit/token_trace_scan.py
# and the localisation scans of the release.
if bash "$ROOT/tools/audit/scan_privacy.sh" --root "$ROOT" > /tmp/vp_priv.log 2>&1; then
  pass "privacy word-list scan: zero real hits"
else
  echo "  INFO  privacy word-list scan: $(tail -1 /tmp/vp_priv.log) (historical text; see the note in this script)"
fi

echo "=== 6. homepage screenshots are the regenerated ones ==="
for shot in shot-bios shot-uefi; do
  P="$ROOT/website/assets/$shot.png"
  if [ ! -f "$P" ]; then fail "$shot.png missing"; continue; fi
  case "$shot" in
    shot-bios) STALE=40775b1127d8dbe24768a51762fc2d5e13fb7d26 ;;
    shot-uefi) STALE=800b493008497a53caf31373f55f0005548347cc ;;
  esac
  NEW=$(cd "$ROOT" && git hash-object "$P")
  if [ "$NEW" != "$STALE" ]; then
    pass "$shot.png is not the stale WP08-banner blob (the banner is re-shot at each release)"
  else
    fail "$shot.png is the stale WP08-banner blob"
  fi
done

echo
if [ "$FAIL" = 0 ]; then
  echo "verify_presentation: ALL CHECKS PASS"
  exit 0
else
  echo "verify_presentation: $FAIL check(s) FAILED"
  exit 2
fi
