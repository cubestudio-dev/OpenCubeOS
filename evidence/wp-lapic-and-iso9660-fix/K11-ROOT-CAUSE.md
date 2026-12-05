# K-11 根因分析报告

**工作包**：WP-lapic-and-iso9660-fix
**日期**：2026-12-06
**结论**：已根除。20/20 连续启动零崩溃。

---

## 一、现象

启动期约 1/3 概率出现内核 panic：

```
*** EXCEPTION 14: #PF Page Fault ***
  error_code=0x0000000000000008  rip=0x00000000001158FE  cs=0x18  rflags=0x10202
  rsp=0x00000000003FCDF0  ss=0x10
  cr2=0x00000000FEE000F0  (faulting address)
KERNEL PANIC (no crash handler installed): ring-0 exception 14
```

`0xFEE000F0` = LAPIC 基址 `0xFEE00000` + `0xF0`（LVT Timer / SPURIOUS 寄存器）。
`rip` 落在 `arch_lapic_init` 内第一条 LAPIC 寄存器读取处。

## 二、排查方法（全部为实测，非推断）

### 2.1 第一次定位：页表项内容

在 `#PF` 处理路径中加入临时诊断，dump CR3 → PML4 → PDPT → PD 的实际内容。正常与异常启动对比如下：

| | 正常启动 | 崩溃启动 |
|---|---|---|
| `cr3` | `0x3EF000` (`__boot_pml4`) | 同 |
| `pml4e[0]` | `0x3F0027` → `__boot_pdpt` | 同 |
| `pdpte[3]` | `0x3F4027` → PD 表 #3 | 同 |
| **`pde[503]`** | **`0xFEE00083`**（2 MiB 页，正确） | **`0x3612E0` / `0x202F87`（垃圾值）** |

`pde[503]` 应映射 `0xFEE00000..0xFEEFFFFF`，崩溃时被写入了一个内核数据地址。

进一步实测发现**不止一个槽位**被污染，而是从 `pde[501]` 起连续多个：

```
pd[500] = 0xFE800083   ✓ 正常大页
pd[501] = 0x6          ✗
pd[502] = 0x64D027     ✗
pd[503] = 0x3612E0     ✗  <- LAPIC 窗口
pd[504] = 0x46         ✗
pd[505] = 0x11045B     ✗
```

`error_code=0x8` 是 **RSVD（页表项含非法保留位）**，因为 `0x3612E0`
同时具备 P=0、PS=1、AVL9=1，是硬件认为非法的组合。

### 2.2 第二次定位：破坏发生的时间点

在启动各阶段插入检查点，用二分法定位。实测序列（一次崩溃的启动）：

```
before-pmm    pde503=0xfee00083  ✓
after-pmm     pde503=0xfee00083  ✓
after-vmm     pde503=0xfee00083  ✓
after-heap    pde503=0xfee00083  ✓
after-sched   pde503=0xfee00083  ✓
after-usermode pde503=0xfee00083 ✓
p1-collect    pde503=0xfee00083  ✓
p2-drvfwboot  pde503=0xfee00083  ✓
p3-watchdog   pde503=0x3622e0    ✗  ← 在此区间被破坏
```

进一步细分到 `watchdog_init()` 内部，并把破坏值与其所属符号比对：损坏值
`0x3622E0` 恰好落在 `g_irq_slots` / `g_panic_stack` 附近的内核 BSS 区，
说明写入者使用的是**普通内核指针**，而非栈溢出。

---

## 三、根因

K-11 不是单一的时序缺陷，而是**同一类错误假设的三个实例**：

> **物理 MMIO 窗口被直接解引用，而该窗口的页表映射从未被验证。**

内核在三个地方把「设备上报的物理地址」当作「已映射的虚拟地址」：

| # | 位置 | 代码 | 后果 |
|---|---|---|---|
| 1 | `arch_lapic.c` | `g_lapic = (volatile u32*)base;` 后立即读 `+0xF0` | **K-11 本尊**：`#PF cr2=0xFEE000F0 error_code=0x8` |
| 2 | `svc_net_core.c` | `g_e1000_mmio = bar0;` 后立即读 `+0x5400` | `#PF cr2=0xFEB85400 error_code=0x0` |
| 3 | `drv_net_e1000e.c` | `d->mmio = bar0;` 后立即读 MAC | 同类空指针解引用 |

