---
title: "v3.0.0-WP-gpfault-language-switch-fix — 一次被中途提交的上下文切换所引发的 #GP"
---

# v3.0.0-WP-gpfault-language-switch-fix：一次被中途提交的上下文切换所引发的 #GP

## 版本信息

| | |
|---|---|
| **版本号** | `v3.0.0-WP-gpfault-language-switch-fix` |
| **构建号** | 552（`git rev-list --count HEAD` 531 + 偏移 21） |
| **日期** | 2026-12-03 |
| **发布** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/v3.0.0-WP-gpfault-language-switch-fix) |
| **资产** | 4 个（opencube ISO / OCSE 介质 / OTA 升级包 / 源码包） |

## 缺陷现象

输入 `lang en`，再输入 `cat`，然后随意按下一个键，内核必定以 `#GP` 崩溃，
崩溃点位于中断入口桩的 `iretq` 指令处——**每一次都必然复现**。

`#GP` 只是表象，不是病因。不带参数运行 `cat` 会在 `sys_read(0)` 的
`sti; hlt` 循环中阻塞，于是 shell 进入睡眠，CPU 几乎全部时间都停留在调度器内部。
正是这一点让缺陷暴露出来：它需要 CPU 恰好停在**上下文切换自身的**某个可中断点上，
而一个繁忙的 shell 极少处于这种状态。

## 根因：上下文切换不是原子的

`core_sched_switch_to()` 的整个提交序列——发布 `g_current`、切换 CR3、
更新 `TSS.rsp0`、然后调用 `arch_context_switch()`——都在调用者留下的中断状态下执行。
而 `core_sched_yield()` 与 `core_kthread_block()` 都可以从任务上下文中以 `IF=1` 进入，
因此定时器 tick 可以在这个序列的中途打进来。

证据来自 CPU 本身，而不是阅读源码推测。`qemu-system-x86_64 -d int`
记录下了（跟踪序号 169429）：

```
169429: v=28 e=0000 i=0 cpl=0 IP=0018:000000000010ef68 SP=0010:00000000003f0cc0
RAX=0000000000acd000 RBX=000000000033fd30 RCX=000000000033f3a0 RSP=00000000003f0cc0
RIP=000000000010ef68 RFL=00000206
```

对照反汇编解码：

```
0x10ef2d  mov %rbx, g_current      ; g_current = next   （已提交）
0x10ef65  mov %rax, %cr3           ; CR3        = next   （已提交）
0x10ef68  cmpq $0, 0xf8(%rbx)      ; <-- tick 恰好落在这里，IF=1
```

| 寄存器 | 值 | 含义 |
|---|---|---|
| `RBX` | `0x33fd30` | `&g_tasks[3]` —— **将要切入**的任务（`ush`） |
| `RCX` | `0x33f3a0` | `&g_tasks[0]` —— **正在切出**的任务（`idle`） |
| `RSP` | `0x00000000003F0CC0` | **启动栈** —— 物理上仍运行在切出任务的栈上 |
| `RFL` | `0x206` | `IF=1` |

也就是说，tick 看到的调度器已经**把切入任务发布为 current**，
而 CPU 在物理上仍运行在切出任务的栈上。它的处理程序于是重入
`core_sched_switch_to()`，把切出任务的上下文保存进了**切入任务**的 `task_t`
——用启动栈地址覆盖了 `ush` 保存的 `rsp` ——随后在外层调用仍在进行中时
再次进入 `arch_context_switch()`。

当 `ush` 稍后被恢复时，它运行在启动栈上。中断入口桩的 `iretq` 弹出的栈槽
根本不是中断帧，CPU 以一个数据段值作为选择子抛出 `#GP`：`err=0x5320`，
`rip` 位于 `arch_isr_common` 的 `iretq`。

## 修复

让提交序列对中断保持原子性。从 `g_current` 被重新发布的那一刻起，
直到 `arch_context_switch()` 恢复完切入任务的寄存器为止，
不存在任何可供中断观察的一致状态。

```c
static void core_sched_switch_to(task_t *next) {
    task_t *old = g_current;
    if (old == next) return;

    u64 flags;
    __asm__ volatile("pushfq; popq %0; cli" : "=r"(flags) :: "memory");
    ...
    arch_context_switch(old, next);

    if (flags & 0x200) __asm__ volatile("sti" ::: "memory");
}
```

`flags` 位于本函数的栈帧中，而本函数被保存的 `RIP` 正是返回到该帧，
因此这个值能完整跨过切换往返，就是调用者真正的 `cli` 之前状态。
这**不是延时**，也**不是功能限制**：窗口期内到达的定时器 tick
会一直挂起在 PIC 中，等到目标任务自身的 `RFLAGS`/`IRET` 路径重新置起 `IF` 的
那一刻立即投递。不会丢失任何中断。

## 证据：A/B 因果对照实验

「这行 `cli` 就是修复」这一结论并非假定，而是通过**只删除这一条指令**重新构建验证的：

| 构建 | `cat` + 按键 复现 |
|---|---|
| 守卫**移除**（仅删掉 `cli`） | **5 / 5 崩溃** |
| 守卫**保留** | **110 / 110 全部通过** |

## 验收门禁

| 门禁 | 结果 |
|---|---|
| `make all` | 0 错误，0 警告 |
| `cat` + 按键 压力测试 | **110 / 110 全部通过，0 次 #GP** |
| 严格矩阵（`-cpu qemu64,enforce -machine vmport=off -boot strict=on`） | BIOS **通过** + UEFI **通过** |
| `dhtest` | 5/5 正确性 + 全部固定向量 PASS |
| 主机回归 | 13 通过，7 个既有 BUILD-FAIL |
| 启动横幅 | OCBL / 内核 / OCIRE 均为 `... build 552` |

7 个主机 BUILD-FAIL 均为 `impossible constraint in asm`：
x86 内联汇编无法在这台 ARM64 构建主机上编译，且相关文件本发布未触碰。
已通过 stash 本修复、在未修改的 `HEAD` 上复跑验证，结果完全一致。

## 已排除的假设

在找到真正病因之前，调查并推翻了三个假设。记录下来是因为它们都曾看起来合理：

| 假设 | 为何不成立 |
|---|---|
| `r15` 被跨 `arch_isr_dispatch` 借用 | 确实是潜在隐患（任务切换可能破坏被借用的寄存器），但不是本缺陷：仅凭 `cli` 修复即可让崩溃不可达，且跟踪显示故障发生在任何入口桩尾声之前。 |
| `TSS.rsp0` 指向已销毁任务的栈 | 已单独修复（销毁时失效处理），但跟踪显示出错的那次进入使用的是启动栈，而非 `rsp0`。 |
| `arch_irq_frame_t` 结构体与真实帧不匹配 | 其本身确实是缺陷，但只影响**崩溃报告**的格式化，不影响崩溃本身。 |

## 已知技术债

| 项目 | 状态 |
|---|---|
| `arch_irq_frame_t` 声明 CPU 压入 5 个四字，而 ring-0 故障只压 3 个 | 对分派无害（`int_no`/`error_code` 偏移正确），但会使 panic 报告在 ring-0 故障时打印出错误的 `rsp`/`ss`。仅影响诊断。 |
| `r15` 被跨 `arch_isr_dispatch` 借用 | 潜在问题；在切换已原子化后不可达。值得清理。 |
| `core_kthread_create` 把 `ss = 0x10`（数据选择子）写入 `task_t.ss` | 仅通过 `arch_context_switch` 的恢复路径进入活动 `SS`，该路径已有守卫。 |
