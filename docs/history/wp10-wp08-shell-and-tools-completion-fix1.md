---
title: "wp10-wp08-shell-and-tools-completion-fix1 — WP-10-wp08_shell_and_tools_completion-fix1"
---

# wp10-wp08-shell-and-tools-completion-fix1: WP-10-wp08_shell_and_tools_completion-fix1

| | |
|---|---|
| **Version** | `wp10-wp08-shell-and-tools-completion-fix1` |
| **Date** | 2026-10-04 |
| **Release** | https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/wp10-wp08-shell-and-tools-completion-fix1 |
| **Assets** | 3 |

&gt; 本页正文直接取自该 GitHub Release 的原始 body，未做改写。源码事实细节请点上方 Release 链接查看附件与讨论。

## Release notes

### WP-10-wp08_shell_and_tools_completion-fix1 - full WP-08 shell completion

Completes the WP-08 work-package spec: full line editing for both shells, the missing ush toolset (real kernel backends, no stubs), and a nano-style editor on both shells.

### 1. oc&gt; line editing (kernel)
- Up/Down history paging (32 entries, draft preserved), Left/Right/Home/End
- Ctrl+A/E (line start/end), Ctrl+U/K (kill to start/end), Ctrl+W (kill word)
- Delete, Ctrl+C cancel (prints ^C), Tab completion = command table + VFS paths

### 2. ush line editing (ring 3)
- identical key set, own implementation over SYS_GETCH (no kernel headers)

### 3. ush toolset completed (real backends)
- ln (hard links share the ramfs inode, real nlink), ln -s (resolve follows, 8-hop ELOOP)
- chmod/chown (VFS node mode/uid/gid), sed (s/old/new/g, -n Np, Nd), awk ({print $N|NF|NR})
- ping/wget/netstat/ifconfig via SYS_NETCMD -&gt; shell_execute_captured (same WP-06 code path as oc&gt;)
- ps/top/kill via SYS_PS (live scheduler task table), du recursive
- stat and env: listed in help since WP-08, now actually implemented

### 4. Editors (nano-style, both shells)
- oc&gt;: nano/vi commands (shell/editor.c: editor_open/editor_save/editor_close)
- ush: nano/vi builtins; the WP-05 edit line editor is kept unchanged

### 5. Extension interfaces 130-138
- shell_lineedit_init/history_add/history_get/cursor_move/tab_complete/ctrlc
- editor_open/editor_save/editor_close - docs/EXTENSIONS_WP10-wp08fix1.md

### Under-the-hood fixes
- user bss zeroing now goes through the frame's physical address (the old vaddr memset corrupted kernel image memory whenever bss_start landed inside the filesz page - boot #UD'ed at `run ush`)
- kernel image kept below the 0x400000 identity-window boundary (user ASes split that window; large buffers moved to kmalloc, linker.ld ASSERT guard rail)
- ush Tab-completion dirent layout matched the kernel (64-byte name)
- OTA version buffers widened to 64 bytes (the 42-char version did not fit version[32]; live checkupdate now reports "Current version is up to date.")

### Verification
- 24/24 end-to-end checks (tools/wp10_wp08fix1_test.py, real keystrokes)
- 0 errors 0 warnings; SeaBIOS (BIOS) + OVMF (UEFI) boot verified
- live OTA: QEMU + dhcp + TLS checkupdate against GitHub Pages -&gt; up to date
- regressions: WP-09 boot 18/18 + user programs, WP-10a storage suite, WP-10b e1000e+dhcp+ping, WP-10c ac97/sb16/es1370, WP-10u ab_partition 7/7 + update_status 5/5, WP-10d USB core/kbd/mouse/storage/serial/hub
- oc&gt; command count: 172 (170 unchanged + nano/vi)

ISO sha256: 6e5a9d40891f6f744583004f628a4a10358e8b3fb676f19515421c92c3df6203
SRC sha256: 66e3b98e1431cd3e759ce2d741ca07f215f49a9fc03d7bec8b26337d4f691cea
UPDATE sha256: 3a1758e658ed77ce9972e29c4c8113c08ea56aa73f4a634cd8f912d060a567ca

## 扩展接口

该 Release 的原始正文中提到了以下接口相关内容：

- ### 5. Extension interfaces 130-138

## Assets

- `opencube-wp10-wp08-shell-and-tools-completion-fix1-src.zip` — 2,258,137 B
- `opencube-wp10-wp08-shell-and-tools-completion-fix1-update.tar.gz` — 532,833 B
- `opencube-wp10-wp08-shell-and-tools-completion-fix1.iso` — 11,335,680 B

---

[← 返回历史大区索引](./index)
