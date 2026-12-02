# SSH 模块设计说明（net/ssh）

> 状态：**设计稿，未实现**（2026-12）。现有 `src/net/ssh/*.c` 只有类骨架（构造/析构），无协议实现。
> 本文只讲设计、协议取舍与实现约定；使用/构建/测试命令见 [`README.md`](README.md)（待补）。
> 相关：[p2p 设计](../p2p/p2p_design.md)、[VPN 设计](../vpn/p2p_vpn_design.md)（两者的事件线程/会话/`TRY` 风格与本文一致）。

## 1. 目标与范围

### 1.1 首版目标

- **SSH-2.0 客户端**（RFC 4251/4252/4253/4254），C 实现，**不引入外部加密库**；
- 能力：口令认证、`keyboard-interactive` 认证、公钥认证（ed25519 / rsa-sha2-256）、
  `session` + `exec`（非交互命令、stdin/stdout/stderr、`exit-status`）；
- 平台：Linux / Windows 用户态（复用现有 `Inet_Tcp_Socket` 双实现）；
- 互通目标（客户端侧）：OpenSSH ≥ 7.4、Win32-OpenSSH、Dropbear ≥ 2020.79、
  libssh ≥ 0.8、Go `x/crypto/ssh`。
- **架构按双角色（client/server）设计**：首版只实现 client，但 Transport/Kex/Channel
  不写死客户端假设（见 §3.1），后续 sshd 作为增量实现，不重写协议层。

### 1.2 明确不做（首版）

| 不做 | 原因 / 归属 |
| --- | --- |
| sshd（服务端） | **首版不做**，后期实现（M6）；传输/协商/通道层按双角色设计，届时只补服务端语义（§3.1）|
| pty / shell / sftp / 端口转发 | 首版只做 `exec`；通道层预留扩展点 |
| zlib 压缩 | `none` 即可兼容，不影响连通 |
| GSSAPI / 证书认证 / FIDO | 场景不需要 |
| 自定义算法 | 见 §6：只能用标准套件，后期"加套件"而非改协议 |

### 1.3 设计取舍

- **自研而非引入外部库**（libssh2/OpenSSL 等）：保持零外部依赖、可交叉编译到现有全部平台；
  代价是密码学原语也要自己移植，因此定下两条纪律：**只移植公开参考实现**、**每个原语必须有 KAT**；
- **只做客户端**：现有使用场景是"xtools 主动连远端跑命令/传数据"；服务端需求出现时再按同一框架扩展；
- **复用优先**：TCP/事件/对象/日志/测试/构建全部沿用现有设施（见 §2），新增代码集中在协议层；
- **首版宁可少、不可错**：算法集最小化（§6.1），未实现的特性明确报错而不是"尽力而为"。

## 2. 与现有代码的复用关系

**原则：能复用的一律复用，协议层只写新逻辑。** 对照如下（路径相对仓库根）：

| 能力 | 现有实现 | 本模块怎么用 |
| --- | --- | --- |
| 对象模型 / 类注册 | [`Obj.h`](../../src/include/libobject/core/Obj.h)、`DEFINE_CLASS` / `DEFINE_COMMAND`（[`class_info.h`](../../src/include/libobject/core/class_info.h)） | `SSH_Client` / `SSH_Session` 等新代码用 `DEFINE_CLASS` 注册 |
| 内存 | `allocator_t` + `allocator_mem_alloc/zalloc`（用法见 [`Vpn_Command.c`](../../src/net/vpn/Vpn_Command.c)） | 所有对象/缓冲经 allocator；析构集中释放 |
| 错误处理 | [`try.h`](../../src/include/libobject/core/try.h)：`TRY/CATCH/FINALLY/EXEC/THROW_IF` | 全模块统一使用；函数**单一出口** `return ret;` |
| 日志 | `dbg_str(DBG_VIP/INFO/WARN/ERROR, ...)`（[`debug.h`](../../src/include/libobject/core/utils/dbg/debug.h)） | 新增 `SSH_*` 日志级别宏（对齐 `NET_*` 风格）|
| TCP + 事件驱动 | [`Client.h`](../../src/include/libobject/concurrent/net/Client.h) + `client_trustee()`；参考 [`Stun.c`](../../src/net/p2p/stun/Stun.c) 的用法 | 传输层直接复用 `Client`，收包走事件回调，不新写 socket 循环 |
| 事件/定时器 | `io_worker` / `timer_worker`（[`worker_api.h`](../../src/include/libobject/concurrent/worker_api.h)） | 连接超时、rekey 定时、keepalive 用 `timer_worker` |
| 容器/字符串 | `String`、`Vector`、`Linked_List`（core） | known_hosts 行解析、算法列表拼接 |
| 大数 | [`big_number.h`](../../src/include/libobject/core/utils/bn/big_number.h)（add/sub/mul/div） | **需补 `bn_mod_exp`**（DH-group14 / RSA 验签用）|
| 非对称（签名/协商） | `Akcipher` / `AkcipherDsa`（[`Akcipher.c`](../../src/crypto/akcipher/Akcipher.c)）**为空壳且无 sign/verify** | **不复用**：另建 `src/crypto/sign`、`src/crypto/kex`（见 §6.4）|
| 对称加密框架 | `Skcipher` + `SkcipherAlgo` / `SkcipherMode`（[`Skcipher.h`](../../src/include/libobject/crypto/Skcipher.h)） | 复用框架；按 `SkcipherModeCbc.c` 的样式**新增 CTR 模式** |
| AES | [`Aes.c`](../../src/crypto/skcipher/Aes.c)（现只有 ECB/CBC） | 复用 AES 内核，补 CTR 即可满足首版 `aes*-ctr` |
| 摘要框架 | `Digest` + `Digest_Sha1.c`（[`Digest.h`](../../src/include/libobject/encoding/Digest.h)） | 按同模式新增 `Digest_Sha256.c` / `Digest_Sha512.c` |
| 编解码 | [`base64.h`](../../src/include/libobject/encoding/base64.h)（encode/decode）、[`hex.h`](../../src/include/libobject/encoding/hex.h) | known_hosts 公钥解析、公钥导出、KAT 向量解码 |
| 文件 | [`File.h`](../../src/include/libobject/core/io/File.h) | 读取 `~/.ssh/known_hosts`、私钥文件 |
| CLI | `Command` + `add_option` + `REGISTER_APP_CMD`（参考 [`Vpn_Command.c`](../../src/net/vpn/Vpn_Command.c)） | 新增 `ssh` 子命令，参数风格一致（`--id/-i` 这类长短选项）|
| 测试框架 | `REGISTER_TEST_FUNC`（[`mockery.h`](../../src/include/libobject/mockery/mockery.h)）、`tests/test_compat.h` | 新增 `tests/net/test_ssh.c` |
| 构建 | `src/net`、`src/encoding`、`src/core` 为**递归 GLOB**；`src/crypto` 原本只在 Linux 列表，**本次已加入 Windows**（[`mk/windows.cmake`](../../mk/windows.cmake:50) 模块列表 + `object-crypto` 链接）| 新文件放 `src/net`/`src/encoding`/`src/core` 免改构建；放 `src/crypto` 两平台均可编 |

### 2.1 新增 / 修改文件清单

