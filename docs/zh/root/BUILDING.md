<!-- SPDX-License-Identifier: Apache-2.0 -->
<!-- GENERATED zh mirror of the repository-root BUILDING.md - maintained by
     tools/docs/gen_zh_root.py (translation memory tools/docs/zh_root_tm.json);
     the source of truth is the root file. Entries: 14, translated in full: 13,
     title only: 1, body only: 0, English verbatim: 0, source already Chinese: 0 -->

# 构建 Open Cube OS

以下每一项都是可执行的现实：文件名、目标与检查都来自 `Makefile`、`tools/build.sh`、`build.ps1` 与 CI 流水线（`.github/workflows/build.yml`）。

## 你得到什么

| 目标      | 产出                                        |
|-------------|-------------------------------------------------|
| `make kernel` | `build/opencube.elf`——内核 ELF（0 警告，`-Wall -Wextra -Werror`） |
| `make iso`  | `build/opencube.iso`——混合 BIOS+UEFI 可启动 ISO |
| `make src-zip` | `dist/OpenCubeOS-<version>-src.zip`——确定性源码 zip |
| `make ota`  | `dist/OpenCubeOS-<version>-update.tar.gz`——OTA 更新包 |
| `make all`  | 内核 + ISO + SRC zip + OTA                    |
| `make test` | 宿主机侧单元测试（`tools/run_host_tests.py`） |
| `make reproducible-check` | 两次干净构建，逐字节相同的 ELF |
| `make api-docs` | 真实代码树的文档数据（`docs/data/*.json`） |

一键入口：`tools/build.sh`（Linux；同样的目标名，外加依赖
检测和 `--install`）、`build.ps1`（Windows，经 WSL2 /
MSYS2）。

## Linux

### 依赖

`gcc, ld (binutils), nasm, grub-mkimage (grub-common), xorriso,
mtools (mformat/mcopy), python3, zip`。

`tools/build.sh` 会检查它们并打印缺失项的确切 Debian 包名；
你是 root 时 `tools/build.sh --install` 用 apt 安装。构建
ISO 还需要 GRUB 模块树（`i386-pc` 用 `grub-pc-bin`、
`x86_64-efi` 用 `grub-efi-amd64-bin`）和 `grub-common` 的
`unicode.pf2`。

QEMU 测试：`qemu-system-x86`、`seabios`、`ipxe-qemu`、`ovmf`
（UEFI）。在 Debian/Ubuntu 宿主机上：

```
sudo apt-get install gcc nasm xorriso mtools \
     grub-common grub-pc-bin grub-efi-amd64-bin zip python3 \
     qemu-system-x86 ovmf
```

### 构建

```
git clone https://github.com/cubestudio-dev/OpenCubeOS.git
cd OpenCubeOS
tools/build.sh        # = make all
# or step by step:
make -j"$(nproc)" kernel
make iso
```

版本横幅来自 Makefile 中的 `OC_RELEASE_VERSION`（可用 `make OC_RELEASE_VERSION=<string>` 覆盖；Makefile 中的值就是已发布的版本——规则见 `docs/release/versioning.md`）。构建号是提交数加上 +21 的对齐偏移（见 Makefile 中的说明），因此公开序列始终保持在已公布的 274 之上。

### 启动与测试

```
make run-bios     # QEMU legacy BIOS boot
make run-uefi     # QEMU UEFI boot (OVMF)
make test         # host unit tests
make shot-bios    # boot screenshot capture
```

开启网络：加上 `-netdev user,id=n1 -device e1000,netdev=n1`（`run-bios` 目标已经这样做了），然后在客户机内执行 `dhcp`。

### 可复现验证

```
make reproducible-check
# reproducible-check: PASS - ELF byte-identical across two clean builds
```

确定性来源（均已在代码树内验证）：没有 `__DATE__`/`__TIME__`/`__TIMESTAMP__` 宏，`grub-mkimage` 对相同输入的输出稳定，链接顺序固定，`strip --strip-debug` 会移除带路径的节。SRC zip 按其构造方式就是确定性的（`git archive`：树顺序、提交的 mtime、索引中的权限）。OTA 包中含有以 UTC 表示的构建日期——它在一天之内可逐字节复现，这就是文档所载明的保证。

`SOURCE_DATE_EPOCH` 在导出后会被遵从，并被转发给各打包子工具。

### 交叉编译（ARM64 / RISC-V 上线 shell）

```
make ARCH=arm64    # build/arch/arm64/opencube-arm64.elf (PL011 UART shell)
make ARCH=riscv    # build/arch/riscv/opencube-riscv.elf (NS16550A UART shell)
```

这些是真实的裸机上线 shell：带真除数编程的 PL011 /
NS16550A UART、ARM 通用定时器 / RISC-V CLINT mtime
计数器，以及 1 秒心跳——横幅与递增的心跳在 QEMU 中实测
验证（`qemu-system-aarch64 -M virt`、
`qemu-system-riscv64 -M virt`）。完整内核特性集仅限
x86_64。

交叉工具链包（Debian）：
`gcc-aarch64-linux-gnu binutils-aarch64-linux-gnu`、
`gcc-riscv64-linux-gnu binutils-riscv64-linux-gnu`、
`qemu-system-arm`、`qemu-system-misc`。

