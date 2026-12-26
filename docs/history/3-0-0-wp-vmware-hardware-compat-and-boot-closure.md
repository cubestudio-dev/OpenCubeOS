---
title: "v3.0.0-WP-vmware-hardware-compat-and-boot-closure — VMware 硬件兼容与引导闭环"
---

# v3.0.0-WP-vmware-hardware-compat-and-boot-closure: VMware 硬件兼容与引导闭环

## 版本信息

| | |
|---|---|
| **Version** | `v3.0.0-WP-vmware-hardware-compat-and-boot-closure` |
| **Date** | 2026-12-02 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-vmware-hardware-compat-and-boot-closure) |
| **Assets** | 4 个附件（opencube ISO / OCSE 镜像 / OTA 更新包 / 源码包） |
| **源码规模** | 195,834 行 / 896 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 54 个 `SYS_*` |
| **L1SVC 面** | 20 个类别 / 243 个 `L1SVC_*` 标识 |

## 新增内容

- **`make test-vmware-sim`** —— 按现场 `.vmx` 构造的 VMware 硬件模拟验收台。参数：
  `-machine pc-q35-8.2`、`-cpu Nehalem,-avx,-avx2,-bmi1,-bmi2,-fma`、`-smp 1`、`-m 256`、
  IDE 磁盘 + IDE 光驱、`-global VGA.vgamem_mb=256`、`-device e1000`，
  **刻意不加 `-enable-kvm`**（因为现场 `vmware.log:919` 显示客户机运行在 `mode Emulation`）。
- **`make test-vmware-sim-disk`** —— 同一验收台，但针对装盘后的硬盘引导，
  用于覆盖 OCSE → 重启 → MBR → OCBL → OCOS 的完整闭环。
- 验收台对串口记录做断言：到达 `ush>`、无 `#DF`、无 `KERNEL PANIC`，
  因此被测试的是严格情形而不是宽容情形。

## 修复内容

### 核心修复：OCBL 在 VMware 下的 `#DF` 双故障

**现象**（现场串口日志）：硬盘引导时，OCBL 已经完成驱动器扫描、列出两个载荷，
随后崩溃在菜单绘制之前：

```
[b2a] hd 0x80 LBA0:FAFC31C08ED0BC00 sig=AA55
[b2a] scanning BIOS drives (boot=0x80)
  drive 0x80: 16777216 sectors x 512 B
[scan] entries: 2
  [0] OCOS: Open Cube OS (hd0 p1)  path=/boot/opencube.elf size=2265416
  [1] OCIRE: OCIRE recovery (hd0 p1)  path=/boot/ocire.elf size=388056
[ocbl] CPU exception 8 (#DF double-fault) at rip=0x0000000000010F72
       - the IDT caught it; halting (no reset loop)
```

**定位**：`rip=0x10F72` 反汇编为

```asm
0000000000010f40 <ocbl_vga_clear>:
  10f6e:  mov %dx,-0x4(%rax)
  10f72:  mov %cx,-0x2(%rax)      ; ← #DF 崩在这里
  10f76:  cmp $0xb8fa0,%rax
  10f7c:  jne 10f60
```

即 `ocbl_vga_clear()` 对 `0xB8000` 的第一次写入。

**根因**：磁盘完好（MBR 签名 `AA55`、两个载荷都在），被拒绝的是这次写入本身。

QEMU 与 VMware 的 E820 客户机内存图不同：

| 项 | QEMU q35 | VMware |
|---|---|---|
| `[0]` 可用低内存 | `0x0 ~ 0x9FC00` | `0x0 ~ 0x9F800` |
| `[2]` 额外保留区 | 无 | **`0xDC000 ~ 0x100000`** |
| 条目总数 | 8 | **11** |

`0xB8000`（736 KB）落在传统 VGA/BIOS 保留区内。QEMU 的 EPT 放行该写，
**VMware 的 EPT 按自身内存图拒绝**。OCBL 恒等映射了 4 GiB，所以**查页表会通过**
——只有真正写入才会暴露；而 OCBL 没有 `#PF` 修正表可跳过故障指令，
页错误处理自身再次故障，升级为 `#DF`。

**修复**：不再猜测，改为向固件查询当前视频模式：

