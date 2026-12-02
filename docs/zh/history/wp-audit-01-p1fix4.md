---
title: "wp-audit-01-p1fix4 — 验收后热修：P1 修复批次 3 的后续补丁"
---

# wp-audit-01-p1fix4: 验收后热修：P1 修复批次 3 的后续补丁

## 版本信息

| | |
|---|---|
| **Version** | `wp-audit-01-p1fix4` |
| **Date** | 2026-10-07 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/wp-audit-01-p1fix4) |
| **Assets** | 2 个附件 |
| **源码规模** | 231 个 `.c/.h/.S/.asm` 文件 / 87,853 行 |
| **syscall 面** | 46 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容
- 对真实 OpenSSL 对端做 E2E（`tools/https_test_server.py`）：握手 OK（TLSv1.2 DHE-RSA-AES128-SHA256）、GET 已收到（65 B）、响应 108 B、24 B 正文保存到 `/wget_https.html`、干净的 `close_notify`。
- TLS 调试探针静默：`TLS_DBG` 1 → 0（所有探针被编译掉，零运行时开销；设为 1 重新构建即可恢复），两处未加守卫的 `[tls-dbg]` printf 站点包进 `#if TLS_DBG`。
- 18/18（启动 + uname + 12 个用户程序 + p3_test + heaptest + l1test + crashlog 3/3 + stats 的 IRQ0==ticks）、`dhtest` 5/5、`cryptotest` 3/3、SSH 双向矩阵 5/5、HTTPS E2E PASS。统计：95,001 行源码 / 138 个 L1 接口 / 44 个 syscall / 173 条 shell 命令。
- **代码规模变化**：相对上一版 `WP-10-AUDIT_P2-fix1`，文件 -4、行数 -2,610。
## 修复内容
- **已修复**
  - HTTPS E2E 握手中断（根因已修）：`wget` 把 URL 主机名原样传进证书链校验，于是 IP 字面量 "10.0.2.2" 被当作 dNSName 参考身份；一张无 SAN（或不匹配）的证书在 ServerHello 之后约 0.02 秒就以 `X509_E_HOSTNAME` 致命失败——在**任何模幂之前**。这是 `555fe1f`（主流化 TLS 批次）引入的，不是 p1fix3。
  - 修复：按 RFC 6125，IP 字面量（IPv4 点分四段 / IPv6）现在存为**空**主机名（无参考身份），因此 TLS 1.2 与 TLS 1.3 两条路径都跳过 dNSName 比较；TLS 1.3 的链策略与 TLS 1.2 对齐（未锚定链只警告并继续；只有真正的 dNSName 不匹配才致命）。
- **在这份确切构建上的回归**
## 实机截图

![wp_audit_01_p1fix4 启动画面](./wp_audit_01_p1fix4.png)

*该版本在 QEMU 10.2.1 下的实际启动画面（由该 tag 源码构建）。*

![wp_audit_01_p1fix4 命令演示](./wp_audit_01_p1fix4-2.png)

*同一版本执行 `help` 的实际输出。*

## 拓展接口

- **syscall**：46 个 `SYS_*` 定义；上一版 `WP-10-AUDIT_P2-fix1` 为 46 个。
- **L1SVC**：该版本树中不存在 `L1SVC_*` 定义——这一层在 v2.0.0 才引入。
- 相对 `WP-10-AUDIT_P2-fix1`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

**syscall 全量（46 个）**：

- `SYS_BRK`、`SYS_CHDIR`、`SYS_CHMOD`、`SYS_CHOWN`、`SYS_CLOSE`、`SYS_DUP`
- `SYS_DUP2`、`SYS_EXECVE`、`SYS_EXIT`、`SYS_EXIT2`、`SYS_FORK`、`SYS_GETCH`
- `SYS_GETCWD`、`SYS_GETPID`、`SYS_GETPPID`、`SYS_IOCTL`、`SYS_KILL`、`SYS_LINK`
- `SYS_MAP_SOLIB`、`SYS_MEMINFO`、`SYS_MKDIR`、`SYS_MMAP`、`SYS_MPROTECT`、`SYS_MUNMAP`
- `SYS_NETCMD`、`SYS_OPEN`、`SYS_PIPE`、`SYS_POLL`、`SYS_PS`、`SYS_READ`
- `SYS_READDIR`、`SYS_READLINE`、`SYS_READLINK`、`SYS_RMDIR`、`SYS_SELECT`、`SYS_SIGACTION`
- `SYS_SIGNAL`、`SYS_SIGRETURN`、`SYS_STAT`、`SYS_SYMLINK`、`SYS_UNLINK`、`SYS_UPTIME`
- `SYS_WAIT4`、`SYS_WRITE`、`SYS_WRITE2`、`SYS_WRITE_AND_EXIT`

## 打下的基础

- 该版代码树 **231 文件 / 87,853 行**，比 `WP-10-AUDIT_P2-fix1` 少 2,610 行。两者是同一时期并行推进的分支（发布先后 ≠ 代码包含关系），规模差异反映各自批次的交付内容，不代表功能回退。
- 该版尚无 L1SVC 层，用户态到内核的通道仍是经典 `SYS_*`；这一形态决定了每个新命令都要在核内新增一个 syscall 分支。

## 已知技术债务

- 该 Release 正文未显式登记遗留问题；按当时的验收记录，本版视为已闭合。
- **结构债**：用户态接口仍是裸 `SYS_*`，没有带类别/编号的服务面；接口一多，syscall 编号表本身就是维护负担。

---

[← 返回历史大区索引](./index)