## Windows

`build.ps1`（PowerShell）按以下顺序，从最佳可用环境把构建转发给同一个 Makefile：

1. **WSL2**（推荐）——带有上述 Linux 依赖项的 Debian/Ubuntu WSL 发行版。脚本用 `wslpath` 转换 Windows 路径，并在 WSL 内运行 `make`。
2. **MSYS2**——本地安装的 MSYS2，其 PATH 上有 `mingw-w64` gcc、nasm、mtools、xorriso、grub 软件包。
3. 否则，脚本会打印需要安装的确切软件包，并以非零值退出。

```
powershell -ExecutionPolicy Bypass -File build.ps1            # full pipeline
powershell -ExecutionPolicy Bypass -File build.ps1 iso        # kernel + ISO
```

## 多配置构建

```
make defconfig          # write .config (TUI=n, block drivers y)
make menuconfig         # interactive configurator (tools/oc_menuconfig.sh)
make CONFIG_TUI=h       # one-shot override (tri-state: y / h / n)
```

可选项：`CONFIG_TUI`（三态）、`CONFIG_NVME`、`CONFIG_AHCI`、`CONFIG_VIRTIO_BLK`。`CONFIG_CHINESE` 已不复存在（自 WP-03 起，CJK 显示流水线始终会被编译进来；2.x 的那些开关对已成为历史）。

`CONFIG_TUI` 以三种状态控制整个 TUI 平面（`services/tui` 的 L0 主体 + 9 个 `tui*` L1 应用）：

| 状态 | 是否构建？ | 是否列出（`help -a`） | 直接调用（`tui-ext`） |
|-------|--------|--------------------|--------------------------|
| `n`（默认） | 否——`services/tui/src` 被过滤掉，`gen_userprogs.py` 跳过这 9 个应用文件夹（镜像、注册表条目和 i18n 资源全部消失） | 不存在 | `command not found`（从未注册） |
| `h` | 是 | 隐藏（`k_hidden[]`，全部 9 个条目） | 被拦截：`<name>: entry hidden by build configuration (CONFIG_TUI)` + `command not found` |
| `y` | 是 | 全部 9 个都列出 | 运行 |

`h` 拦截位于 execve 解析的汇集处（`core_userprog_lookup` + `sys_execve`），因此每一条直接调用路径（shell、作业 API、远程执行）都由同一项策略覆盖；消息经系统 i18n 表（`get_text`、`MSG_TUI_ENTRY_BLOCKED`）渲染，并遵循 `lang en|zh`。翻转这个开关会自动重新生成程序注册表（由 cmp 守护的值戳驱动 `userprogs_data.h`），所以在 `n` 代码树上执行 `make kernel CONFIG_TUI=y` 一条命令即可。块设备驱动的各个开关保持不变：`CONFIG_NVME=n` 等会丢弃驱动目标文件，并以存根替代其 init（config_gen.h），操作编号保持稳定，而且被关闭的路径是真正被过滤掉的代码，而不是被删除的代码。

## 构建缓存

编译缓存（`tools/oc_cc.sh`）按内容寻址：键为编译器标识 + 完整标志 + 源文件以及每个头文件依赖项的内容哈希。在 Release 代码树上实测：冷态 46.6 s -> 热态 14.4 s（186/186 个目标文件命中，3.2x），热态输出与冷态逐字节相同。缓存控制：`make cache-stats`、`make cache-clear`。

## 可脚本化的构建 API

`tools/build.sh` 以可 source 的函数形式公开自己的流水线（`build_all`、`build_iso`、`config_load`、`cache_lookup`、`cross_compile`、...），并由 `tools/build.sh api-selftest` 验证规格所规定的 8 个接口。Release 脚本和 CI 组合使用这些函数，而不是解析 make 的输出。

## CI

`.github/workflows/build.yml` 在每次向 `main` 的推送和 PR 上
运行：检出（完整历史 + tag，`git describe` 得以喂给版本
横幅）、依赖安装、内核（`-Wall -Wextra -Werror`）、混合
ISO、确定性 SRC zip、OTA 包、宿主机测试套件、工件
摘要 + 上传，以及可复现性门禁。QEMU 启动与 E2E
套件是发布宿主机的活动（它们需要持久的 /etc
卷夹具）——完整发布门禁见 `docs/release/`。

## 故障排查

- **`grub-mkimage: cannot open ... unicode.pf2`**——字体在
  `grub-common` 里；若你的发行版拆分了它，把 `OC_TOOLS`
  指向包含 `usr/share/grub/unicode.pf2` 的目录树。
- **`src-zip: not a git checkout`**——确定性源码 zip
  需要 git 元数据；从克隆构建，或用 `make dist` 走基于
  tar 的普通回退。
- **QEMU 找不到固件**——`OC_TOOLS` 重定位整个
  工具链；QEMU 的 datadir 会在 `$OC_TOOLS/usr/share/qemu`
  和 `$OC_TOOLS/share/qemu` 下探测。
- **很新的 GCC/binutils 上的 `setc` / `packed-member` 构建
  错误**——已在树内修复；更新越过 CI 绿提交 `fc4e5a5`。
