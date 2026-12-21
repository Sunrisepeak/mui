# magent

系统中每个程序都以主体身份接入的 Agent 内核：一份操作目录同时作为命令行、MCP 与协议提供，由 openas 判定。

程序只用数据声明一次自己能做什么。magent 把它同样地提供给人和 Agent，在每个请求执行前判定它，并且无论请求从哪个入口进来，都以同样的方式作答。

## 标志特性

| 特性 | 标注 | 证据 |
|---|---|---|
| **一份目录，三个入口**：命令行、MCP 与协议，不需要为每个程序写工具代码 | 稳定 | [host_test](tests/host_test.cpp) |
| **先判定，再执行**：按操作声明的效果、行为者和会话（openas） | 稳定 | [policy_test](modules/control/tests/policy_test.cpp) |
| **在所有者的安全点上服务**：任何请求都不会从别的线程触及所有者的状态 | 稳定 | [endpoint_test](tests/endpoint_test.cpp) |
| **不需要技能**：`describe` 与 `find` 由目录作答，每个错误都带有出路 | 稳定 | [subject_test](tests/subject_test.cpp) |
| **所有主体用同一个套件**：八个原生性质，界面、世界、动画舞台、渲染帧都适用 | 稳定 | [contract_test](modules/cts/tests/contract_test.cpp) |
| **任何领域在同一个编辑器里**：被设计的主体的结构、带类型的属性、时间与画面以同样的方式读取（`meng.agent.design@1`）；每次写都是它自己目录里的操作 | 预览 | [design_test](modules/cts/tests/design_test.cpp) |

## 开始

```toml
[dependencies]
meng.agent = { git = "https://github.com/meng-engine/magent", rev = "…" }  # import meng.agent;
```

一个主体经协议和命令行被请求，答案相同：[host_test](tests/host_test.cpp)（`readme`）。

## Agent 面

magent 本身就是这一面：程序的主体（`meng::agent::Subject`）经它的端点被发现、描述和操作，内核自己的请求（`subjects`、`describe`、`find`、`log`）对每个主体同样作答；被设计的主体的侧面（`tree`、`props`、`time`、`preview`、`at`、`space`、`diff`、`assets`）也一样，认领可以只占一个节点的一段时间或一块区域（`claim` 的 `span`、`region`）。契约见 [CONTRACT.md](CONTRACT.md)，详细说明见 [docs/kernel.md](docs/kernel.md)。

## 包

| 包 | 标注 | 是什么 |
|---|---|---|
| `meng.agent` | 稳定 | 内核：端点、信封、会话、主体、历史、回放；命令行与 MCP |
| [meng.agent.control](modules/control) | 稳定 | 操作、目录、openas 策略：主体的所有者在没有内核时所需的部分 |
| [meng.agent.cts](modules/cts) | 稳定 | Agent 契约的套件 |
| [magent-devtools](tools/devtools) | 稳定 | 本仓库的检查 |

## 状态

稳定。下一步见 [STATUS.md](STATUS.md)：目录格式与主体契约提交给 openas、示例、基准。

### 已知局限

- **跨主体的因果**（基础）：每个主体各自记录因果；主体之间共享的记录尚未实现。
- **预演与事务**（基础）：目前属于各主体自己（omui 的界面）；内核中的形式等第二个使用者出现后再做。

## 在系统中的位置

第 0 层，与 [mlibs](https://github.com/meng-engine/mlibs) 并列：在每个引擎之下，不认识其中任何一个。使用者有 mrender、hanim、omui、meng、Meng Studio、oweb 与 gongfu。

## 许可

Apache-2.0。