| 类型 | 文件 | 说明 |
| --- | --- | --- |
| 新增 | `src/net/ssh/packet.c` + `src/include/libobject/net/ssh/ssh_packet.h` | 明文报文编解码（RFC 4253 §6）|
| 新增 | `src/net/ssh/algo.c` + `src/include/libobject/net/ssh/ssh_algo.h` | name-list 算法协商 |
| 新增 | `src/net/ssh/kex.c` + `src/include/libobject/net/ssh/ssh_kex.h` | KEXINIT 编解码、算法协商、KEX_ECDH payload |
| 新增 | `src/net/ssh/wire.c` + `src/include/libobject/net/ssh/ssh_wire.h` | 线格式编码（uint32/string/mpint）|
| 新增 | `src/net/ssh/kex_crypto.c` + `src/include/libobject/net/ssh/ssh_kex_crypto.h` | exchange hash H、KDF、curve25519 共享密钥 |
| 新增 | `src/net/ssh/banner.c` + `src/include/libobject/net/ssh/ssh_banner.h` | 版本串生成/解析 |
| 新增 | `src/net/ssh/hostkey.c` + `src/include/libobject/net/ssh/ssh_hostkey.h` | 主机密钥/签名 blob 解析与 KEX 验签 |
| 新增 | `src/net/ssh/transport.c` + `src/include/libobject/net/ssh/ssh_transport.h` | banner、明文/加密报文收发（AES-CTR + HMAC-SHA256）、会话密钥 |
| 新增 | `src/net/ssh/kex_session.c` + `src/include/libobject/net/ssh/ssh_kex_session.h` | 客户端 KEX 会话：KEXINIT、curve25519、验签、NEWKEYS、密钥派生 |
| 新增 | `src/net/ssh/auth.c` + `src/include/libobject/net/ssh/ssh_auth.h` | 服务请求、none 探测、password / publickey（Ed25519）认证 |
| 新增 | `src/net/ssh/keyfile.c` + `src/include/libobject/net/ssh/ssh_keyfile.h` | 未加密 OpenSSH 私钥解析（Ed25519）|
| 新增 | `src/net/ssh/channel.c` + `src/include/libobject/net/ssh/ssh_channel.h` | session 通道、exec、stdout/stderr、exit-status |
| 新增 | `src/net/ssh/SSH_Internal.h` | 常量、状态枚举、算法表、内部结构（对齐 `Vpn_Internal.h`）|
| 实现 | `src/net/ssh/Client.c` | `SSH_Client` 门面：connect / auth_password / exec / close |
| 重写 | `src/net/ssh/Session.c` | 认证 + 通道聚合（一个连接可开多 channel，首版 1 个）|
| 新增 | `src/net/ssh/SSH_Command.c` + 头 | CLI：`xtools ssh`（见 §9）|
| 扩展 | `src/encoding/digest/Digest_Sha256.c`、`Digest_Sha512.c` | 摘要（复用 Digest 框架）|
| 扩展 | `src/crypto/skcipher/SkcipherModeCtr.c` | AES-CTR |
| 新增 | `src/crypto/sign/Sign.c`（统一门面类）、`src/crypto/sign/{ed25519.c,rsa_pkcs1.c}`、`src/crypto/curve25519/fe25519.{h,c}`、`src/crypto/kex/{x25519.c,DhGroup14.c}`、`src/crypto/aead/chacha20poly1305.c`（v2 才需要 AEAD）| 签名/验签与密钥协商，放 `src/crypto` 保持分层（**不复用 Akcipher**，见 §6.4）|
| 新增 | `src/core/utils/random/rng.c` | CSPRNG（urandom / BCryptGenRandom），**不要用 `bn_rand`** |
| 新增 | `src/core/utils/bn/bn_limb.{h,c}` | limb 核心层：加/减/比较/学校乘法/位操作/端序转换/Montgomery |
| 修改 | `src/core/utils/bn/big_number.c` | 新增 `bn_mod_exp`（基于 limb 层）、`bn_mod`（任意模取模）、`bn_prime`（Miller-Rabin）、CSPRNG 版 `bn_rand` |
| 新增 | `tests/net/test_ssh.c` | 单测 + 手工互通命令 |
| 新增 | `doc/net/ssh/README.md` | 使用/构建/排障（实现完成后补）|

M6（sshd，增量，不改上述协议层）：

| 类型 | 文件 | 说明 |
| --- | --- | --- |
| 重写 | `src/net/ssh/Server.c` | `SSH_Server` 门面 + 多连接管理（复用 `concurrent/net/Server`）|
| 扩展 | `src/net/ssh/Kex.c` | 增加 `server_step`：回 `KEX_ECDH_REPLY`、用 host key 签 H |
| 扩展 | `src/net/ssh/Auth.c` | 增加服务端请求处理 + 策略回调 |
| 扩展 | `src/net/ssh/Channel.c` | 增加 `CHANNEL_OPEN`/`exec` 接收端、多通道并发 |
| 新增 | `src/net/ssh/SSHD_Command.c` + 头 | CLI：`xtools sshd` |

> 现有 `src/net/ssh/Server.c` 首版保持空壳；M6 起按上表增量实现，**不重写 Transport/Kex 骨架**。

> **构建注意**：`src/net`、`src/encoding`、`src/core`、`src/crypto` 现在都在两平台模块列表里，
> 新文件靠递归 GLOB 自动纳入（加完文件需重跑一次 `cmake` 刷新 GLOB；只改 `.h` 不需要）。
> Windows 侧 `object-crypto` 的链接也已启用（原先被注释掉）。

## 3. 分层与职责

```mermaid
flowchart TD
    CMD["SSH_Command<br/>(xtools ssh ...)"] --> CLI["SSH_Client<br/>(配置/连接/exec)"]
    CLI --> SESS["SSH_Session<br/>(认证 + 通道)"]
    SESS --> TR["SSH_Transport<br/>(报文集/序号/加密)"]
    TR --> KEX["Kex<br/>(协商/密钥交换/KDF)"]
    TR --> CRY["crypto<br/>(Digest/Skcipher/X25519/Ed25519/RNG)"]
    TR --> TCP["Client<br/>(TCP + 事件线程)"]
    SESS --> AUTH["Auth"]
    SESS --> CH["Channel"]
```

- **Transport** 只关心"发送/接收一个 SSH 报文"，对上暴露 `send(type, payload)` / `recv(&type, &payload)`；
- **Kex** 只做算法协商与密钥材料生成，不碰 socket；
- **Auth / Channel** 只做消息层语义；
- **SSH_Client** 是对外门面（等价 `vpn_run` 的角色），命令行只调它；
- 收包全部在事件线程（`client_trustee` 回调）里处理，**回调中禁止阻塞/睡眠**（与 `Stun.c`/`vpn.c` 同约定）。

### 3.1 双角色设计（为后续 sshd 预留）

角色只影响**动作**，不影响**报文格式与状态机骨架**。所有模块用 `role` 参数或方向掩码分派，
新增服务端时不改协议层。

