# magent

The agent kernel every program of the system is a subject of: one operation catalog served as a command line, MCP and a protocol, decided by openas.

系统中每个程序都以主体身份接入的 Agent 内核：一份操作目录同时作为命令行、MCP 与协议提供，由 openas 判定。

## 标志性特性
| 特性 | 标注 | 证据 |
|---|---|---|
| **一份目录，三个入口**：命令行、MCP 与协议，不需要为每个程序写工具代码 | 稳定 | [host_test](tests/host_test.cpp) |
| **先判定，再执行**：按操作声明的效果、行为者和会话（openas） | 稳定 | [policy_test](modules/control/tests/policy_test.cpp) |
| **在所有者的安全点上服务**：任何请求都不从别的线程触及所有者的状态 | 稳定 | [endpoint_test](tests/endpoint_test.cpp) |
| **不需要技能**：`describe` 与 `find` 由目录作答，每个错误都带出路 | 稳定 | [subject_test](tests/subject_test.cpp) |
| **所有主体用同一个套件**：界面、世界、舞台、帧守同样的原生性质 | 稳定 | [contract_test](modules/cts/tests/contract_test.cpp) |
| **任何领域读法一致**：被设计主体的结构、属性、时间与画面，在别的进程里也一样 | 预览 | [design_test](modules/cts/tests/design_test.cpp)、[proxy_test](modules/cts/tests/proxy_test.cpp) |

## 开始

```toml
[dependencies]
meng.agent = { git = "https://github.com/meng-engine/magent", rev = "…", features = ["host"] }  # import meng.agent; host: the command line and MCP
```

一个主体经协议和命令行被请求，答案相同：[host_test](tests/host_test.cpp)（`readme`）。

## 布局

| 目录 | 内容 |
|---|---|
| [src](src) | `meng.agent`：端点、会话、主体、共享账本、历史；feature `host`、`session`、`remote`、`documents`、`code` |
| [modules](modules) | [control](modules/control)：操作与权限；[cts](modules/cts)：契约套件 |
| [tools](tools) | `magent-devtools`，本仓库的检查 |
| [docs](docs/README.md) | 设计与各专题；一页契约见 [CONTRACT.md](CONTRACT.md) |

## Agent 面

magent 本身就是这一面：程序的主体经它的端点被发现（`subjects`、`find`）、描述和操作；每项操作先判定、再记录（`log`、`changes`、`acts`），并有 `begin`、`commit` 与 `undo`。

## 状态

稳定。未完成的任务见 [STATUS.md](STATUS.md)，更多局限见 [docs/status.md](docs/status.md)。

### 已知局限

- **跨主体的因果**（基础）：每个主体各自记录因果，没有共享的记录。
- **预演**（基础）：把改动先行运行再比较，由各主体自己做。

## 在系统中的位置

第 0 层，与 [mlibs](https://github.com/meng-engine/mlibs) 并列：在每个引擎之下，不认识任何一个；使用者有 mrender、hanim、omui、meng、Meng Studio、oweb 与 gongfu。Apache-2.0。
