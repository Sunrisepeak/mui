# meng

An agent-native game engine system in which people and agents develop and play as equals.

人和 Agent 地位对等地开发与游玩的 Agent 原生游戏引擎系统。

![物质洞穴里的炉火：木头上的火、沙与水，每个像素都是受同一套规律支配的格子](modules/kernel/matter/media/hearth.png)

## 标志性特性

| 特性 | 标注 | 证据 |
|---|---|---|
| 默认确定的模拟、重放与分支：世界是一个值，恢复后再跑，逐帧得到同样的比特 | 预览 | [coupling_test](modules/kernel/matter/cts/tests/cts/coupling_test.cpp)、[runtime_test](modules/game/runtime/tests/runtime_test.cpp) |
| 规律而不是脚本：物理管运动，化学管状态；规律只引用性质、不点名材料，同样跑在格点、物体、粒子与空气上 | 预览 | [物质套件](modules/kernel/matter/cts)、[ladder_test](modules/kernel/matter/cts/tests/cts/ladder_test.cpp) |
| Agent 像人一样玩：同样的动作、声明的公平等级、经 openas 授权 | 预览 | [runtime_test](modules/game/runtime/tests/runtime_test.cpp)、[playtest_test](modules/game/playtest/tests/playtest_test.cpp) |
| Agent 像人一样开发：游戏可以无头运行，每个子系统都是 Agent 可观察、可控制的主体 | 预览 | [world.ops.xdef.ts](modules/game/runtime/world.ops.xdef.ts)、[Inspector](apps/meng-inspector/README.md) |
| 一个命令覆盖每个项目的工具包：`meng` | 实验 | [meng.cli](apps/meng/README.md) |

## 开始

```toml
[dependencies]
meng.matter = { git = "https://github.com/meng-engine/meng", rev = "…" }  # 列车记下的提交
```

一个自带火源的物质洞穴——地面、脚下点着的木桩、漂在水池里的木箱；什么会烧、浮、落，都由规律推出：

<!-- code: kernel/matter/cts/tests/cts/ladder_test.cpp#cavern -->
```cpp
// A cavern with a fire of its own: a floor, a post of wood alight at its foot, a crate afloat in a pool.
std::unique_ptr<bodies::MatterWorld> cavern() {
    auto world = *bodies::MatterWorld::make(standard(), {.shape = {96, 56}, .tile = {16, 16}, .seed = 5, .fill = "air"});
    world->place({0, 50, 96, 6}, material("stone"));
    world->place({20, 36, 3, 14}, material("wood"));
    world->set(*standard().channel("temperature"), {20, 48, 3, 2}, 1000 * 256);
    world->place({56, 42, 2, 8}, material("stone")), world->place({88, 42, 2, 8}, material("stone"));
    world->place({58, 44, 30, 6}, material("water"));
    world->place({68, 38, 5, 4}, material("wood"));
    (void)world->carve({68, 38, 5, 4});
    return world;
}
```

## Agent 面

每个子系统都是 Agent 内核的主体，各有目录：`world`（运行中的游戏：状态、步进、Agent 玩家的通道；[world.ops.xdef.ts](modules/game/runtime/world.ops.xdef.ts)）、`matter` 与 `field`（格点；[kernel/cellular](modules/kernel/cellular)）、`body` 与 `rigid3`（[kernel/dynamics](modules/kernel/dynamics)）、`air`（[kernel/field](modules/kernel/field)）、`particles`、`nav`。都回答 `describe`；世界可以分叉，Agent 先在分支上试一个动作再真正去做。命令 `meng`（与 `meng mcp`）可以到达它们全部。

## 包

二十七个包，分成以 omui 为界的两半，外加工具；每包一行并带标注的表在 [docs/packages.md](docs/packages.md)。

| 半边 | 包 |
|---|---|
| [kernel](modules/kernel/README.md)（UI 之下） | 模拟：[matter](modules/kernel/matter)（规律、套件、实验室）、[cellular](modules/kernel/cellular)（及其设备内核）、[dynamics](modules/kernel/dynamics)、[field](modules/kernel/field)、[particles](modules/kernel/particles)；媒体：[audio](modules/kernel/audio)、[video](modules/kernel/video) |
| [game](modules/game/README.md)（UI 之上） | [world](modules/game/world)、[runtime](modules/game/runtime)、[playtest](modules/game/playtest)、[input](modules/game/input)、[nav](modules/game/nav)、[ui](modules/game/ui)（桥，唯一认识 omui 的包） |
| [apps](apps/README.md) | `meng`（总入口）、`meng-inspector` |
| [tools](tools/README.md) | `meng-devtools` |

## 状态

预览：物质、格点、2D 与 3D 刚体、音频与空间、视频、材料实验室、游戏层。实验：作为载体的空气、作为物质的粒子、网络回滚、总入口与试听。带证据的标注：[docs/status.md](docs/status.md)。

### 已知局限

- **更弱的机器**（基础）：D-187 在开发机的 RTX 4080 上测量；集成显卡与移动设备未验证。
- **作为物质的空气与粒子**（基础）：实验；目标与差距见 [docs/status.md](docs/status.md)。
- **网络上的回滚**（专用）：`meng.net` 有回滚，没有传输。

## 在系统里的位置

第 4 层：引擎与工具链的总入口。依赖 [mlibs](https://github.com/meng-engine/mlibs)、[mrender](https://github.com/meng-engine/mrender)、[hanim](https://github.com/Sunrisepeak/hanim)，只有桥 `meng.ui` 依赖 [omui](https://github.com/meng-engine/omui)。内核不需要 UI；游戏可以无头运行。使用它的有 [showcase](https://github.com/meng-engine/showcase)、[site](https://github.com/meng-engine/site)，以及它在运行时找到的工具包（[gongfu](https://github.com/meng-engine/gongfu) 的 studio、[Meng Studio](https://github.com/meng-engine/mstudio)）。

## 许可

Apache-2.0（`LICENSE`）。
