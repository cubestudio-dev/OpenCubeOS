#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
# Open Cube OS - fact verifier for the website and the docs (WP-11b-fix3).
#
# One gate for everything the project states as a number: the fact source
# is rebuilt from the code (tools/audit/build_fact_source.sh) and every
# surface - the website data and pages, both dictionaries, the built site,
# the root documents and their mirrors, the docs center, the history files,
# the dictionary and command pages - is reconciled against it by
# tools/audit/verify_website_facts.py.  A figure that disagrees with its
# fact fails the gate unless tools/audit/website_facts_allow.json allows it
# with a reason.  The reconciliation table is written for the release
# evidence.  --online re-checks the deployed site (after the publish).
#
# Usage:
#   tools/audit/verify_website_facts.sh [--root DIR] [--out-dir DIR]
#       [--facts FILE] [--no-build] [--online BASE-URL]
# Exit:  0 all checks pass; 2 any check fails (or the fact source does).
set -u

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT=""
FACTS=""
BUILD=1
ONLINE=""
while [ $# -gt 0 ]; do
  case "$1" in
    --root)   ROOT="$(cd "$2" && pwd)"; shift 2 ;;
    --out-dir) OUT="$2"; shift 2 ;;
    --facts)  FACTS="$2"; shift 2 ;;
    --no-build) BUILD=0; shift ;;
    --online) ONLINE="$2"; shift 2 ;;
    *) echo "usage: $0 [--root DIR] [--out-dir DIR] [--facts FILE] [--no-build] [--online BASE]" >&2; exit 1 ;;
  esac
done
[ -n "$FACTS" ] || FACTS="$ROOT/build/fact-source.json"
[ -n "$OUT" ] || OUT="$ROOT/evidence/website-facts"

if [ "$BUILD" = 1 ]; then
  echo "=== 0. fact source (the code enumeration; every figure comes from here)"
  mkdir -p "$(dirname "$FACTS")"
  if bash "$ROOT/tools/audit/build_fact_source.sh" --root "$ROOT" --out "$FACTS" \
       --help-a "$ROOT/evidence/help_a_runtime.txt" > "$ROOT/build/fact-source.log" 2>&1; then
    echo "  PASS  fact source: all internal cross-checks pass"
  else
    echo "  FAIL  fact source (internal cross-check)"
    tail -12 "$ROOT/build/fact-source.log" | sed 's/^/        /'
    exit 2
  fi
fi

ARGS=(--root "$ROOT" --facts "$FACTS" --out-dir "$OUT")
[ -n "$ONLINE" ] && ARGS+=(--online "$ONLINE")
python3 "$ROOT/tools/audit/verify_website_facts.py" "${ARGS[@]}"
rc=$?
if [ $rc -eq 0 ]; then
  echo "verify_website_facts: ALL CHECKS PASS ($OUT/reconciliation.md)"
else
  echo "verify_website_facts: FAILURES - see the lines above and $OUT/reconciliation.md"
fi
exit $rc
