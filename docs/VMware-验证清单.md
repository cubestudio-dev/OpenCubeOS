# VMware 实机验证检查清单

> **本清单的用途**：指导你在真实的 VMware 环境中验证
> `WP-vmware-hardware-compat-and-boot-closure` 的修复效果，并把证据回传。
>
> **诚实声明**：本工作包的修复与验证全部在 **QEMU 模拟环境**（`make test-vmware-sim`）完成。
> 我们没有 VMware 实机，**不声称已在 VMware 上验证通过**。这份清单就是请你补上最后一环。

---

## 一、先做这一步：开启虚拟化加速（**解决"极慢"的必由之路**）

你的现场 `vmware.log` 第 919 行显示：

```
vcpu-0  CPU reset: hard (mode Emulation)
```

**`mode Emulation` 表示 VMware 正在纯软件模拟 CPU** —— 没有使用硬件虚拟化。
在这种模式下，客户机的每一次端口 I/O 都要让 VM 退出并陷入宿主机模拟，
而 OCBL/OCOS 的启动路径有近百万次端口轮询（现场日志 `polls=919812`），
所以整条启动链路会被拖到分钟级。

### 1.1 检查宿主机是否支持硬件虚拟化

在 **Windows 宿主**（不是虚拟机里）以管理员身份打开 PowerShell：

```powershell
systeminfo | Select-String "Hyper-V", "虚拟化"
```

或直接看任务管理器 → 性能 → CPU → 右下角是否有 **「虚拟化：已启用」**。

### 1.2 在 BIOS/UEFI 中开启

重启宿主进入 BIOS，找到并启用下列之一（不同主板名称不同）：

- `Intel Virtualization Technology`（VT-x）
- `Intel VT-d`（可选，但推荐）
- `SVM Mode` / `AMD-V`（AMD 平台）

**路径通常在**：`Advanced` → `CPU Configuration` → `Intel Virtualization Technology` → `Enabled`

### 1.3 在 Windows 中确认没有被 Hyper-V 抢占

如果宿主机开了 Hyper-V / WSL2 / Docker Desktop / Windows Sandbox / 内核隔离（Core Isolation），
VMware 会退化为 `Emulation` 模式。

```powershell
# 查看是否启用（管理员）
bcdedit /enum {current} | Select-String hypervisorlaunchtype

# 若输出 hypervisorlaunchtype    Auto / On，则 VMware 无法用硬件加速
```

**要关闭 Hyper-V 才能让 VMware 用 VT-x**（管理员 PowerShell，执行后**必须重启**）：

```powershell
bcdedit /set hypervisorlaunchtype off
```

> ⚠️ 这会**关闭 WSL2 与 Docker Desktop**。若你需要它们，请权衡。
> 也可以保留 Windows 的 VBS：关闭「内核隔离 → 内存完整性」通常就足够。

### 1.4 在 VMware 虚拟机设置中确认

虚拟机设置 → 处理器 → 勾选：

- ☑ **虚拟化 Intel VT-x/EPT 或 AMD-V/RVI**

然后**关机重开**，再看 `vmware.log` 是否还有 `mode Emulation`：

```bash
grep -n 'mode Emulation' vmware.log
```

- **搜不到** → 硬件加速已生效 ✅
- **仍搜到** → 回到 1.1–1.3 继续排查

---

## 二、开启并抓取 `oc_serial.log`

VMware 默认不把客户机串口写到文件。**在虚拟机关机状态下**编辑虚拟机目录里的 `.vmx` 文件，
加入以下几行（路径按你的实际情况改）：

```
serial0.present = "TRUE"
serial0.fileType = "file"
serial0.fileName = "D:\oc_serial.log"
serial0.tryNoRxLoss = "TRUE"
serial0.yieldOnMsrRead = "TRUE"
```

### 2.1 每次测试前清空旧日志

旧日志会严重干扰判断。**每次启动虚机前**先执行：

```powershell
Remove-Item D:\oc_serial.log -ErrorAction SilentlyContinue
```

### 2.2 想让串口实时可见（推荐）

改用命名管道，然后用 PuTTY 连接 `\\.\pipe\oc_serial`：