| 模块 | 客户端（首版） | 服务端（M6 增量） | 共用部分 |
| --- | --- | --- | --- |
| `Transport` | 发送/接收、NEWKEYS、rekey | 同左（**完全对称**）| 报文编解码、序号、加解密、状态骨架 |
| `Kex` | 发 `KEX_ECDH_INIT`；验主机签名 | 回 `KEX_ECDH_REPLY`（Q_S + 用 host key 签 H）；声明 `ext-info-s`/`server-sig-algs` | 算法协商、X25519、KDF、exchange hash |
| `Auth` | 发 `USERAUTH_REQUEST` | 处理请求、回调策略（口令校验/公钥校验）、回 SUCCESS/FAILURE | 消息编解码、方法枚举 |
| `Channel` | 打开 session、发 exec、收 stdout/stderr/exit-status | 接受 CHANNEL_OPEN、处理 exec、产出数据与 exit-status、支持多通道 | channel 对象、窗口/流量控制 |
| 主机密钥 | 只做**验签** | 加载/生成 host key 并对 H **签名** | Ed25519/RSA 的 sign/verify 成对实现（§6.4）|

分派表按"消息类型 + 方向"注册，后续加消息（含服务端专用）只加一行：

```c
typedef enum { SSH_ROLE_CLIENT = 0, SSH_ROLE_SERVER } ssh_role_t;

#define SSH_DIR_C2S 0x1
#define SSH_DIR_S2C 0x2

typedef int (*ssh_msg_handler_t)(SSH_Session *, const uint8_t *body, int len);
typedef struct ssh_msg_entry_s {
    uint8_t           type;     /* SSH_MSG_* */
    uint8_t           dir;      /* 允许方向（C2S / S2C / 双向）*/
    ssh_msg_handler_t handler;
} ssh_msg_entry_t;
```

约束：
- `Transport`/`Kex` 中**不得出现**"客户端总是先发"之类假设——双方都可以先发 KEXINIT；
- 认证与通道的**状态迁移**共用，只是触发方不同；
- 服务端专属能力（多通道并发、authorized_keys、口令策略）只加在 `Auth`/`Channel` 层，不动 `Transport`；
- 服务端的主机密钥文件格式（PEM/OpenSSH）解析放 `src/crypto/sign/`，与客户端私钥解析共用一套。

## 4. 状态机

### 4.1 传输层

| 状态 | 事件 | 动作 | 失败处理 |
| --- | --- | --- | --- |
| `SSH_ST_WAIT_BANNER` | 收到 `SSH-2.0-...\r\n` | 校验版本、记对端软件版本 | 非 `SSH-2.0` → 关闭 |
| `SSH_ST_KEXINIT_SENT` | 收到对端 KEXINIT | 按 §6 协商算法 | 无交集 → `SSH_ERR_NO_ALGO` |
| `SSH_ST_KEX` | KEX 包 | curve25519 / DH 计算，派生密钥 | 校验失败 → 关闭 |
| `SSH_ST_NEWKEYS` | 收发 `NEWKEYS` | 切换收发密钥、重置序号（strict-kex）| — |
| `SSH_ST_SERVICE` | `SERVICE_REQUEST ssh-userauth` | 收到 ACCEPT | 拒绝 → 失败 |
| `SSH_ST_AUTH` | 认证包 | 见 §4.2 | 认证失败上抛 |
| `SSH_ST_READY` | 数据/通道包 | 交给 Channel 分发 | — |
| `SSH_ST_REKEY` | 对端 `KEXINIT`（任意时刻）| 暂停业务包、重新协商、恢复 | 失败 → 关闭连接 |
| `SSH_ST_CLOSED` | `DISCONNECT` / socket 断 | 释放资源 | — |

**服务端差异（M6）**：状态骨架不变，只是触发方不同——

- `SSH_ST_SERVICE`：**等待** `SERVICE_REQUEST`（客户端发起），回 `SERVICE_ACCEPT`；
- `SSH_ST_AUTH`：**处理** `USERAUTH_REQUEST`（password/publickey/keyboard-interactive），回 `SUCCESS/FAILURE`；
- `SSH_ST_READY`：可能收到 `CHANNEL_OPEN` / `CHANNEL_REQUEST(exec)`，并主动发 `CHANNEL_DATA` / `exit-status` / `CHANNEL_CLOSE`；
- rekey 可由任一方发起，处理路径完全相同（`SSH_ST_REKEY`）。

### 4.2 认证层

```
none 探测 -> 读可接受方法列表
   ├─ password                -> USERAUTH_REQUEST(password)
   ├─ keyboard-interactive    -> INFO_REQUEST / INFO_RESPONSE（PAM 类服务器必需）
   └─ publickey               -> 先 probe（不带签名）再带签名重发
成功: USERAUTH_SUCCESS；失败: USERAUTH_FAILURE(methods, partial_success)
```

服务端（M6）为同一流程的镜像：接收 `USERAUTH_REQUEST` → 经 `ssh_server_cfg_t` 回调校验
（§7.3）→ 回 `SUCCESS/FAILURE`；`partial_success` 支持多因子。

### 4.3 通道层

```
CHANNEL_OPEN(session) -> OPEN_CONFIRMATION
  -> CHANNEL_REQUEST(exec, want_reply=1) -> CHANNEL_SUCCESS
  -> CHANNEL_DATA / EXTENDED_DATA(stderr) / WINDOW_ADJUST
  -> CHANNEL_EOF -> CHANNEL_REQUEST(exit-status) -> CHANNEL_CLOSE
```

服务端（M6）：接收 `CHANNEL_OPEN(session)` → 回 `OPEN_CONFIRMATION` → 接收 `exec` →
经回调执行命令 → 发 `CHANNEL_DATA`（stdout）/`EXTENDED_DATA`（stderr）→ `exit-status` → `CLOSE`；
`Channel` 对象本身无角色，读写与窗口逻辑共用，只有请求处理函数按方向注册。

## 5. 报文格式与编解码

### 5.1 二进制报文（加密前）

```
uint32 packet_length      // 不含本字段与 MAC
byte   padding_length     // 使 (4+1+payload+padding) 为块大小(或 8)整数倍
byte   payload[]          // SSH_MSG_*
byte   random_padding[]
```

### 5.2 编解码接口

```c
/* 发送一个 SSH 报文（自动加 padding、加密、MAC、序号自增） */
static int __transport_send(SSH_Transport *t, uint8_t msg_type,
                            const uint8_t *body, int body_len);

/* 阻塞语义由事件回调驱动：每次可读时取出一个完整报文 */
static int __transport_recv(SSH_Transport *t, uint8_t *msg_type,
                            uint8_t *body, int *body_len);
```

- 缓冲：`SSH_MAX_PACKET` 默认 **64KB**（RFC 4253 要求至少支持 35KB；OpenSSH 的 channel data 单包常见 32KB）；
  通道打开时按它声明 `initial window` / `max packet`，避免服务端发来超缓冲报文；
- **不做动态拼包**：事件回调里先读 4 字节长度，再读剩余（`Client` 已保证全双工流式语义）；
- 序号：`uint32 seq` 单调自增；strict-kex 时 `NEWKEYS` 后重置 0；
- **未知 `msg_type` 一律忽略并打 `DBG_DETAIL`**（`EXT_INFO`/`DEBUG`/`IGNORE` 等），保证与 OpenSSH 的前向兼容。

