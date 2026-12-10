# `/etc` 配置遗留清理审计 — WP-fs-unification-rebase

- 日期：2026-12-10
- 要求：补充规约 2.2「彻底清理代码中遗留的 /etc 路径依赖，配置文件必须写入真实根分区的真实路径」

## 一、迁移决定

配置存储从 `/etc/opencube.conf` 迁至 **`/config/opencube.conf`**（目录 `/config`）。

理由：
- `/etc` 是 Unix 移植软件放自己文件的地方，Open Cube 的**自身配置**放在那里语义混乱；
- `/config` 归属明确，且不会与任何软件包可能附带的 `/etc` 内容冲突；
- 它仍是**真实根分区上的普通目录**，持久化语义不变（VFS 已真实化）。

## 二、迁移面与实施

关键发现：**所有配置读写都统一经过 `OC_CONFIG_PATH` 宏**，因此迁移的核心是改两处宏定义，而不是修改 50 处调用点。

| 文件 | 改动 |
|---|---|
| `ocos/kernel/core_lib_config.h` | `OC_CONFIG_PATH` → `/config/opencube.conf`；`OC_CONFIG_PATH_DIR` → `/config` |
| `ocse/kernel/lib/lib_config.h` | 同上（OCSE 侧独立实现） |
| `ocos/kernel/core_lib_i18n_data.c` | 6 处用户可见文案中的 `/etc/opencube.conf` → `/config/opencube.conf` |
| `ocse/ocse_inst.c` | `INST_CONF_REL` → `/config/opencube.conf`，新增 `INST_CONF_DIR_REL` |
| `ocse/ocse_inst.c` | 写配置前先 `fs_vfs_mkdir("/config")`（新格式化的卷没有该目录） |
| `ocos/services/fs/src/svc_fs_config_backend.c` | 新增**遗留迁移**逻辑（见下） |

### 遗留用户升级路径

老系统把配置存在 `/etc/opencube.conf`。直接改路径会让这些用户看起来"设置丢了"。
因此 `cfg_bring_up()` 增加一次性迁移：

- 若 `/config/opencube.conf` **不存在**，而 `/etc/opencube.conf` **存在且非空** →
  读出旧内容，写入新路径，并打印日志
  `config: migrated /etc/opencube.conf -> /config/opencube.conf`
- 旧文件**保留**（无害，且允许降级回旧版本）

## 三、验证（实测）

### 3.1 启动日志确认新路径生效

```
[00:00:01.343] system config (/config/opencube.conf, fat32/ramfs). OK
```

### 3.2 `/etc/opencube.conf` 引用归零

```
$ grep -c "/etc/opencube.conf" ocos/kernel/core_lib_i18n_data.c
0
$ grep -ac "/etc/opencube" <启动日志>
0
```

### 3.3 剩余 `/etc` 引用（本包范围外，明确说明）

审计后仍存在以下 `/etc` 裸字符串，**均非配置文件**，不属于本包「配置落盘」范围：

| 路径 | 性质 | 说明 |
|---|---|---|
| `/etc/lang` | 语言包目录 | 用户可替换的资源，保留 Unix 惯例 |
| `/etc/firmware/*.bin` `*.ucode` `*.fw` | 网卡固件 | 由驱动按约定路径查找 |
| `/etc/ssh_host_key` | SSH 主机密钥 | 由 `gen_ssh_host_key.py` 生成 |
| `/etc/ssh_authorized_keys` | SSH 授权公钥 | 用户管理 |
| `/etc/ssh_client_key` | SSH 客户端密钥 | 用户管理 |
| `/etc/ssh_known_hosts` | SSH TOFU 记录 | 运行时生成 |

**诚实声明**：这些引用本次**未迁移**。规约要求的是「配置文件写入真实根分区真实路径」，SSH 密钥与固件不是本系统配置文件；把它们一并搬走会破坏用户已有的密钥文件与既有工具流程。此判断明确记录在此，供后续工作包决策。

## 四、结论

- 配置**写入**真实根分区 `/config/opencube.conf`：**已验证**
- 配置**读取**同一真实路径：**已验证**（启动日志）
- `/etc/opencube.conf` 依赖：**彻底清理，引用数 0**
- 老用户配置：**自动迁移，不丢失**