```
serial0.present = "TRUE"
serial0.fileType = "pipe"
serial0.fileName = "\\.\pipe\oc_serial"
serial0.tryNoRxLoss = "TRUE"
```

### 2.3 同时抓取 `vmware.log`

虚拟机目录下的 `vmware.log` 是当前这次的日志（`vmware-0.log` 等是更早的轮转）。
**请提供本次测试当次的那份。**

---

## 三、三个必须测试的场景

### 场景 A：直接用 ISO 启动

**步骤**：

1. 虚拟机设置 → CD/DVD → 使用 ISO 映像 → 选择
   `opencube-3.0.0-WP-vmware-hardware-compat-and-boot-closure.iso`
2. 硬盘保持连接（可以留空或保留一个未格式化的盘）
3. 启动虚拟机

**预期**：OCBL 菜单出现，10 秒倒计时可见且**数字在动**，按上下键能移动选择。

**请记录**：

- [ ] 菜单是否出现
- [ ] 倒计时是否在动（分别在 2 秒和 6 秒时截图）
- [ ] 按上/下键，高亮是否移动
- [ ] 串口日志里 `[menu] poll iterations:` 的数值（< 100 为正常）

---

### 场景 B：OCSE 装盘后的硬盘启动（**变砖的关键场景**）

**步骤**：

1. 用 `ocse-3.0.0-WP-vmware-hardware-compat-and-boot-closure.iso` 启动，进入 OCSE 环境
2. `Ctrl+Alt+F2` 切到命令行，依次执行：

```
lsdisk
mkpart hda 1 64
setflag hda 1 boot on
mkfs.fat32 hdap1 confirm
mount hdap1 /mnt
install hda 1 confirm
sync
```

> **注意**：`install` 之前，串口里应能看到
> `[ocse] medium check: ocos.tar <大小> B, ocblmbr.bin <大小> B`
> —— 如果显示 `MISSING`，说明安装介质有问题，请先反馈这一行。

3. 看到 `Installation complete.` 后**关机**
4. 虚拟机设置 → CD/DVD → **断开连接**（或选「使用物理驱动器」并断开）
5. 从硬盘启动

**预期**：OCBL 菜单出现 → 倒计时 → 自动引导 → 进入 `ush>` 提示符。

**请记录**：

- [ ] `install` 是否输出 `Installation complete.`
- [ ] 硬盘启动时串口里 `flavor:` 这行是 `mbr` 还是 `el-torito`
- [ ] `[b2a] hd 0x80 LBA0:` 后面的字节（**不应全为 0**，正常形如 `FAFC31C08ED0BC00`）
- [ ] **是否出现 `CPU exception 8 (#DF double-fault)`** ← 本次修复的核心指标
- [ ] 是否出现 `[vga] direct text plane not the active mode`（出现=降级路径生效，属**预期**）
- [ ] 是否进入 `ush>`

---

### 场景 C：`ush>` 输入压力测试

**步骤**：

1. 进入 `ush>` 后，**不按任何键，等待 30 秒**
2. 然后连续按**空回车** × 10 次
3. 输入 `aaaa` + 回车 × 5 次
4. 输入一个不存在的命令 `zzzz` + 回车

**预期**：

- 30 秒内**不应自动出现** `command not found`
- 输入 `aaaa` 应原样回显，回车后各报 1 次 `command not found: aaaa`
- 输入 `zzzz` 报 1 次 `command not found: zzzz`
- 空回车只是换行，**不应报错**
- 屏幕**不应出现方块字符**（█▓▒░ 之类）

**请记录**：

- [ ] 30 秒静置期间串口是否有任何输出
- [ ] 是否有**自发的** `command not found:`（不是主动输入触发的）
- [ ] 屏幕上是否出现方块字符
- [ ] 按键是否有明显延迟或丢失
- [ ] 串口日志原样贴出这一段

---

## 四、快速自查命令

在 Linux/WSL 上对 `oc_serial.log` 执行：

