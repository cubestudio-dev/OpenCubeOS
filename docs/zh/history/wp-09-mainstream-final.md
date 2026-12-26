---
title: "WP-09-mainstream-final — WP-09 主流化收官：六批次合并与封版复测"
---

# WP-09-mainstream-final: WP-09 主流化收官：六批次合并与封版复测

## 版本信息

| | |
|---|---|
| **Version** | `WP-09-mainstream-final` |
| **Date** | 2026-10-02 |
| **Release** | [GitHub Release](https://github.com/cubestudio-dev/OpenCubeOS/releases/tag/WP-09-mainstream-final) |
| **Assets** | 2 个附件 |
| **源码规模** | 195,669 行 / 896 文件（全站统一口径：生成的数据块不计入；见本页“行数口径”） |
| **syscall 面** | 39 个 `SYS_*` |
| **L1SVC 面** | 尚无（0 个） |

## 新增内容

- 现代 TLS：TLS 1.3（X25519 + AES-128-GCM、ChaCha20-Poly1305 套件）+ TLS 1.2 的 ECDHE-GCM 回退；X.509 证书链对 10 张内嵌公共 CA 根做校验并匹配主机名——验证失败即握手失败关闭；关闭时发送 `close_notify`。
- 主流 SSH（客户端 + 服务端）：优先 curve25519-sha256，回退 diffie-hellman-group14-sha256；优先 aes128-ctr，回退 aes128-cbc（RFC 4253 6.3 滚动 IV）；hmac-sha2-256；在使用密钥前对 H 做 rsa-sha2-256/512 主机密钥签名验证（TOFU，打印指纹）；密码 + 公钥认证；与 paramiko 5.0 双向互操作（5 例矩阵 ALL PASS，含遗留的 group14+cbc 回退路径）。
- TCP 可靠性：CUBIC（RFC 8312）拥塞控制、SACK、快速重传/恢复；`tcpcc_test` ALL PASS。
- 完整 netfilter：三链带策略、状态匹配、conntrack（TCP/UDP）、REJECT、逐规则命中计数；`nf_test` 8/8 ALL PASS。
- DNS：七种记录类型（A/AAAA/CNAME/MX/TXT/NS/SRV）；`dnstest` 现场 6/6 ALL PASS。
- 完整 TCP 选项：MSS + Window Scale + SACK-Permitted + Timestamps（RFC 7323），双向解析；`tcptest` ALL PASS。
- `checkupdate` 对线上 GitHub Pages 清单经 TLS 1.3 端到端可用（读配置 → DNS → 握手 + CA 链校验 → HTTPS GET → JSON 解析 → 版本比较）：报 'Current version is up to date.'，`checkupdate_test` 6/6。

## 修复内容

该 Release 正文**未单独列出修复项**——它是功能/结构批次，不声称修复任何缺陷。

## 实机截图

以下两张均为 `WP-09-mainstream-final` 版本在 QEMU 下的真实截屏——不是模拟图，也不是用新版本冒充。

![WP-09-mainstream-final 实机画面一](./WP_09_mainstream_final.png)

*WP-09-mainstream-final 实机运行画面（其一）。*

![WP-09-mainstream-final 实机画面二](./WP_09_mainstream_final-2.png)

*WP-09-mainstream-final 实机运行画面（其二）。*

## 拓展接口

- **syscall**：39 个 `SYS_*` 定义；上一版 `WP-09-docs-comments` 为 39 个。
- **L1SVC**：该版本树中不存在 `L1SVC_*` 定义——这一层在 v2.0.0 才引入。
- 相对 `WP-09-docs-comments`，syscall 与 L1SVC 面**无增减**——本版改的是行为与实现，不动 ABI。

**syscall 全量（39 个）**：

- `SYS_BRK`、`SYS_CHDIR`、`SYS_CLOSE`、`SYS_DUP`、`SYS_DUP2`、`SYS_EXECVE`
- `SYS_EXIT`、`SYS_EXIT2`、`SYS_FORK`、`SYS_GETCH`、`SYS_GETCWD`、`SYS_GETPID`
- `SYS_GETPPID`、`SYS_IOCTL`、`SYS_KILL`、`SYS_MAP_SOLIB`、`SYS_MEMINFO`、`SYS_MKDIR`
- `SYS_MMAP`、`SYS_MPROTECT`、`SYS_MUNMAP`、`SYS_OPEN`、`SYS_PIPE`、`SYS_POLL`
- `SYS_READ`、`SYS_READDIR`、`SYS_READLINE`、`SYS_RMDIR`、`SYS_SELECT`、`SYS_SIGACTION`
- `SYS_SIGNAL`、`SYS_SIGRETURN`、`SYS_STAT`、`SYS_UNLINK`、`SYS_UPTIME`、`SYS_WAIT4`
- `SYS_WRITE`、`SYS_WRITE2`、`SYS_WRITE_AND_EXIT`

## 打下的基础

- 行数口径：全站历史页统一为 195,669 行 / 896 文件——现行口径（生成的数据块不计入，自 2026-12-26 起全站统一）下现行发行树的枚举结果，数字取自事实源 `docs/data/stats.json`。本页原有的逐版本行数与净增、分支差异数字按旧口径计数（含生成的数据块），已移除。
- 该版尚无 L1SVC 层，用户态到内核的通道仍是经典 `SYS_*`；这一形态决定了每个新命令都要在核内新增一个 syscall 分支。

## 已知技术债务

- 该 Release 正文未显式登记遗留问题；按当时的验收记录，本版视为已闭合。
- **结构债**：用户态接口仍是裸 `SYS_*`，没有带类别/编号的服务面；接口一多，syscall 编号表本身就是维护负担。

---

[← 返回历史大区索引](./index)