### 5.3 数据编码工具

| 类型 | 编码 | 备注 |
| --- | --- | --- |
| `byte` / `uint32` / `uint64` | 大端 | 统一 `__put_u32/__get_u32` 小工具 |
| `string` | `uint32 len + bytes` | 不加密钥材料 |
| `mpint` | `uint32 len + 大端补码` | 0 值编码为长度 0；**最容易出错**，单测覆盖 |
| `name-list` | 逗号分隔 ASCII | 算法协商用 |

## 6. 算法与协商

### 6.1 首版套件（保证互通的最小集）

| 环节 | 首版 | 说明 |
| --- | --- | --- |
| KEX | `curve25519-sha256`（RFC 8731）| 主流实现全支持；无大数模幂依赖 |
| KEX 兜底 | `diffie-hellman-group14-sha256` | 老设备/JSch；依赖新增 `bn_mod_exp` |
| 主机密钥 | `ssh-ed25519`、`rsa-sha2-256` | OpenSSH 8.8+ 已禁 `ssh-rsa`(SHA-1)，必须做 rsa-sha2 |
| 加密 | `aes128-ctr`、`aes256-ctr` | 复用现有 AES，补 CTR 模式 |
| MAC | `hmac-sha2-256` | 需新增 SHA-256 + HMAC |
| 压缩 | `none` | — |

### 6.2 后续套件（只加表项，不改协议）

| 版本 | 新增 | 收益 |
| --- | --- | --- |
| v2 | `chacha20-poly1305@openssh.com`、`aes128-gcm@openssh.com` | AEAD，去独立 MAC，更快 |
| v3 | `sntrup761x25519-sha512`（PQ 混合）、`rsa-sha2-512`、`ecdsa-sha2-nistp256` | 抗量子 / 兼容更多主机密钥 |
| legacy（默认关） | `diffie-hellman-group14-sha1`、`ssh-rsa`、`aes128-cbc`、`hmac-sha1` | 老交换机；必须显式 `--legacy` 才启用并告警 |

### 6.3 协商规则（硬性）

1. 客户端列表按**偏好顺序**排列，服务器取**第一个双方都支持**的项；
2. 名字必须与 RFC/OpenSSH 完全一致，**不得自造**；
3. 无交集 → 明确报错（`no matching kex/cipher/mac/hostkey`），**不静默降级**；
4. `ext-info-c`：声明后解析 `SSH_MSG_EXT_INFO` 的 `server-sig-algs`，据此选择 `rsa-sha2-256` 还是 `ssh-rsa`；
5. `kex-strict-c-v00@openssh.com`（Terrapin 缓解）：实现并在 `NEWKEYS` 后重置序号；
6. 主机密钥校验默认 **strict**：`known_hosts` 命中且匹配才继续；未知主机默认失败，
   提供显式 `--accept-new`（写入 known_hosts）与 `--insecure-skip-hostkey`（仅调试，日志 ERROR）。

### 6.4 与 akcipher 的关系（重要）

SSH **不使用公钥加密**，因此不复用现有的 `Akcipher`（它只定义了
`generate_keys/get_public_key/get_private_key/encrypt/decrypt/compare_keys`，
且实现是空壳，见 [`Akcipher.c`](../../src/crypto/akcipher/Akcipher.c)）。
SSH 需要的是两类能力，单独建模块：

| 模块 | 接口 | 首版实现 | 用途 |
| --- | --- | --- | --- |
| `src/crypto/sign/` | `Sign` 类（算法由 `set_alg` 选择）+ `verify/sign` | `ed25519.c`（必需）、`rsa_pkcs1.c`（首版兼容老服务器）| 主机密钥验签、公钥认证签名 |
| `src/crypto/kex/` | `x25519_shared(priv, peer_pub)` / `dh_group14_shared(...)` | `x25519.c`（必需）、`DhGroup14.c`（兜底）| 密钥交换，产出共享密钥 |

这样做的好处：接口只保留 SSH 真正需要的两个动作；与 `Skcipher`（对称）/`Digest`（摘要）
形成"对称 / 摘要 / 签名 / 协商"的清晰分类；后期加 ECDSA、PQ 签名只需新增文件，不影响协议层。

> `Akcipher`/`AkcipherDsa` 保持原样不动（历史代码），本文与实现都不依赖它。

## 7. 关键数据结构

沿用现有风格：`Obj` 派生 + 方法指针 + `DEFINE_CLASS`；内部结构放 `SSH_Internal.h`。

```c
/* 算法描述：静态 const 表，新增算法只加一行（同 vpn 控制帧分派表的思路） */
typedef struct ssh_alg_s {
    const char *name;        /* 线上名字，如 "aes128-ctr" */
    int         key_len;     /* 字节 */
    int         iv_len;
    int         block_size;  /* 流式为 1 */
    int         is_aead;
    int         digest_len;  /* 仅 MAC */
} ssh_alg_t;

typedef enum {
    SSH_ST_WAIT_BANNER = 0,
    SSH_ST_KEXINIT_SENT,
    SSH_ST_KEX,
    SSH_ST_NEWKEYS,
    SSH_ST_SERVICE,
    SSH_ST_AUTH,
    SSH_ST_READY,
    SSH_ST_REKEY,
    SSH_ST_CLOSED,
} ssh_state_t;

typedef struct ssh_cipher_ctx_s {
    const ssh_alg_t *alg;
    void            *impl;      /* Skcipher / ChaCha20-Poly1305 句柄 */
    uint8_t          iv[16];
    uint64_t         bytes;     /* 触发 rekey 的计数 */
} ssh_cipher_ctx_t;

/* 协商结果 + 密钥交换中间态（Kex.c 内使用） */
typedef struct ssh_kex_s {
    const ssh_alg_t *kex;        /* 选中的 KEX 算法 */
    const ssh_alg_t *hostkey;    /* 选中的主机密钥算法 */
    const ssh_alg_t *cipher_c2s, *cipher_s2c;
    const ssh_alg_t *mac_c2s,    *mac_s2c;

    uint8_t  client_pub[32];     /* 本端临时公钥（curve25519） */
    uint8_t  server_pub[32];     /* 对端临时公钥 */
    uint8_t  shared[32];         /* X25519 结果 */
    uint8_t  exchange_hash[32];  /* H：签名与 KDF 的输入 */
    uint8_t  k_s[512];           /* 服务器主机公钥 blob */
    int      k_s_len;

    /* KDF 产物（IV/key/MAC key，长度按 §6.1 套件） */
    uint8_t  iv_c2s[16];
    uint8_t  iv_s2c[16];
    uint8_t  key_c2s[32];
    uint8_t  key_s2c[32];
    uint8_t  mac_c2s[32];
    uint8_t  mac_s2c[32];
} ssh_kex_t;

### 7.1 对外接口（`src/include/libobject/net/ssh/Client.h`）

```c
typedef struct ssh_cfg_s {
    const char *host;
    const char *service;        /* "22" 或字符串端口 */
    const char *user;
    const char *password;       /* 二选一：口令 */
    const char *key_path;       /* 二选一：私钥（ed25519 / rsa） */
    const char *known_hosts;    /* NULL = ~/.ssh/known_hosts */
    int  accept_new;            /* 1 = 未知主机写入 known_hosts（默认 0 = 失败）*/
    int  insecure_skip_hostkey; /* 仅调试：1 = 不校验（日志 ERROR）*/
    int  legacy;                /* 1 = 允许 §6.2 legacy 算法 */
    int  timeout_ms;
} ssh_cfg_t;