```bash
# 1. 【最重要】是否还有 #DF —— 应为 0
grep -c 'CPU exception 8' oc_serial.log

# 2. 【最重要】是否进入了 shell —— 应 >= 1
grep -c 'ush>' oc_serial.log

# 3. 是否有内核 panic —— 应为 0
grep -c 'KERNEL PANIC' oc_serial.log

# 4. VGA 降级路径是否触发（触发=预期，说明 EPT 确实拒绝了直写）
grep 'direct text plane not the active mode' oc_serial.log

# 5. 菜单轮询次数（正常 < 100）
grep -o 'poll iterations: [0-9]*' oc_serial.log

# 6. ATA 性能（retries 应为 0，wait_ms < 1000 为正常）
grep '\[perf\] ata_dma' oc_serial.log

# 7. 硬盘 MBR 是否可读（不应全 0）
grep 'hd 0x80 LBA0' oc_serial.log

# 8. 引导来源
grep 'flavor:' oc_serial.log

# 9. 版本是否是新版（应为 build 544 / vmware-hardware-compat）
grep -E 'OCBL 3\.0\.0 boot loader' oc_serial.log
```

在 Windows PowerShell 上：

```powershell
Select-String -Path D:\oc_serial.log -Pattern 'CPU exception 8' | Measure-Object
Select-String -Path D:\oc_serial.log -Pattern 'ush>'
Select-String -Path D:\oc_serial.log -Pattern 'KERNEL PANIC'
Select-String -Path D:\oc_serial.log -Pattern 'flavor:'
Select-String -Path D:\oc_serial.log -Pattern 'poll iterations'
```

---

## 五、如何判断修复是否生效

| 判据 | 生效 | 未生效 |
|---|---|---|
| `grep -c 'CPU exception 8'` | **0** | ≥ 1 |
| `grep -c 'ush>'` | **≥ 1** | 0 |
| `grep -c 'KERNEL PANIC'` | **0** | ≥ 1 |
| `grep 'flavor:'` | `mbr`（硬盘启动时） | — |
| 菜单 | 出现且倒计时在动 | 卡住/不出现 |

**只要前三条同时满足，本包的核心修复就算在实机上确认了。**

---

## 六、已知遗留问题（请勿误判为回归）

以下三项**在 QEMU 上无法复现**，因此**未修复**。若你在 VMware 上仍看到，
属于**预期内的遗留问题**，请记录但不必视为本包失败：

| 现象 | 原因 | 状态 |
|---|---|---|
| 启动仍很慢（尤其涉及 ATA 的部分） | VMware 若仍在 `mode Emulation`，端口 I/O 每次都 VM exit；91 万次轮询 | **未修**，请先按 §1 开启硬件加速 |
| 菜单倒计时数字跳得慢 | 同上，时钟源推进慢 | **未修** |
| 偶发 `command not found: <单字符>` | i8042 残留扫描码 | **未修** |

**如果开启硬件加速后启动仍然极慢**，那才是需要进一步排查的新信息。

---

## 七、需要回传的文件

| 文件 | 位置 | 用途 |
|---|---|---|
| `oc_serial.log` | §2 配置的路径 | **最重要**，能定位 90% 的问题 |
| `vmware.log` | 虚拟机目录 | 确认是否仍有 `mode Emulation` |
| `.vmx` 文件 | 虚拟机目录 | 确认硬件配置 |
| 场景 A 菜单截图 | 手动截 | 看 VGA 渲染 |
| 场景 B 变砖截图（若发生） | 手动截 | 看卡在哪 |
| 场景 C 乱码截图（若发生） | 手动截 | 看方块字符 |

---

## 八、联系我们之前请先自检

1. **`oc_serial.log` 有内容吗？** 空文件说明串口没配好，先解决这个
2. **虚拟机 `firmware` 是 bios 还是 efi？** EFI 走另一条引导路径
3. **硬盘是 IDE 还是 SATA/SCSI？** 本包所有修复基于 **IDE**
4. **版本对吗？** `grep 'OCBL 3.0.0 boot loader' oc_serial.log` 应显示
   `3.0.0-WP-vmware-hardware-compat-and-boot-closure build 544`
5. **硬件加速开了吗？** `grep 'mode Emulation' vmware.log` 应为空
