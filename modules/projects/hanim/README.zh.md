# hanim

可组合、Agent 原生的动画引擎：同一套能力支撑 UI 动画、视频和游戏动画。

![三角形经由材质变形为圆，作为时间的纯函数采样](media/triangle-circle-material.webp)

## 标志性特性

| 特性 | 标注 | 证据 |
|---|---|---|
| **处处逐位相同**：任意时刻的求值在 GCC、LLVM、Wasm 上结果一致 | 稳定 | [golden_test](tests/core/golden_test.cpp) |
| **UI、视频、游戏共用一个引擎**：可寻址的程序与可打断的交互通道共用一套仲裁 | 稳定 | [drive_test](tests/engine/drive_test.cpp) |
| **跨表示形变**：属性、轮廓、显示列表、字形，都是时间的函数；匹配的部件绕两端相似变换的不动点沿弧线转动 | 稳定 | [path_morph_test](modules/visual/tests/path_morph_test.cpp)、[turn_test](modules/visual/tests/visual/turn_test.cpp) |
| **Agent 原生**：Agent 不开 GUI 就能规划、播放、寻址并审查任意一帧 | 预览 | [stage_test](apps/hanim/tests/stage_test.cpp) |
| **四十一个配方**，每个都按全程采样验证；自己作画的程序也能按名字取用入场、出场与提示（`Recipe::named("write_in")`：某一时刻的姿态） | 稳定 | [docs/recipes.md](docs/recipes.md)、[cue_test](tests/core/cue_test.cpp) |
| **指针像手一样走**：`Travel` 是加加速度最小的路径，带弧度，时长按 Fitts 定律；中途改去别处时位置与速度都连续，终点可以移动；`trail` 由同一条路径在稍早的时刻求出，不存历史 | 预览 | [travel_test](tests/core/travel_test.cpp) |
| **状态机是输入时间线的函数**：状态播放 hanim 能播放的东西，以嵌套交叉淡化交接；任意时刻再次寻址到相同的位，打断的淡化在值与变化率上都连续；属性可双向绑定到它的输入 | 预览 | [machine_test](tests/machine/machine_test.cpp)、[docs/machine.md](docs/machine.md) |
| **由做过的事得到粗剪**：一次工作的记录成为一条时间线——长的等待压短，每件事停留到看得清、读得完，镜头对着改动处——并能在影片时间与记录时间之间双向换算；同样的记录得到同样的字节 | 预览 | [direct_test](tests/timeline/direct_test.cpp) |
| **页面里的画面与工作室渲染的一致**：一个 npm 包在画布上播放动画文档、Lottie 文件与状态机，每个时刻与原生画面逐像素相同；页面上的 Agent 用同一组操作 | 预览 | [player_test](apps/player/tests/player_test.cpp)、[package_test](apps/player/tests/native/package_test.cpp) |
| **公式逐项变化**：公式的各部分都是对象；两个公式之间只有不同的项在动，并按结构对齐 | 实验 | [formula_test](modules/math/tests/formula_test.cpp) |
| **三维在同一条时间线上**：节点变换、材质与变形权重都是通道；同一时刻无论怎样到达都画出相同的字节，像素能追到放下它的部件 | 实验 | [scene_test](modules/scene/tests/scene_test.cpp) |

## 开始

```toml
[dependencies]
sunrisepeak.hanim = { git = "https://github.com/Sunrisepeak/hanim", rev = "…" }  # import hanim;
```

## 目录

| 目录 | 内容 |
|---|---|
| [src](src) | 核心包 `sunrisepeak.hanim`：`core/` 始终在；`object` 到 `engine` 默认开启；`timeline`、`machine`、`agent` 按 feature 选择（[docs/engine.md](docs/engine.md)） |
| [modules](modules) | [visual](modules/visual)：通向 mrender 的桥；[scene](modules/scene)：通向其三维场景的桥；[document](modules/document)：动画文档；[math](modules/math)：数学图形；[rhi](modules/rhi)：设备内核；[skeleton](modules/skeleton)：骨骼动画 |
| [apps](apps) | [hanim](apps/hanim)：命令行，无头地检查、编辑、渲染动画文档与时间线；[player](apps/player)：页面播放器，一个 npm 包 |
| [tools](tools) | `hanim-devtools`：本仓库的检查 |

## Agent 面

引擎是主体 `animation`（feature `agent`）：观察、播放、寻址、控制任意一次播放；寻址到的位置就是那一刻的姿态。目录 [hanim.ops.xdef.ts](hanim.ops.xdef.ts)，完整说明见 [docs/agent.md](docs/agent.md)。

## 状态

稳定：核心、引擎、时间线、形变、配方。预览：骨骼、GPU 批量求值、命令行、状态机（`machine`，建在预览级的 `mlibs.statechart` 上）（[docs/status.md](docs/status.md)）。

### 已知局限

- **Lottie 的帧时间**（基础）：是 ThorVG 的 0.86 倍，差距来自 mrender 的光栅化，在那里解决。
- **骨骼的后续阶段**（部分）：混合空间、IK、动作匹配目前只预留了接口。

## 在系统中的位置

第 2 层，通用动画的唯一归属，依赖 [mlibs](https://github.com/meng-engine/mlibs) 与 [mrender](https://github.com/meng-engine/mrender)；使用者有 omui、meng、gongfu 与 Meng Studio。Apache-2.0。
