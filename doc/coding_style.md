# 编码规范与设计约定

本文记录 libobject 中通用的编码约定。模块特有的协议/算法细节放各自的设计文档，例如 `doc/net/ssh/ssh_design.md`。

## 1. 文件命名

| 类型 | 规则 | 例子 |
| --- | --- | --- |
| OO 类实现 | **大驼峰文件名** | `Sign.c`、`SkcipherModeCtr.c`、`Client.c`、`SSH_Command.c` |
| 纯 C 模块 / 算法 / 工具 | **小写文件名** | `wire.c`、`rsa_pkcs1.c`、`ed25519.c`、`kex.c`、`sha256.c` |
| 头文件 | 与公开类型或模块同名 | `Sign.h`、`ssh_wire.h`、`ssh_kex.h` |
| 测试 | 放 `tests/`，不要内嵌在 `src/` | `tests/net/test_ssh_wire.c` |

## 2. 函数命名

### 2.1 OO 类 / vfunc

`__` 前缀**只用于对象方法/vfunc 的实现**：

```c
static int __construct(Sign *sign, char *init_str);
static int __deconstruct(Sign *sign);
static int __verify(Sign *sign, ...);
static int __run_command(SSH_Command *command);
```

这些函数会挂到 `class_info` 的 Nfunc/Vfunc 上，`__name` 表示“name 这个对象方法的实现”。

### 2.2 纯 C 文件级 helper

非对象方法使用**主语前缀**：

```text
<module>_<verb>
```

例子：

```c
wire_need(...)                    // wire.c
transport_write_all(...)          // transport.c
channel_send_window_adjust(...)   // channel.c
keyfile_load_file(...)            // keyfile.c
```

规则：

- 不使用裸单下划线 `_xxx`；
- 不使用 `__xxx`（`__` 留给 OO 方法）；
- 同一模块里，static helper 的主语必须和公共 API 一致：
  - 公共：`ssh_channel_open_session`
  - helper：`ssh_channel_send_window_adjust`
  - 而不是 `channel_send_window_adjust`。
- `static` 已经限制链接范围，前缀用于表达归属，不用于制造全局唯一名。

### 2.3 公共 API

```text
<module>_<verb>
```

SSH 模块统一加 `ssh_`：

```text
ssh_wire_get_u32
ssh_kex_negotiate
ssh_transport_send_packet
ssh_channel_exec
ssh_auth_password
```

模块名和函数主语要一致，例如 `algo.c` 用 `ssh_algo_*`，`hostkey.c` 用 `ssh_hostkey_*`。

### 2.4 回调与局部 helper

回调、测试 helper 也按“操作对象”命名，而不是 `__`：

```c
fake_server_send_packet(...)
test_client_write(...)
bytebuf_put(...)
endpoint_read(...)
expect_same(...)
```

## 3. 宏与常量

- 宏/常量全大写，下划线分隔：

```c
SSH_PACKET_MAX
SSH_MSG_KEXINIT
SSH_KEXINIT_NAME_MAX
KEXINIT_LIST_NUM
```

- 模块级宏带模块名：

```c
SSH_KEX_NEGOTIATE_CHOOSE
```

- 新宏不要使用 `__` 前缀。

## 4. 类型与变量

- `typedef` 类型用 `_t` 后缀：

```c
ssh_kexinit_t
sign_key_t
```

- 内部结构体可用 `_s` 标签。
- 结构体字段用小写下划线：`pub_blob`、`remote_window`。
- 避免无意义缩写；`ctx`、`buf`、`len`、`off`、`seq`、`cap` 这类通用缩写可以接受。
- C 标准保留了文件作用域以下划线开头的标识符；本项目**新代码不使用** `_foo`，`__` 仅作为 OO 方法约定。
- **局部变量只能在函数开头定义**：
  - 所有局部变量集中在函数体第一个 `{` 之后、第一条可执行语句之前；
  - 禁止在 `if` / `for` / `while` / `switch` / 普通 `{}` 块中定义变量；
  - 循环变量也要在函数开头定义，在 `for` 初始化处赋值：

```c
int i;
...
for (i = 0; i < n; i++) {
    ...
}
```

  - 这样便于统一初始化、避免作用域遮蔽，也兼容 C89 编译器。

## 5. OO 类框架约定

新代码优先使用 `DEFINE_CLASS` / `DEFINE_COMMAND`（定义在 `libobject/core/class_info.h`），不要再手写 `class_info_entry_t` 数组 + `REGISTER_CLASS` / `REGISTER_APP_CMD`。