/* 返回 0 = 成功；负值 = 失败。out/err 由调用方提供缓冲，可为 NULL。 */
int ssh_exec(const ssh_cfg_t *cfg,
             const char *command,
             char *out, int out_size, int *out_len,
             char *err, int err_size, int *err_len,
             int *exit_status);
```

### 7.2 错误码

沿用现有"负值即失败"的约定，集中定义在 `SSH_Internal.h`：

| 码 | 名称 | 含义 |
| --- | --- | --- |
| -1 | `SSH_ERR_FAIL` | 通用失败（详见日志）|
| -2 | `SSH_ERR_NET` | TCP 连接/读写出错 |
| -3 | `SSH_ERR_PROTO` | 报文格式/状态机错误 |
| -4 | `SSH_ERR_NO_ALGO` | 算法无交集（kex/cipher/mac/hostkey）|
| -5 | `SSH_ERR_HOSTKEY` | 主机密钥未知/不匹配/验签失败 |
| -6 | `SSH_ERR_AUTH` | 认证失败（方法/口令/密钥）|
| -7 | `SSH_ERR_TIMEOUT` | 连接/握手/认证超时 |
| -8 | `SSH_ERR_CHANNEL` | 通道打开/执行失败 |

### 7.3 服务端接口（M6 预留，先定形状）

```c
typedef struct ssh_server_cfg_s {
    const char *bind_host, *bind_service;   /* "0.0.0.0", "22" */
    const char *host_key_path;              /* ed25519/rsa 主机私钥 */
    const char *authorized_keys;            /* NULL = ~/.ssh/authorized_keys */
    int  max_sessions;                      /* 并发连接上限 */

    /* 认证策略回调：返回 1=接受，0=拒绝（与 CLI 解耦，便于嵌入）*/
    int (*verify_password)(const char *user, const char *password, void *opaque);
    int (*verify_pubkey)(const char *user, const char *algo,
                         const uint8_t *pub_blob, int blen, void *opaque);
    void *opaque;

    /* 命令执行策略：返回子进程/线程句柄或 -1；实现方负责重定向 */
    int (*exec)(const char *user, const char *cmd, void *opaque,
                int *stdin_fd, int *stdout_fd, int *stderr_fd);
} ssh_server_cfg_t;

/* 阻塞运行（Ctrl+C / break_flag 退出），与 vpn_run 风格一致 */
int sshd_run(const ssh_server_cfg_t *cfg);
```

设计要点：
- 服务端复用现有 `Server`/`Inet_Tcp_Server`（`src/concurrent/net`）接受连接，每连接一个 `SSH_Session`；
- `exec` 回调把"怎么执行命令"留给调用方（本地 fork/exec、受限 shell、容器等），协议层只做通道与流控；
- 认证、授权、审计全部经回调/钩子，便于后续接 PAM 或设备用户库。

typedef struct SSH_Transport_s {
    Obj parent;

    int (*construct)(SSH_Transport *, char *);
    int (*deconstruct)(SSH_Transport *);

    int (*send_packet)(SSH_Transport *, uint8_t, const uint8_t *, int);
    int (*recv_packet)(SSH_Transport *, uint8_t *, uint8_t *, int *);

    Client          *client;        /* 复用 concurrent/net/Client */
    ssh_role_t       role;          /* 客户端首版；服务端(M6)复用同一结构 */
    ssh_state_t      state;
    uint32_t         seq_in, seq_out;

    ssh_cipher_ctx_t enc, dec;
    ssh_kex_t        kex;           /* 算法协商结果 + 中间密钥材料 */
    void            *mac_in, *mac_out;

    uint8_t          session_id[32];/* 首次 KEX 的 H，用于后续 KDF */
    uint64_t         rekey_bytes;   /* 默认 1GB，或 1h 定时 */
    void            *rekey_worker;  /* timer_worker */
} SSH_Transport;
```

约束：
- 结构体字段按"配置 → 运行时 → 统计"分组，与 `vpn_ctx_t` / `Stun` 一致；
- 所有 `*_t` 用 `allocator_mem_zalloc` 分配，`deconstruct` 里成对释放；
- 算法表 `static const ssh_alg_t ssh_ciphers[] = {...}` 放 `SSH_Internal.h` 对应 .c 文件，
  **不引入运行时注册表**（保持简单，编译期可见）。

## 8. 连接时序

```mermaid
sequenceDiagram
    participant C as SSH_Client
    participant T as Transport
    participant S as Server(OpenSSH)
    C->>T: connect(host, port)
    S-->>T: "SSH-2.0-OpenSSH_9.x\r\n"
    T-->>S: "SSH-2.0-libobject_ssh\r\n"
    T->>S: KEXINIT(curve25519-sha256, ssh-ed25519, aes128-ctr, hmac-sha2-256)
    S-->>T: KEXINIT(...)
    T->>S: KEX_ECDH_INIT(Q_C)
    S-->>T: KEX_ECDH_REPLY(K_S, Q_S, sig)
    Note over T: 校验主机密钥(known_hosts) + 验签
    T->>S: NEWKEYS
    S-->>T: NEWKEYS
    T->>S: SERVICE_REQUEST ssh-userauth
    T->>S: USERAUTH_REQUEST(password | publickey)
    S-->>T: USERAUTH_SUCCESS
    T->>S: CHANNEL_OPEN session
    T->>S: CHANNEL_REQUEST exec("cmd")
    S-->>T: CHANNEL_DATA(stdout) / EXTENDED_DATA(stderr)
    S-->>T: CHANNEL_EOF + exit-status + CHANNEL_CLOSE
```

## 9. 代码风格与实现约定（与当前仓库统一）

1. **文件内布局**：头注释（`@file/@Synopsis/@author/@date` 可选，与旧文件一致）→ `#include` → 文件级 helper（`ssh_<module>_` 前缀）→ 对外实现 → 末尾 `DEFINE_CLASS` / `DEFINE_COMMAND`；
2. **函数命名**：OO vfunc 用 `__xxx()`；纯 C helper 与公共 API 用 `ssh_<module>_xxx()`，同模块主语一致；测试入口 `test_ssh_*`；
3. **错误处理**：`TRY { ... EXEC(...); THROW_IF(cond, -1); } CATCH (ret) {} FINALLY {}`，函数单一出口；失败返回负值；
4. **日志**：只走 `dbg_str`，级别语义按现有约定（`VIP` 关键流程、`INFO` 协议状态变化、`WARN` 可恢复异常、`ERROR` 失败）；新增 `SSH_*` 宏与 `NET_*` 并列；
5. **内存**：对象与长期结构用 allocator；协议报文的临时缓冲可用 `malloc/free`（必须成对释放）；定长协议字段用栈数组；
6. **并发**：单事件线程模型——socket 读、定时器、状态机都在事件线程；主线程只做阻塞等待（同 `vpn_run`）；
7. **CLI**：`SSH_Command` 按 `Vpn_Command.c` 模板（`add_option` + `__run_command` + `DEFINE_COMMAND`），
   选项命名风格沿用现有长短选项；
