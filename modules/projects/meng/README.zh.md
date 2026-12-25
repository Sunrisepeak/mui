# meng

An agent-native game engine system in which people and agents develop and play as equals.

人和 Agent 地位对等地开发与游玩的 Agent 原生游戏引擎系统。

![物质洞穴里的炉火：木头上的火、沙与水，每个像素都是受同一套规律支配的格子](modules/kernel/matter/media/hearth.png)

## 标志性特性

| 特性 | 标注 | 证据 |
|---|---|---|
| 世界是值：保存、恢复再跑，逐帧得到同样的比特 | 预览 | [coupling_test](modules/kernel/matter/cts/tests/cts/coupling_test.cpp)、[runtime_test](modules/game/runtime/tests/runtime_test.cpp) |
| 规律而不是脚本：规律只引用性质、不点名材料，同样跑在格点、物体、粒子与空气上 | 预览 | [物质套件](modules/kernel/matter/cts)、[ladder_test](modules/kernel/matter/cts/tests/cts/ladder_test.cpp) |
| Agent 像人一样玩：同样的动作、声明的公平等级、经 openas 授权 | 预览 | [runtime_test](modules/game/runtime/tests/runtime_test.cpp)、[playtest_test](modules/game/playtest/tests/playtest_test.cpp) |
| Agent 像人一样开发：游戏可以无头运行，每个子系统都是可观察、可控制的主体 | 预览 | [world.ops.xdef.ts](modules/game/runtime/world.ops.xdef.ts)、[Inspector](apps/meng-inspector/README.md) |
| 一个命令覆盖每个项目的工具包：`meng` | 实验 | [meng.cli](apps/meng/README.md) |

## 开始

```toml
[dependencies]
meng.matter = { git = "https://github.com/meng-engine/meng", rev = "…" }  # 列车记下的提交
```

## 布局

| 目录 | 内容 |
|---|---|
| [modules/kernel](modules/kernel/README.md) | 界面之下：matter、cellular、dynamics、field、particles、audio、video |
| [modules/game](modules/game/README.md) | 界面之上：world、runtime、playtest、input、nav，以及唯一认识 omui 的 `ui` |
| [apps](apps/README.md)、[tools](tools/README.md)、[docs](docs/README.md) | `meng` 与 Inspector；`meng-devtools`；[设计](docs/design.zh.md)（[English](docs/design.md)）与按主题的文档 |

## Agent 面

每个子系统都是带目录的主体：`world`、`matter`、`field`、`body`、`rigid3`、`air`、`particles`、`nav`、`lab`。世界可以分叉，Agent 先在分支上试一步。`meng` 与 `meng mcp` 到达各工具包。

## 状态

除作为载体的空气、作为物质的粒子、网络回滚、总入口与试听为实验外，均为预览（[status](docs/status.md)）。

### 已知局限

- **更弱的机器**（基础）：帧率在桌面独立显卡上测量；集成显卡与移动设备未验证。
- **作为物质的空气与粒子**（基础）：实验；目标与差距见 [docs/status.md](docs/status.md)。
- **网络上的回滚**（专用）：`meng.net` 有回滚，没有传输。

## 在系统里的位置

第 4 层，引擎与工具链的总入口，基于 [mlibs](https://github.com/meng-engine/mlibs)、[mrender](https://github.com/meng-engine/mrender)、[hanim](https://github.com/Sunrisepeak/hanim)，只有 `meng.ui` 依赖 [omui](https://github.com/meng-engine/omui)。Apache-2.0。