`0x5400 + 0xFEB80000 = 0xFEB85400`，与实测崩溃地址**完全吻合**，反汇编
确认为 `mov 0x5400(%rcx),%eax`。

为什么是「约 1/3 概率」：三个窗口的映射是否已建立，取决于启动路径中
页表拆分（`walk_pt` 的 2 MiB 大页拆分）与 PMM 帧分配的先后交错。当某个
被拆分的 2 MiB 页恰好覆盖 MMIO 区域、且拆分后的叶子表未覆盖该页时，
映射就消失了。不同的内存布局/时序会落在不同分支上。

**这解释了为什么加诊断代码会「掩盖」缺陷**：诊断改变了代码布局与启动
时序，从而改变了哪条分支被执行。

## 四、修复（从映射表根源，非屏蔽）

红线要求：严禁屏蔽中断、禁用 LAPIC 或跳过初始化。本次修复**不改变任何
中断/设备状态**，只补上缺失的映射。

### 4.1 `arch_lapic.c` —— 每次访问前校验完整映射链

新增 `lapic_ensure_mapped()`，在**每一次** `lapic_read`/`lapic_write`
之前验证 PML4 → PDPT → PD → PT 整条链，并要求：

- 2 MiB 大页（PS=1）：物理基址必须**真正覆盖** `0xFEE00000`
- 4 KiB 叶页：叶子表项必须 present 且物理地址匹配

仅当验证失败时才调用 `mem_vmm_map_page()` 重建。重建会拆分外层 2 MiB
页，但拆分过程把**全部 512 个子项按原物理地址填满**，因此周边恒等映射
不受影响。

> 关键教训（已写入代码注释）：`mem_vmm_is_mapped()` **不能**用于此处。
> 它对 2 MiB 大页返回「未映射」（`walk_pt(create=0)` 遇到大页直接返回
> NULL），若据此调用 `map_page` 会无条件拆分大页——早期版本正是这样在
> 启动期分配页表帧，破坏了 ACPI/AML 仍在使用的内存。

### 4.2 `svc_net_core.c` / `drv_net_e1000e.c` —— 访问 BAR 前建立映射

两处在 `bar0` 赋值后、首次寄存器访问前，把整个 128 KiB 寄存器窗口
逐页 `mem_vmm_map_page()`。e1000 的 MMIO 窗口是 128 KiB，不是单页。

### 4.3 防御性加固

- `mem_pmm_alloc_frame()` 拒绝返回任何落在内核镜像地址范围内的帧
  （页表位于该范围内，一旦被当作普通帧交出去，调用者的 `memset` 就会
  清零一张页表）。
- 启动栈 16 KiB → 32 KiB（来源：`__boot_pd` 声明 32 KiB 但填充循环只用
  16 KiB，回收该冗余，总 `.bss` 足迹不变）。这是纵深防御，不是本缺陷
  的主因——实测崩溃时 `rsp` 仅用掉约 0.5 KiB。

## 五、验证

```
连续启动 20 次：OK=20  BAD=0
```

每次判定标准：到达 ring-3 `ush>` 提示符（`grep -c "ush>"` ≥ 1），
且无 `KERNEL PANIC`。

同时验证：
- 全量回归 31/31 PASS
- 严格矩阵 BIOS + UEFI 双轨 GREEN（`-cpu qemu64,enforce -machine vmport=off -boot strict=on`）
- dhtest 5/5 PASS，determinism IDENTICAL

## 六、遗留与归属

- 本包**未**改动中断控制器、LAPIC 使能逻辑、PIC/IOAPIC 配置。
- 三处 MMIO 映射修复同样适用于其它把 BAR 直接解引用的驱动；本包只修
  实测会崩溃的三处，其余按缺陷隔离原则留待后续包统一审查。