```c
static int vga_direct_ok(void)
{
    if (g_vga_ok >= 0) return g_vga_ok;
    ocbl_bios_regs_t r = {0};
    r.eax = 0x0F00u;                    /* AH=0F get current video mode */
    ocbl_bios_int(0x10, &r);
    u8 mode = (u8)(r.eax & 0xFF);
    g_vga_ok = (mode == 3 || mode == 2) ? 1 : 0;
    return g_vga_ok;
}
```

三处渲染函数 `ocbl_vga_clear()` / `ocbl_vga_puts()` / `ocbl_vga_padline()`
全部加守卫。不可直写时降级到 BIOS 视频调用：

| BIOS 调用 | 用途 |
|---|---|
| `int 10h AH=06h` | 清窗（AL=0 清空 ±BH 填充属性） |
| `int 10h AH=02h` | 定位光标 |
| `int 10h AH=09h` | 写字符 + 属性 |

**为什么 BIOS 调用是安全的**：它们走 `0x40000` 的实模式 trampoline，
该地址在固件自己的常规内存区（BIOS 数据区与 EBDA 都在低 640 KB 顶部，远高于 `0x40000`），
不受 EPT 对 VGA 保留区的限制。现场日志已经证明 `int 10h` 在 VMware 上是成功的
——菜单在故障之前已经走到了倒计时。

**为什么不用写探测**：探测所用的正是会 `#DF` 的那条写指令，
且 OCBL 没有 `#PF` 修正表可以跳过故障指令。

## 实机截图

![VMware 模拟环境启动到 ush](./3_0_0_WP_vmware_hardware_compat_and_boot_closure.png)

*上图：`make test-vmware-sim` 环境下启动进入 `ush>` 提示符。*

![VMware 模拟环境 OCSE 装盘后硬盘引导](./3_0_0_WP_vmware_hardware_compat_and_boot_closure-2.png)

*上图：OCSE 装盘完成后断开光驱、从硬盘引导，
`flavor: mbr` → 菜单 → `ush>` 全程畅通，无 `#DF`。*

> **诚实说明**：以上截图来自 **QEMU 模拟环境**（`make test-vmware-sim`），
> **不是 VMware 实机**。我们已"声明是在模拟环境下验证"。
> 实机验证请按 `docs/VMware-验证清单.md` 执行。

## 拓展接口

本包**不新增 L1 业务接口**（规约第七章明确）。改动集中在引导层内部：

| 接口 | 类型 | 变化 |
|---|---|---|
| `ocbl_plat_con_init()` | OCBL 内部 | 逻辑不变，但内部走到带守卫的渲染路径 |
| `ocbl_vga_clear()` | OCBL BIOS 内部 | 新增 `vga_direct_ok()` 守卫 |
| `ocbl_vga_puts()` | OCBL BIOS 内部 | 直写失败时逐字符走 `int 10h AH=02h/09h` |
| `ocbl_vga_padline()` | OCBL BIOS 内部 | 直写失败时走 `int 10h AH=06h` 清窗 |
| `make test-vmware-sim` | 构建接口 | **新增** |

`SYS_*` 与 `L1SVC_*` 面**零变化**。

## 打下的基础

- **引导层有了"探测后降级"的模式**：不再假设显存可写，
  而是先问固件再决定路径。这个模式可以推广到其它"QEMU 宽容但真机严格"的设备。
- **验收台有了 VMware 形状**：`make test-vmware-sim` 把现场 `.vmx` 的硬件画像固化下来，
  后续任何引导层改动都能先在这个更严格的台上跑一遍。
- **E820 差异被记录**：QEMU 8 项 vs VMware 11 项，这个差异是本次定位的关键，
  后续排查"QEMU 能跑真机不能跑"时可直接复用。

## 已知技术债务

| 项 | 状态 | 原因 |
|---|---|---|
| ATA DMA 重试风暴（56 次 / 56 秒） | **未修复** | QEMU 的 IDE 控制器接受 VMware 拒绝的 DMA，`st=50` 无法复现 |
| 菜单倒计时慢（516 vs 49 次轮询） | **未修复** | 时钟源在 QEMU 下速度正常 |
| i8042 幽灵扫描码（`command not found: d`） | **未修复** | QEMU 的 i8042 初始化后缓冲干净 |

**这三项的共同点：QEMU 太宽容，复现不了。** 均已记录在
`VMware异常溯源报告.md` 与 Release Notes 中，待实机验证。
