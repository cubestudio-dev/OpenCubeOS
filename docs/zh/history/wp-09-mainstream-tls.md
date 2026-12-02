---
title: "WP-09-mainstream-tls — 现代 TLS 客户端：TLS 1.3/1.2、X.509 链校验与真实站点互通"
---

# WP-09-mainstream-tls: 现代 TLS 客户端：TLS 1.3/1.2、X.509 链校验与真实站点互通

## 版本信息

| | |
|---|---|
| **Version** | `WP-09-mainstream-tls` |
| **Date** | 2026-10-01 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-09-mainstream-tls) |
| **Assets** | 2 个附件 |
| **源码规模** | 157 个 `.c/.h/.S/.asm` 文件 / 53,212 行 |
| **syscall 面** | 39 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容

- TLS 1.3（RFC 8446）：X25519 密钥交换、AES-128/256-GCM、ChaCha20-Poly1305，完整 HKDF 密钥调度对照 RFC 8448 官方向量验证（10/10）
- TLS 1.2 回退：ECDHE_RSA 配 AES-GCM/ChaCha20-Poly1305，以及 DHE_RSA AES-CBC（保留 `0x0067`），真正的 ServerKeyExchange 签名校验（RSA PKCS1v1.5 与 RSA-PSS）
- X.509 链与主机名（SAN dNSName）对已内嵌的公共 CA 根做校验（ISRG X1/X2、GTS R1/R4、DigiCert、GlobalSign、Baltimore、Amazon、Microsoft）
- 用 RTC（CMOS）作证书有效期检查的时间源
- 内核直连真实站点 HTTPS：github.io / google.com / cloudflare.com 均下载成功
- **代码规模变化**：相对上一版 `WP-09-mainstream-tcpopt`，文件 -3、行数 -2,140。

## 修复内容

该 Release 正文**未单独列出修复项**——它是功能/结构批次，不声称修复任何缺陷。

## 实机截图

以下两张均为 `WP-09-mainstream-tls` 版本在 QEMU 下的真实截屏——不是模拟图，也不是用新版本冒充。

![WP-09-mainstream-tls 实机画面一](./WP_09_mainstream_tls.png)

*WP-09-mainstream-tls 实机运行画面（其一）。*

![WP-09-mainstream-tls 实机画面二](./WP_09_mainstream_tls-2.png)

*WP-09-mainstream-tls 实机运行画面（其二）。*

## 拓展接口

- **syscall**：39 个 `SYS_*` 定义；上一版 `WP-09-mainstream-tcpopt` 为 39 个。
- **L1SVC**：该版本树中不存在 `L1SVC_*` 定义——这一层在 v2.0.0 才引入。
- 相对 `WP-09-mainstream-tcpopt`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

**syscall 全量（39 个）**：

- `SYS_BRK`、`SYS_CHDIR`、`SYS_CLOSE`、`SYS_DUP`、`SYS_DUP2`、`SYS_EXECVE`
- `SYS_EXIT`、`SYS_EXIT2`、`SYS_FORK`、`SYS_GETCH`、`SYS_GETCWD`、`SYS_GETPID`
- `SYS_GETPPID`、`SYS_IOCTL`、`SYS_KILL`、`SYS_MAP_SOLIB`、`SYS_MEMINFO`、`SYS_MKDIR`
- `SYS_MMAP`、`SYS_MPROTECT`、`SYS_MUNMAP`、`SYS_OPEN`、`SYS_PIPE`、`SYS_POLL`
- `SYS_READ`、`SYS_READDIR`、`SYS_READLINE`、`SYS_RMDIR`、`SYS_SELECT`、`SYS_SIGACTION`
- `SYS_SIGNAL`、`SYS_SIGRETURN`、`SYS_STAT`、`SYS_UNLINK`、`SYS_UPTIME`、`SYS_WAIT4`
- `SYS_WRITE`、`SYS_WRITE2`、`SYS_WRITE_AND_EXIT`

## 打下的基础

- 该版代码树 **157 文件 / 53,212 行**，比 `WP-09-mainstream-tcpopt` 少 2,140 行。两者是同一时期并行推进的分支（发布先后 ≠ 代码包含关系），规模差异反映各自批次的交付内容，不代表功能回退。
- 该版尚无 L1SVC 层，用户态到内核的通道仍是经典 `SYS_*`；这一形态决定了每个新命令都要在核内新增一个 syscall 分支。

## 已知技术债务

- 该 Release 正文未显式登记遗留问题；按当时的验收记录，本版视为已闭合。
- **结构债**：用户态接口仍是裸 `SYS_*`，没有带类别/编号的服务面；接口一多，syscall 编号表本身就是维护负担。

---

[← 返回历史大区索引](./index)