8. **不做隐式行为**：算法/路径/默认值全部显式；配置结构体零初始化后逐项赋值（同 `vpn_cfg_t`）。

### 9.1 CLI 草案

```text
xtools ssh [-p <port>] [-k <私钥文件>] [-P <密码>]
           [user@]host [远程命令...]
```

- 成功：远程输出写到 stdout；失败：退出码 = 远端 `exit-status`，本地错误用负值并打日志；
- `--legacy`：显式启用 §6.2 的老算法集，日志 WARN。

服务端（M6，同一套 Transport/Kex/Channel）：

```text
xtools sshd -l <bind>:<port> --host-key <私钥> [--authorized-keys <path>]
            [--allow-user <user>]... [--max-sessions <n>] [--legacy]
```

- 口令校验/命令执行通过 `ssh_server_cfg_t` 回调注入（§7.3），CLI 层只做默认实现（本地用户/PAM 可选）；
- 默认只允许公钥认证；口令认证需显式 `--allow-password`（避免默认暴露暴力破解面）。

## 10. 实现计划与验收

| 里程碑 | 内容 | 验收标准 |
| --- | --- | --- |
| **M0** 原语 | SHA-256/512 ✅、HMAC-SHA256 ✅、AES-CTR ✅、X25519 ✅、Ed25519 ✅、RSA PKCS#1 ✅、CSPRNG ✅、`bn_mod_exp`/`bn_mod`/`bn_prime` ✅ | 全部通过 RFC/FIPS 测试向量（KAT）；mockery 单测 |
| **M1** 传输层 | banner、KEXINIT 协商、curve25519 密钥交换、报文编解码、strict-kex、rekey | 与 OpenSSH server 完成 KEX 并 NEWKEYS；抓包与 `ssh -vvv` 对照 |
| **M2** 认证 | none/password/keyboard-interactive/publickey、`server-sig-algs`、banner | 三种认证方式各连通一次；错误密码给出明确错误 |
| **M3** 通道 | exec、stdout/stderr、窗口调整、exit-status | 远端 `echo ok` 输出/退出码正确；传 10MB 输出不卡死 |
| **M4** 健壮性 | 未知消息忽略、畸形包拒绝、超时、断线、rekey 中途 | 与 Dropbear / Go server 互通；fuzz 不崩 |
| **M5** 集成 | `SSH_Command`、文档、全量回归 | `xtools ssh` 可用；两平台全量测试通过 |
| **M6** sshd（后续） | 复用 Transport/Kex/Channel：`server_step`（ECDH_REPLY + host key 签名）、服务端认证、`CHANNEL_OPEN/exec` 接收端、`SSH_Server` 多连接 | OpenSSH/PuTTY 客户端能登录并执行命令；不支持 pty/sftp（再后续）|

> M6 的验收前提：M1–M4 的协议层没有任何"客户端专属"假设（§3.1），否则先重构再继续。

## 11. 测试方案

### 11.1 单元测试（mockery：`REGISTER_TEST_FUNC`）

> 约定：**测试文件统一放 `tests/`**（不在 `src/` 里内嵌测试）；命名 `test_<模块>_<主题>`。

| 文件 | 用例 | 覆盖 |
| --- | --- | --- |
| `tests/encoding/test_digest_sha256.c` | `test_digest_sha256` / `_incremental` | FIPS 180-4 向量（空串/abc/两分块）+ 逐字节增量 |
| `tests/encoding/test_digest_sha512.c` | `test_digest_sha512` | FIPS 180-4 向量（空串/abc/两分块）|
| `tests/encoding/test_hmac.c` | `test_hmac_sha256` / `test_hmac_sha512` | RFC 4231 case 1/2/6（SHA256）+ case 1（SHA512）|
| `tests/crypto/test_ed25519.c` | `test_ed25519_pubkey` / `_sign` / `_verify` / `_negative` | RFC 8032 向量 1~3 + 负向 |
| `tests/net/test_ssh_packet.c` | `test_ssh_packet_roundtrip` / `_negative` | 报文填充/长度/截断/缓冲边界 |
| `tests/encoding/test_hex.c` | `test_hex` | hex 编解码（大小写/奇数长度/非法字符/缓冲）|
| `tests/net/test_ssh_kex_session.c` | `test_ssh_banner` / `_kex_negotiate` / `_ecdh_payload` | banner、协商顺序/无交集、ECDH 往返/截断 |
| `tests/net/test_ssh_hostkey.c` | `test_ssh_hostkey_ed25519` / `_rsa` / `_negative` | 主机密钥解析、Ed25519/RSA 验签、篡改/截断/算法拒绝 |
| `tests/net/test_ssh_transport.c` | `test_ssh_transport_handshake` / `_negative` / `_encrypted` | banner→KEXINIT→ECDH→验签→NEWKEYS 端到端、A~F 对照、篡改签名/拒绝主机密钥、加密收发/MAC 校验 |
| `tests/net/test_ssh_keyfile.c` | `test_ssh_keyfile_ed25519` / `_negative` | OpenSSH Ed25519 私钥解析、seed->pub 校验、截断/非 PEM |
| `tests/net/test_ssh_live.c` | `test_ssh_live` | 真实 OpenSSH 互通（`LIBOBJECT_SSH_HOST/PORT[/USER/PASSWORD/KEY]`，未设置则跳过）：握手 + 服务接受 + 可选 none/password/publickey 认证 + exec 命令 |
| `tests/net/test_ssh_kex_crypto.c` | `test_ssh_wire` / `_kex_hash` / `_kex_derive` / `_curve25519` | 线格式、H/A~F 与 Python 对照、RFC 7748 共享密钥 |
| `tests/net/test_ssh_kex.c` | `test_ssh_kexinit_roundtrip` / `_negative` | KEXINIT 编解码、截断/超长/尾部冗余 |
| `tests/net/test_ssh_algo.c` | `test_ssh_algo` | 客户端顺序优先、无交集、前缀不误匹配 |
| `tests/crypto/test_sign.c` | `test_sign_dispatch` / `_rsa` / `_ed25519` | 门面分派与 RSA/Ed25519 走 OO 接口 |
| `tests/crypto/test_rsa_pkcs1.c` | `test_rsa_pkcs1_verify` / `_sign` / `_negative` | 1024-bit 密钥、SHA-256/512、篡改/错误消息 |
| `tests/crypto/test_aes_ctr.c` | `test_aes_ctr` | NIST SP 800-38A F.5.1/F.5.3；`Ctr(Aes)` 框架、切片、解密还原 |
| `tests/crypto/test_x25519.c` | `test_x25519` / `test_x25519_dh` | RFC 7748 §5.2 两组向量 + §6.1 DH |
| `tests/core/test_bn_mod_exp.c` | `test_bn_mod_exp` / `_invalid` | 小整数/64-bit/128-bit/2048-bit RSA 形状/指数 0/非法输入 |
| `tests/core/test_bn_limb.c` | `test_bn_limb_*` | 进位/借位/比较/128 位乘法/端序/Montgomery（1 limb + 4 limb KAT）|
| `tests/core/test_bn_prime.c` | `test_bn_prime_*` / `test_bn_rand` | 64 位确定性 MR、128 位 Fermat、随机性、非法参数 |
| `tests/core/test_bn_mod.c` | `test_bn_mod` / `_big` / `_invalid` | 小整数/128 位/偶数模/2048 位/边界 |
| `tests/core/test_rng.c` | `test_rng_bytes` | CSPRNG 冒烟（非确定性）|
| `tests/net/test_ssh.c`（M1 起） | `test_ssh_codec_mpint` / `_packet` 等 | 编码边界与报文解析 |

