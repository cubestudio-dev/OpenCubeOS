# 历史二进制资产清单（TM-VM 时光机）

工作包：WP-happy-new-year-2027 ｜ 角色：历史二进制资产管理员
日期：2026-12-05 ｜ 资产目录：`ocos/l1apps/tm-vm/assets/`

所有结论均来自本次实际执行的命令。`file` 在本机不存在，一律用 `readelf`。

---

## 1. 验真：wp01..wp07

### 1.1 ELF 头（`readelf -h`）

7 个版本全部为 **ELF64 / EXEC / X86-64**，各有 2 个 program header：

| 版本 | Class | Type | Machine | Entry point | ELF 字节 |
|---|---|---|---|---|---|
| wp01 | ELF64 | EXEC | X86-64 | `0x101b10` | 66336 |
| wp02 | ELF64 | EXEC | X86-64 | `0x103f20` | 157336 |
| wp03 | ELF64 | EXEC | X86-64 | `0x1069b0` | 67232 |
| wp04 | ELF64 | EXEC | X86-64 | `0x10a000` | 100352 |
| wp05 | ELF64 | EXEC | X86-64 | `0x112060` | 142712 |
| wp06 | ELF64 | EXEC | X86-64 | `0x111520` | 140696 |
| wp07 | ELF64 | EXEC | X86-64 | `0x120440` | 215272 |

原始输出样例（wp01）：

```
Class:                             ELF64
Type:                              EXEC (Executable file)
Machine:                           Advanced Micro Devices X86-64
Entry point address:               0x101b10
Number of program headers:         2
```

### 1.2 PT_LOAD 段（`readelf -lW`）

每个版本都是两个 PT_LOAD：`R E`（代码+只读）与 `RW`（数据），第二段均为 `memsz ≫ filesz`（.bss）。

| 版本 | LOAD# | offset | vaddr | filesz | memsz | flags |
|---|---|---|---|---|---|---|
| wp01 | 0 | 0xc0 | 0x100000 | 0x2ffe (12286) | 0x2ffe | R E (5) |
| wp01 | 1 | 0x4000 | 0x103000 | 0x88 (136) | 0x10000 | RW (6) |
| wp02 | 0 | 0xc0 | 0x100000 | 0x7938 (31032) | 0x7938 | R E (5) |
| wp02 | 1 | 0x8940 | 0x107940 | 0x88 (136) | 0x176c0 | RW (6) |
| wp03 | 0 | 0xc0 | 0x100000 | 0xa7d8 (42968) | 0xa7d8 | R E (5) |
| wp03 | 1 | 0xb7e0 | 0x10a7e0 | 0x88 (136) | 0x3a820 | RW (6) |
| wp04 | 0 | 0xc0 | 0x100000 | 0x11c38 (72760) | 0x11c38 | R E (5) |
| wp04 | 1 | 0x12c40 | 0x111c40 | 0x8c (140) | 0x3e3c0 | RW (6) |
| wp05 | 0 | 0xc0 | 0x100000 | 0x1aa90 (109200) | 0x1aa90 | R E (5) |
| wp05 | 1 | 0x1baa0 | 0x11aaa0 | 0x1a4 (420) | 0x45560 | RW (6) |
| wp06 | 0 | 0xc0 | 0x100000 | 0x19f10 (106256) | 0x19f10 | R E (5) |
| wp06 | 1 | 0x1af20 | 0x119f20 | 0x1a4 (420) | 0x620e0 | RW (6) |
| wp07 | 0 | 0xc0 | 0x100000 | 0x2a168 (172392) | 0x2a168 | R E (5) |
| wp07 | 1 | 0x2b180 | 0x12a180 | 0x1a4 (420) | 0x70e80 | RW (6) |

原始输出样例（wp01）：

```
  LOAD           0x0000c0 0x0000000000100000 0x0000000000100000 0x002ffe 0x002ffe R E 0x40
  LOAD           0x004000 0x0000000000103000 0x0000000000103000 0x000088 0x010000 RW  0x1000
```

### 1.3 版本字符串出处（源码 `file:line`）

