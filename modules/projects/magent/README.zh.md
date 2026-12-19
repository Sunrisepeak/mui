# magent

系统中每个程序都以主体身份接入的 Agent 内核：一份操作目录同时作为命令行、MCP 与协议提供，由 openas 判定。

没有图：一个内核和它的套件，不绘制任何东西。

## 标志特性

| 特性 | 标注 | 证据 |
|---|---|---|
| 一个操作，三个入口：同一个请求经协议、命令行或 MCP 客户端发出，都以同样的方式被判定、执行、记录和应答；不需要为每个程序编写工具代码 | 稳定 | [host_test](tests/host_test.cpp) |
| 任何请求都不会从别的线程触及所有者的状态：连接在后台读取，在所有者的安全点（`pump`）上服务 | 稳定 | [endpoint_test](tests/endpoint_test.cpp)、[session_test](tests/session_test.cpp) |
| Agent 不需要技能就能开始：`subjects`、`describe`、`find` 由目录自身的数据回答，每个错误都带有出路 | 稳定 | [subject_test](tests/subject_test.cpp) |
| 未经判定的请求不会到达主体：每个操作在执行前按其声明的效果、行为者和会话（openas）判定 | 稳定 | [policy_test](modules/control/tests/policy_test.cpp)、[context_test](modules/control/tests/context_test.cpp) |
| 八个原生性质是任何主体都运行的用例：界面、世界、动画舞台和渲染器的帧用同一个套件 | 稳定 | [contract_test](modules/cts/tests/contract_test.cpp)、[cts_test](modules/cts/tests/cts_test.cpp) |

## 开始

```toml
[dependencies]
meng.agent = { git = "https://github.com/meng-engine/magent", rev = "…" }  # 列车所记录的提交；`import meng.agent;`
```

一个主体（`Counter`：目录中有 `counter.read` 与 `counter.add` 的计数）经协议和命令行被请求，见 [host_test](tests/host_test.cpp) 中标记为 `readme` 的区域。

## Agent 面

magent 本身就是这一面：程序的主体（`meng::agent::Subject`）经它的端点被发现、描述和操作；有目录的程序由它得到命令行与 MCP 工具（`:host`）。内核自己的请求（`subjects`、`describe`、`find`、`log`）对每个主体同样作答；magent 没有自己的主体。契约见 [CONTRACT.md](CONTRACT.md)；详细说明见 [docs/kernel.md](docs/kernel.md)。

## 包

| 包 | 标注 | 是什么 |
|---|---|---|
| `meng.agent`（`import meng.agent;`） | 稳定 | 内核：端点、信封、会话、主体、历史、回放、事实、认领，以及工具入口（命令行、MCP）；feature `session` 提供会话自身的数据 |
| [meng.agent.control](modules/control) | 稳定 | 操作与目录条目、调用、openas 策略与授权：主体的所有者在没有内核时所需的部分（omui 的核心只带它） |
| [meng.agent.cts](modules/cts) | 稳定 | Agent 契约的套件：八个原生性质，由每个主体自己的测试运行 |
| [devtools](tools/devtools) | 稳定 | `magent-devtools`：本仓库的检查 |

包名采用系统的命名空间（`meng`），仓库名是 magent。操作目录是数据（`<产品>.ops.xdef.ts`，种类 `ops`），由 mlibs 的 `ops-gen`（`mlibs.ops`）生成主体的表；它所用的模型是 [openas](https://github.com/openlifa/openas) 的。

## 状态

稳定：内核、control 与套件。下一步见 [STATUS.md](STATUS.md)：目录格式与主体契约提交给 openas、自己的示例、基准。

### 已知局限

- **跨主体的因果**（基础）：每个主体各自记录因果（界面的日志、物质场的记录）；主体之间共享的记录尚未实现。
- **预演与事务**（基础）：目前属于各主体自己（omui 的界面）；内核中的共享形式等第二个使用者出现后再做。

## 在系统中的位置

第 0 层，与 mlibs 并列：每个引擎之下的 Agent 内核（D-173）。依赖 [mlibs](https://github.com/meng-engine/mlibs)（utils、json）与 openas；不依赖渲染、动画、UI 或游戏。使用者有 [mrender](https://github.com/meng-engine/mrender)（帧）、[hanim](https://github.com/Sunrisepeak/hanim)（动画舞台）、[omui](https://github.com/meng-engine/omui)、[meng](https://github.com/meng-engine/meng)、[Meng Studio](https://github.com/meng-engine/mstudio)、[oweb](https://github.com/meng-engine/oweb)、[gongfu](https://github.com/meng-engine/gongfu) 与各作品。

## 许可

Apache-2.0（`LICENSE`）。
