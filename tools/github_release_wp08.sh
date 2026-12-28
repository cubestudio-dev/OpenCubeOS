#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 cubestudio-dev <cubestudio@qq.com>
#
# Open Cube OS — WP-08 GitHub Release helper
#
# Usage:
#   GITHUB_TOKEN="$(cat <token file, mode 600>)" bash tools/github_release_wp08.sh
#   (a file, never a literal on the command line: a command-line argument is
#   visible to every process of the host)
#
# Prerequisites:
#   - Your GitHub personal access token with repo + workflow scopes
#   - Local commit (WP-08 rename) already created
#   - Local tag `WP-08` already created
#   - ISO at $OC_ROOT/public/downloads/opencube-wp08.iso (or set ISO_LOCAL env)
#
# What this script does:
#   1. Push commit da51f46 to origin/main
#   2. Push tag WP-08 to origin
#   3. Create GitHub Release (tag=WP-08, name=WP-08, only ISO asset)
#   4. Print the Release URL

set -e
OC_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$OC_ROOT"

# ---- 0. Validate the token ----
if [ -z "$GITHUB_TOKEN" ]; then
  echo "ERROR: GITHUB_TOKEN env var not set."
  echo "       Create a token at https://github.com/settings/tokens (repo scope)."
  echo "       Then read it from a file (mode 600):"
  echo "         GITHUB_TOKEN=\"\$(cat <token file>)\" bash tools/github_release_wp08.sh"
  exit 1
fi

REPO='cubestudio-dev/OpenCubeOS'
# ISO path: default to repo-relative, override via ISO_LOCAL env if needed
ISO_LOCAL="${ISO_LOCAL:-$(cd "$(dirname "$0")/.." && pwd)/build/opencube.iso}"
TAG='WP-08'

# ---- 1. Push commit + tag to origin ----
echo "=== 1. Push commit + tag to origin ==="
# the token travels in the header git adds from its environment configuration,
# never in the URL of a push
AUTH_B64="$(printf 'x-access-token:%s' "$GITHUB_TOKEN" | base64 | tr -d '\n')"
export GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=http.extraheader
export GIT_CONFIG_VALUE_0="AUTHORIZATION: basic ${AUTH_B64}"
unset AUTH_B64
git push "https://github.com/${REPO}.git" main
git push "https://github.com/${REPO}.git" "$TAG"

# ---- 2. Create GitHub Release via REST API ----
echo ""
echo "=== 2. Create GitHub Release (tag=WP-08, name=WP-08) ==="
RELEASE_BODY='WP-08 — Complete release

## What is in WP-08
- Boot + interrupt + memory + scheduler + shell + FS + net + disk
- Complete syscall set (37 syscalls)
- Dynamic linking (ld.so, 5 relocation types, dlopen/dlsym/dlclose, ldd)
- User-space shell (ush) + 20 built-in tools + Tab completion + jobs + signals
- 7 L1 extension interfaces (items 51-57), total 57 L1 surface
- 47 audit bugs all fixed (P0=2, P1=8, P2=29, P3=8)
- Source: 25954 lines / With docs: 31534 lines
- Tests: 17/17 + 18/21 PASS
- Apache 2.0 license

## Quick start
```
qemu-system-x86_64 -m 256M -cdrom opencube-wp08.iso -boot d -no-reboot \\
  -display none -serial stdio -monitor none -vga std -snapshot

oc> run hello
oc> run ush         # user-space shell
ush> uname         # → Open Cube OS WP-08 x86_64
```

## Asset
- opencube-wp08.iso (10.29 MB, BIOS + UEFI dual boot)
  SHA256: 76b1c8517566acf4fd0340414506ec4beadd374c9b2685b8e014a2fc9ddcbf58

## Release policy
- Latest version (WP-08): ISO only
- Older versions (WP-08a, WP-08b): ISO + SRC zip
'

PAYLOAD=$(jq -n \
  --arg tag "$TAG" \
  --arg name "$TAG" \
  --arg body "$RELEASE_BODY" \
  '{tag_name: $tag, name: $name, body: $body, draft: false, prerelease: false}')

# WP-11b-fix5 (KI-WP11B-55): the Authorization header travels in a curl config
# read from a process substitution, never as a -H argument: a command-line
# argument is visible to every process of the host (`ps`).  The config file is
# an anonymous pipe, so the token is not written to disk either.
gh_curl() {  # gh_curl <extra curl args...>; prints the response
  local tok_cfg="${GITHUB_TOKEN//\\/\\\\}"      # curl config quoting: backslash and quote
  tok_cfg="${tok_cfg//\"/\\\"}"
  curl -s --config <(
      printf 'header = "Authorization: Bearer %s"\n' "$tok_cfg"
      printf 'header = "Accept: application/vnd.github+json"\n'
      printf 'header = "X-GitHub-Api-Version: 2022-11-28"\n'
    ) "$@"
}

RESP=$(gh_curl -X POST \
  -d "$PAYLOAD" \
  "https://api.github.com/repos/${REPO}/releases")

RELEASE_ID=$(echo "$RESP" | jq -r '.id')
UPLOAD_URL_TEMPLATE=$(echo "$RESP" | jq -r '.upload_url')
RELEASE_HTML_URL=$(echo "$RESP" | jq -r '.html_url')

if [ "$RELEASE_ID" = "null" ] || [ -z "$RELEASE_ID" ]; then
  echo "ERROR: Failed to create release. Response:"
  echo "$RESP" | jq .
  exit 1
fi
echo "  Release ID: $RELEASE_ID"
echo "  Release URL: $RELEASE_HTML_URL"

# ---- 3. Upload ISO asset ----
echo ""
echo "=== 3. Upload ISO asset ==="
UPLOAD_URL="${UPLOAD_URL_TEMPLATE%\{?name,label\}}"
ASSET_RESP=$(gh_curl -X POST \
  -H "Content-Type: application/octet-stream" \
  --data-binary "@$ISO_LOCAL" \
  "${UPLOAD_URL}?name=opencube-wp08.iso")

ASSET_NAME=$(echo "$ASSET_RESP" | jq -r '.name')
ASSET_SIZE=$(echo "$ASSET_RESP" | jq -r '.size')
ASSET_DL=$(echo "$ASSET_RESP" | jq -r '.browser_download_url')

if [ -z "$ASSET_NAME" ] || [ "$ASSET_NAME" = "null" ]; then
  echo "ERROR: Failed to upload asset. Response:"
  echo "$ASSET_RESP" | jq .
  exit 1
fi
echo "  Asset: $ASSET_NAME ($ASSET_SIZE bytes)"
echo "  Download URL: $ASSET_DL"

# ---- 4. Final summary ----
echo ""
echo "=== 4. Final summary ==="
echo "Tag:          $TAG"
echo "Release URL:  $RELEASE_HTML_URL"
echo "Asset:        $ASSET_NAME ($ASSET_SIZE bytes)"
echo ""
echo "Done. Open the Release page to verify:"
echo "  $RELEASE_HTML_URL"