已落地（M0 部分）：

| 模块 | 实现 | 测试 |
| --- | --- | --- |
| SHA-256 / SHA-512 | `src/encoding/digest/{sha256,sha512}.c` + `Digest_Sha256/512.c` | ✅ |
| HMAC-SHA256/512 | `src/encoding/digest/hmac.c` | ✅ |
| AES-CTR | `src/crypto/skcipher/SkcipherModeCtr.c`（`Ctr(Aes)`）| ✅ |
| X25519 | `src/crypto/kex/x25519.c` + `src/crypto/curve25519/fe25519.c` | ✅ |
| Ed25519 | `src/crypto/sign/ed25519.c`（RFC 8032 向量 1~3）| ✅ |
| Sign 门面 | `src/crypto/sign/Sign.c`（`set_alg` + 统一 verify/sign）| ✅ |
| SSH 报文/协商 | `src/net/ssh/packet.c`、`algo.c`、`kex.c`、`wire.c` | ✅（M1 部分）|
| KEX 密码学 | `src/net/ssh/kex_crypto.c`（H / KDF / curve25519 共享密钥）| ✅（M1 部分）|
| banner / KEX 报文 | `banner.c`、`kex.c` | ✅（M1 部分）|
| 主机密钥/验签 | `hostkey.c`（Ed25519 / rsa-sha2-256/512，拒绝 ssh-rsa）| ✅（M1 部分）|
| 传输层握手 | `transport.c`、`kex_session.c`（banner/KEXINIT/ECDH/NEWKEYS/密钥派生）| ✅（M1 部分）|
| 加密报文管线 | `transport.c`（AES-CTR + HMAC-SHA256、序号、MAC 校验）| ✅（M1 部分）|
| 真实互通 | `test_ssh_live`（docker OpenSSH：banner/KEX/NEWKEYS/ssh-userauth）| ✅（M1 验收）|
| 认证 | `auth.c`（service request / none 探测 / password）| ✅（M2 部分）|
| 公钥认证 | `auth.c` + `keyfile.c`（Ed25519 publickey、未加密 OpenSSH 私钥）| ✅（M2 部分）|
| 通道 | `channel.c`（session/exec、stdout/stderr、exit-status、窗口调整）| ✅（M3 部分）|
| 客户端门面 / CLI | `Client.c`（connect/auth_password/exec）、`SSH_Command.c`（`xtools ssh`）| ✅（可用）|
| RSA PKCS#1 v1.5 | `src/crypto/sign/rsa_pkcs1.c`（verify/sign，SHA-256/512）| ✅ |
| CSPRNG | `src/core/utils/random/rng.c` | 冒烟（非确定性）|
| limb 核心层 | `src/core/utils/bn/bn_limb.{h,c}`（加/减/比较/乘法/位操作/Montgomery）| ✅ |
| 模幂 / 取模 / 素数 | `src/core/utils/bn/big_number.c`（`bn_mod_exp`、`bn_mod`、`bn_prime`、CSPRNG 版 `bn_rand`）| ✅ |
| ECDSA P-256 / DhGroup14 / 私钥加密格式 | 待实现（后续）| 待补 |

### 11.2 互通测试（命令行）

```bash
# 本地起 OpenSSH server（docker），验证 password / publickey / exec
docker run --rm -d -p 2222:22 --name sshd-test linuxserver/openssh-server
xtools ssh -p 2222 -P test test@127.0.0.1 "echo ok"

# Dropbear（更严格的报文解析）
# Go x/crypto/ssh 写的测试服务端（可注入畸形包）
```

对照工具：`ssh -vvv`、`ssh -Q kex/cipher/mac/key`、`tcpdump`。

M6 服务端互通（后续）：用 **OpenSSH / PuTTY / WinSCP** 作为客户端连我们的 `sshd`，
覆盖公钥登录、口令登录（显式开启）、exec、错误密钥、超额会话。

### 11.3 回归

- `python devops.py test -p linux` / `-p windows` 不允许新增失败；
- 新增用例在 `tests/net/test_ssh.c` 注册，命名 `test_ssh_*`。

## 12. 风险与对策

| 风险 | 对策 |
| --- | --- |
| 自研密码学出错 | 只移植**公开参考实现**；KAT 全量覆盖；常量时间实现（禁查表分支）|
| MPINT/签名编码错（KEX 验签失败）| 单测覆盖 0/负数/前导零；用 `ssh -vvv` 对照 |
| 与 OpenSSH 扩展不兼容（EXT_INFO/strict-kex）| M1 就实现"忽略未知消息"与严格 KEX，早测 |
| rekey 处理遗漏（大文件断链）| M1 加 rekey 状态与 1GB/1h 阈值测试 |
| 主机密钥校验被用户关闭导致 MITM | 默认 strict；`--insecure-skip-hostkey` 打 ERROR 且文档红字警告 |
| ~~`bn_rand` 使用 `rand()`~~（已修复）| `bn_rand`/`bn_prime` 已改用 CSPRNG（`/dev/urandom` / `RtlGenRandom`）|
| Windows 编译差异 | 复用 `Inet_Tcp_Socket` 双实现；CI 跑 `-p windows` |
| （M6）服务端被暴力破解/滥用 | 默认仅公钥认证；`max_sessions`；认证失败退避；日志留痕 |
| （M6）host key 泄漏/权限 | 主机私钥文件权限检查（非 600 告警）；不支持从命令行传内容 |
| 协议层写死客户端假设，导致 M6 返工 | §3.1 的双角色约束 + M1 起就按 role 参数实现（即使只有 client 分支）|

## 13. 实现约定与设计决策（已落地）

本节记录实现过程中确定、且后续修改必须遵守的约定。

### 13.1 文件与命名

通用编码规范见 [`doc/coding_style.md`](../../coding_style.md)。SSH 模块额外约定：

- 公共 API 与 static helper 统一使用 `ssh_<module>_*` 主语，例如 `ssh_channel_open_session` 与 `ssh_channel_send_window_adjust`；
- OO 类/vfunc 实现保留 `__construct`、`__deconstruct`、`__connect`、`__exec`、`__run_command` 等 `__` 前缀；
- 测试入口统一 `test_ssh_*`，测试 helper 按操作对象加主语（`fake_server_*`、`test_client_*`、`bytebuf_*`、`endpoint_*`、`expect_*`）。

### 13.2 `ssh_wire` 读写接口

读写参数形状必须对称：

```c
ssh_wire_put_u32(out, cap, &off, value);
ssh_wire_get_u32(in,  in_len, &off, &value);

ssh_wire_put_string(out, cap, &off, s, len);
ssh_wire_get_string(in,  in_len, &off, &s, &len);
```