| 版本 | 文件:行 | 内容 |
|---|---|---|
| wp01 | `src_wp01/kernel/kmain.c:75` | `oc_console_puts("Open Cube OS  [WP-01]");` |
| wp02 | `src_wp02/kernel/kmain.c:77` | `oc_console_puts("Open Cube OS  [WP-02]");` |
| wp03 | `src_wp03/kernel/kmain.c:81` | `oc_console_puts("Open Cube OS  [WP-03]");` |
| wp04 | `src_wp04/kernel/kmain.c:94` | `oc_console_puts("Open Cube OS  [WP-04]");` |
| wp05 | `src_wp05/kernel/kmain.c:101` | `oc_console_puts("Open Cube OS  [WP-05]");` |
| wp06 | `src_wp06/kernel/kmain.c:104` | `oc_console_puts("Open Cube OS  [WP-06]");` |
| wp07 | `src_wp07/kernel/kmain.c:115` | `oc_console_puts("Open Cube OS  [WP-07]");` |

（另有头部注释 `/* Open Cube OS — WP-0N` 于各 `kernel/types.h:2`。）

**交叉验证**：上述 7 条 banner 字符串在对应 ELF 二进制中均能命中（`b'Open Cube OS  [WP-0N]' in elf_bytes == True`，见 §4 脚本输出），说明源码与产物一致，不是同名不同版。

### 1.4 ISO 内 `boot/opencube.elf` 的 sha256

从 7 个 ISO 中用 `xorriso -osirrox` 提取后实测，并与 `/tmp/tmassets` 暂存副本逐字节比对——**7/7 完全一致**：

| 版本 | sha256（`boot/opencube.elf`） | 与暂存副本 |
|---|---|---|
| wp01 | `81541abd14fcf694261b435202027e9bedb9cd340f61ebf7d6535758d137b644` | SAME |
| wp02 | `26020c7c09b02ca1048d40b501da56891c2073c0d45958eadce19d6417f97fef` | SAME |
| wp03 | `db146639d1e755b249560c3ec88468320f4d43f2ce3bdc8c61f2735269e1b3d7` | SAME |
| wp04 | `c1abfc90b3328d25c583f0ee2bb9a5379aa6a553d0d67936b9f3e35b6b576f82` | SAME |
| wp05 | `05d874c92038a348fbfd6687fe720dbcbf29f6fd93874eae43d9b3ca49aafae0` | SAME |
| wp06 | `3cb27fe057176d6f77dd85c5b2c5c5b5190207f5da977a096e7ce59dd42fa9e6` | SAME |
| wp07 | `7a6230ed88a8741c7d7b4e19d38d85908e84caf326d4d514fa03a09341e59e83` | SAME |

---

## 2. 能力判定：键盘 与 网络

### 2.1 键盘输入

判定依据：`src_wpNN/kernel/kmain.c` 是否调用 `oc_keyboard_init()` / `oc_serial_in_init()` / `oc_console_in_init()`。

| 版本 | 键盘 | 依据 |
|---|---|---|
| wp01 | **无** | kmain.c 里**没有** `keyboard`/`serial_in`/`console_in` 的 include 与 init 调用；只有 `serial_init()`（第 39 行定义、第 83 行调用）与 `oc_console_init()`（第 119 行）——即**只能输出，不能交互输入** |
| wp02 | **有** | `kmain.c:339 oc_keyboard_init();` / `:342 oc_serial_in_init();` / `:345 oc_console_in_init();` |
| wp03 | 有 | `kmain.c:578/580/582` 同上三连 |
| wp04 | 有 | include 于 `:27-29`，读行于 `:876` |
| wp05 | 有 | include 于 `:27-29`，读行于 `:1020` |
| wp06 | 有 | `kmain.c:1110/1112/1114` 三连 |
| wp07 | 有 | include 于 `:27-29`，读行于 `:1070` |

**二进制交叉验证**（`strings | grep -icE 'keyboard|scancode|PS/2|i8042'`）：
`wp01 = 0` 命中，`wp02 = 27`，`wp06 = 12` —— 与源码判定一致。

### 2.2 网络

判定依据：是否存在 `kernel/net.c`，以及 kmain 是否调用 `net_init()`。

| 版本 | 网络 | 依据 |
|---|---|---|
| wp01 | **无** | 无 `kernel/net.c`；kmain 中 `net_init` 出现 0 次；全 `kernel/` 目录 grep `net_init|net_send|e1000` 无命中 |
| wp02 | 无 | 无 `kernel/net.c`，`net_init` 0 次 |
| wp03 | 无 | 同上 |
| wp04 | 无 | 同上 |
| wp05 | 无 | 同上 |
| wp06 | **有** | `kernel/net.c`（2640 行）；`kmain.c:1230 net_init();` |
| wp07 | 有 | 有 `kernel/net.c`；kmain 调用 `net_init` |