普通类：

```c
DEFINE_CLASS(
    EXTENDS(Gpio, Obj),
    Class_NFunc_Entry(construct, __construct),
    Class_NFunc_Entry(deconstruct, __deconstruct),
    Class_VFunc_Entry(open, __open),
    Class_VFunc_Entry(close, __close)
);
```

Command 子类：

```c
DEFINE_COMMAND(
    EXTENDS(SSH_Command, Command),
    Class_NFunc_Entry(construct, __construct),
    Class_NFunc_Entry(deconstruct, __deconstruct),
    Class_VFunc_Entry(set, NULL),
    Class_VFunc_Entry(get, NULL),
    Class_VFunc_Entry(run_command, __run_command)
);
```

约定：

- 第一个参数写 `EXTENDS(子类, 父类)`；
- `DEFINE_CLASS` / `DEFINE_COMMAND` 会自动生成父类条目和结束条目，**不要**再手写 `Class_Obj___Entry` / `Class_End___Entry`；
- `construct` / `deconstruct` 用 `Class_NFunc_Entry`；
- 其它公开方法用 `Class_VFunc_Entry`，实现函数用 `__` 前缀；
- 继承但未覆盖的方法写 `Class_VFunc_Entry(name, NULL)`；
- 旧写法（`Init_Obj___Entry` / `Init_Nfunc_Entry` / `Init_Vfunc_Entry` / `Init_End___Entry` + `REGISTER_CLASS` / `REGISTER_APP_CMD`）仅用于存量代码，修改到该类时逐步迁移。
- **不要随意覆盖 `set` / `get`**：
  - 框架依赖父类 `set` 安装 vfunc；
  - 需要自定义属性时用专用方法，例如 `set_alg`、`set_key`。
- vfunc 实现与普通 helper 要分开命名，避免把 helper 挂错到 `class_info`。

## 6. 错误处理

- 常用 `TRY` / `CATCH` / `EXEC` / `THROW_IF`。
- 函数成功返回 `1`，失败返回负值（除非接口另有约定，例如 `get_*` 返回长度）。
- 底层编解码函数不抛异常，统一返回 `1` / 负值，由调用方 `EXEC`。
- 检查顺序：空指针 → 长度/偏移合法 → 数据是否足够。
- 避免 `off + n > len`，统一用 `len - off < n`，防止整数溢出。
- 严格解析：消费完整个 payload（`off == len`），拒绝尾部冗余。

## 7. 线格式编解码（`ssh_wire` 为例）

- 读写参数形状对称：

```c
put_u32(out, cap, &off, v);
get_u32(in, len, &off, &v);
```

- 定长类型（`u8` / `u32`）不写长度前缀；
- 变长类型（`string` / `mpint`）写 `uint32` 长度前缀；
- 零拷贝读取返回指向输入缓冲的指针，调用方保证生命周期；
- 需要 C 字符串时显式拷贝并检查 NUL；
- 失败时不推进 `off`；
- 不引入额外的 reader 对象，除非所有调用方都统一受益。

## 8. 测试命名

- 测试文件：`tests/<module>/test_<topic>.c`。
- 测试入口：`test_<module>_<case>`，用 `REGISTER_TEST_FUNC` 注册。
- 测试内部 helper 用对象主语：

```text
fake_server_*
test_client_*
bytebuf_*
endpoint_*
expect_*
```

- 不为测试 helper 使用 `__`。
- 新增/修改功能至少跑：
  - Windows 定向测试；
  - Linux（docker）定向测试；
  - 提交前 Windows 全量 `exit=0`。
- 构建会自动修改 `CMakeLists.txt` / `src/include/libobject/version.h`，提交前回退。

## 9. CLI 约定

- 对齐 OpenSSH 习惯，已支持的功能保持相同的选项含义：

```text
xtools ssh [-p port] [-k key] [user@]host [command...]
```

- 位置参数：`[user@]host [command...]`；
- 选项只允许放在第一个位置参数之前；
- host 之后的 `-l`、`-s` 等属于远程命令；
- 非标准扩展要显式文档化，例如 `-P` 密码；
- 不静默降级：不支持的算法/选项直接报错。

## 10. 文档

- 模块设计、协议细节、测试矩阵放 `doc/<module>/`；
- 通用约定放本文；
- 修改接口、文件布局、命名规则时同步更新文档。