约定：

- **不使用 reader 结构体**，保持读/写参数对称；
- `u8` / `u32` 是定长类型，不写长度前缀；
- `string` / `mpint` 是变长类型，写 `uint32` 长度前缀；
- `get_string` / `get_mpint` 零拷贝，返回指向输入缓冲的指针；
- `get_cstring` 拷贝到 `char[]`，拒绝内嵌 `NUL`，用于 name-list / 算法名；
- `get_mpint` 去掉前导 `0`，长度 0 表示整数 0；
- 所有 `get_*` 失败时不推进 `off`；
- 边界检查统一使用 `len - off`，避免 `off + n` 溢出；
- 完整消费由调用方检查：`off == in_len`；
- 暂不提供 `u64`，避免 `uint64_t` 在 Linux/Windows 头文件中的差异；需要时先统一项目类型。

### 13.3 KEX 分层与协议细节

KEX 相关文件按职责分层：

| 文件 | 职责 |
| --- | --- |
| `kex.c` | KEXINIT 编解码、KEXINIT 算法协商、KEX_ECDH_INIT/REPLY payload |
| `kex_crypto.c` | exchange hash H、KDF A~F、X25519 keypair / shared secret |
| `kex_session.c` | 客户端握手状态机：KEXINIT→ECDH→验签→NEWKEYS→派生密钥 |
| `algo.c` | 通用 name-list 选择 |

协议约定：

- `KEXINIT` 是 `SSH_MSG_KEXINIT`（消息号 **20**）；
  - `ssh_kexinit_encode/decode` 只处理 **payload**，不含消息类型字节；
  - 消息类型由 `ssh_transport_recv_packet()` 单独返回。
- `curve25519-sha256` 的共享密钥按 **RFC 8731 §3.1** 处理：
  - X25519 输出的 32 字节按**网络字节序（大端）**解释为整数 K；
  - 直接编码为 mpint，**不得反转字节**（反转会导致 H 与 OpenSSH 不一致、验签失败）。
- exchange hash：

```text
H = SHA256(string(V_C) || string(V_S) || string(I_C) || string(I_S)
           || string(K_S) || string(Q_C) || string(Q_S) || mpint(K))
```

  - `I_C` / `I_S` 是包含消息类型字节的完整 KEXINIT payload。
- KEXINIT 缓冲：
  - `SSH_KEXINIT_NAME_MAX = 1024`，`SSH_KEXINIT_LANG_MAX = 256`；
  - `SSH_TRANSPORT_KEX_BLOB_MAX = 4096`；
  - Ubuntu 24.04 OpenSSH 的 kex 列表为 265 字节，旧的 256 上限会失败。
- 主机密钥只接受：
  - `ssh-ed25519`
  - `rsa-sha2-256`
  - `rsa-sha2-512`
  - 显式拒绝 `ssh-rsa`（SHA-1）。
- 首版加密套件：
  - `aes128-ctr` / `aes256-ctr`
  - `hmac-sha2-256`
  - `none` 压缩
- NEWKEYS：
  - 客户端完成 ECDH + 验签后发送 NEWKEYS，再读取服务端 NEWKEYS；
  - 双方 NEWKEYS 完成后创建 AES-CTR/HMAC 对象；
  - 当前未声明 strict-kex，序号不重置。

### 13.4 CLI 约定（`xtools ssh`）

```text
xtools ssh [-p 端口] [-k 私钥] [-P 密码] [user@]host [远程命令...]
```

| 项 | 约定 |
| --- | --- |
| `-p` | 端口，和 OpenSSH 一致 |
| `-k` | 未加密的 OpenSSH Ed25519 私钥，走 publickey 认证 |
| `-P` | 密码认证；这是扩展选项，OpenSSH `ssh` 没有 `-P` |
| `[user@]host` | 位置参数；省略 user 时使用本机用户名 |
| `[command...]` | 位置参数，多个 token 用空格拼接为远程命令 |
| 选项位置 | 只允许在 host 之前；host 之后的 `-l`、`-s` 等属于远程命令 |
| 引号 | PowerShell 下含 `;` 的命令整体加引号，例如 `-c 'echo a; whoami'` |
| 退出码 | 远程非 0 时 CLI 以失败状态退出 |

Command 框架对应开关：

```c
int options_only_before_first_arg;
```

只有 `SSH_Command` 打开（1），其他命令默认 0，解析行为不变。

### 13.5 认证、通道与测试约定

认证：

- 先请求 `ssh-userauth` 服务，再发送 `USERAUTH_REQUEST`；
- `none` 用于探测可接受方法；
- 支持 `password` 和 Ed25519 `publickey`；
- 跳过 `IGNORE` / `DEBUG` / `EXT_INFO` / `USERAUTH_BANNER`，未知消息显式失败；
- publickey 签名数据：

```text
string(session_id) || byte 50 || string(user) || string("ssh-connection")
|| string("publickey") || byte TRUE || string(alg) || string(pub_blob)
```

通道：

- 首版只实现 `session` + `exec`；
- 处理 `GLOBAL_REQUEST`（OpenSSH 的 `hostkeys-00@openssh.com`）时回 `REQUEST_FAILURE`；
- 处理 `WINDOW_ADJUST`、`DATA`、`EXTENDED_DATA`、`EOF`、`CLOSE`、`exit-status`；
- 收到数据后回 `WINDOW_ADJUST`，避免大输出卡住。

测试：

- 单元测试入口统一 `test_ssh_*`，放 `tests/net/`；
- Windows 和 Linux（docker）两平台都要过；
- 提交前 Windows 全量必须 `exit=0`；
- 真实互通测试 `test_ssh_live` 默认跳过，通过环境变量启用：

```text
LIBOBJECT_SSH_HOST
LIBOBJECT_SSH_PORT
LIBOBJECT_SSH_USER
LIBOBJECT_SSH_PASSWORD
LIBOBJECT_SSH_KEY
```

- 提交前回退构建自增的 `CMakeLists.txt` / `src/include/libobject/version.h`。

### 13.6 当前不支持的项（避免误用）

- `known_hosts` 校验：CLI 目前接受任意主机密钥，**不可信网络不要使用**；
- PTY / 交互式 shell：只支持 `exec` 一次性命令；
- `keyboard-interactive` 认证；
- RSA 私钥文件、带 passphrase 的加密私钥；
- rekey、`diffie-hellman-group14-sha256` 兜底；
- 端口转发（`-L/-R/-D`）、`ProxyJump`；
- AEAD 套件（`chacha20-poly1305@openssh.com`、AES-GCM）。

## 14. 参考资料

- RFC 4251（架构）、4252（认证）、4253（传输）、4254（连接）
- RFC 5656（ECDH）、8731（curve25519-sha256）、7748（X25519）、8032（Ed25519）
- RFC 8439（ChaCha20-Poly1305）、RFC 6668/7548（GCM/ETM，后续套件）
- OpenSSH `PROTOCOL`/`PROTOCOL.*`（strict-kex、ext-info、chacha20-poly1305）
- 现有同族文档：[`p2p_design.md`](../p2p/p2p_design.md)、[`p2p_vpn_design.md`](../vpn/p2p_vpn_design.md)