**二进制交叉验证**（`strings | grep -icE 'e1000|net_init|ARP|DHCP'`）：
`wp06 = 37` 命中，`wp01 = 0` —— 与源码判定一致。

---

## 3. 产出资产（仅 wp01 / wp02 / wp06）

目录：`ocos/l1apps/tm-vm/assets/`

**载荷构造方式**：用 `python3` + `struct` 直接解析 ELF program header 表，
取所有 `PT_LOAD` 段的**文件内容**（`[p_offset, p_offset+p_filesz)`），
按 `p_vaddr` 升序**原样拼接**。未使用 `objcopy`（会重排/改动布局）。
`.json` 里的 `segments[].offset` 是该段在这份 `.bin` 内的起始偏移。

| 资产 | .bin 字节 | payload_sha256 | elf_sha256 |
|---|---|---|---|
| `wp01.bin` | **12422** | `8c2d618cb6fa5064efd4198bbf32e4e7ed3a45555765dbab6ea1f9af2e2628f3` | `81541abd14fcf694261b435202027e9bedb9cd340f61ebf7d6535758d137b644` |
| `wp02.bin` | **31168** | `f6d547442c4c6df79999852831bcbbc3480394f4c400408593d3254e47dd5696` | `26020c7c09b02ca1048d40b501da56891c2073c0d45958eadce19d6417f97fef` |
| `wp06.bin` | **106676** | `1464b8792fde772a3733a05bdeaaba8a978567fe0b7470c90f5e1e28edc0ad83` | `3cb27fe057176d6f77dd85c5b2c5c5b5190207f5da977a096e7ce59dd42fa9e6` |

配套 `wp01.json` / `wp02.json` / `wp06.json` 字段：`name, version, entry, segments[], payload_size, payload_sha256, elf_sha256, source_iso, has_keyboard, has_network, boot_string`，
另附两个自查字段：`boot_string_in_payload`（实测该字符串能否在载荷中命中）、`elf_bytes`。

**boot_string 出处**（真实取自源码且实测存在于载荷）：

| 资产 | boot_string | 源码出处 | 在载荷中 |
|---|---|---|---|
| wp01 | `Open Cube OS  [WP-01]` | `src_wp01/kernel/kmain.c:75` | True |
| wp02 | `Open Cube OS  [WP-02]` | `src_wp02/kernel/kmain.c:77` | True |
| wp06 | `Open Cube OS  [WP-06]` | `src_wp06/kernel/kmain.c:104` | True |

**往返校验**：用 `.bin` + `.json` 逐段切回，与原始 ELF 对应 `p_offset` 处字节逐字节比对 —— `wp01/wp02/wp06` 全部 **round-trip OK**。

---

## 4. 载荷大小统计

| 版本 | ELF 字节 | PT_LOAD 载荷字节 | 段数 | entry |
|---|---|---|---|---|
| wp01 | 66336 | **12422** | 2 | `0x101b10` |
| wp02 | 157336 | **31168** | 2 | `0x103f20` |
| wp03 | 67232 | 43104 | 2 | `0x1069b0` |
| wp04 | 100352 | 72900 | 2 | `0x10a000` |
| wp05 | 142712 | 109620 | 2 | `0x112060` |
| wp06 | 140696 | **106676** | 2 | `0x111520` |
| wp07 | 215272 | 172812 | 2 | `0x120440` |

说明：载荷总量远小于 ELF 体积，差额是 ELF 头、program header 表、节头表、符号/调试信息；这些在运行时都不需要。
注意 `memsz` 总和远大于 `filesz` 总和（各版差别从 64 KiB 到 450 KiB），那部分由 TM-VM 在装载时按 `memsz` 零填充。

---

## 5. 边界与未做的部分

- 本次只为 **wp01 / wp02 / wp06** 三个版本产出资产（按任务要求）。wp03/wp04/wp05/wp07 仅做验真与统计，未生成 `.bin`。
- 未修改除 `ocos/l1apps/tm-vm/assets/` 与 `evidence/wp-happy-new-year-2027/` 以外的任何文件。
- 未运行 TM-VM 解释器本身（由主代理负责），因此"载荷能否被正确执行"不在本清单结论内；
  这里只保证**载荷与历史 ELF 的 PT_LOAD 内容逐字节一致**。
