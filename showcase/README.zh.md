# showcase

Works built on the whole system, each a real tool with a signature shot that replays exactly, and the system's benchmarks.

建在整个系统上的作品：每一件都是真实可用的工具，带一个能精确重放的招牌镜头；以及系统的基准。

![夜里的 Quay 港口：集装箱、灯、雨与防波堤尽头的信标，由 CPU 参考画出](quay/media/harbour.png)

## 标志性特性

| 特性 | 标注 | 证据 |
|---|---|---|
| Agent 像人一样玩的游戏，Agent 契约的套件在它上面通过 | 预览 | [swarm_test](swarm/headless/tests/swarm_test.cpp)、[playtest_test](quay/tests/playtest_test.cpp) |
| 整个游戏是一个值：复制即分叉，回退再重放逐位相同 | 预览 | [sim_test（kiln）](kiln/tests/kiln/sim_test.cpp)、[sim_test（quay）](quay/tests/sim_test.cpp) |
| 能重放的招牌镜头：Quay 在设备上的画面对照 CPU 参考，点亮的信标与参考像素相差 0.4% 以内 | 预览 | [device_test](quay/play/tests/device_test.cpp) |
| 作为数据的影片，单独画出的任何一帧字节相同，并对照自己的验收 | 预览 | [promo_test](promo-video/tests/promo_test.cpp) |
| 带预算的基准，并排测量各领域最好者 | 稳定 | [budgets_test](../tests/bench/tests/budgets_test.cpp)、[competitors](../tests/bench/competitors) |

## 开始

```sh
mcpp run -p showcase.fighting
echo '{"op":"world.state"}' | swarm-play run --session game.jsonl
```

## 目录

| 目录 | 内容 |
|---|---|
| [quay](quay)、[kiln](kiln)、[widget-breakout](widget-breakout)、[promo-video](promo-video)、[fighting](fighting)、[glade](glade)、[swarm](swarm) | 作品：3D 夜港、物质构成的 2D 世界、打砖块、openmui 的影片，以及三个实验游戏 |
| [tools](tools)、[benchmarks](../tests/bench) | `showcase-devtools`；`showcase.bench` 与它的竞品 |
| [docs](docs) | [设计](docs/design.zh.md)、[包](docs/packages.md)、[状态](docs/status.md)，以及作品与基准的文档 |

## Agent 面

每个游戏都是 Agent 内核的一个主体：`world.state`（操控与起步任务）、`world.observe`、`world.act`、`world.step`。经由行的有 `swarm-play` 与 `kiln-play`；会话文件就是游戏，重放得到同样的位。

## 状态

预览；格斗、Glade 与 Swarm 为实验，基准为稳定。平台见 [docs/status.md](docs/status.md)。

### 已知局限

- **Kiln 的窗口在 120 Hz 的显示器上**（应用）：受 CPU 限制，每秒 41 帧（红灯 177）。
- **Quay 与 Kiln 的窗口**（应用）：在 120 Hz 的显示器上每秒呈现 60 幅（红灯 178）。
- **Web 上的 Quay**（应用）：RTX 4080 的真实浏览器里一帧 p99 为 83.2 毫秒，线是 16.7（红灯 179）。

## 在系统里的位置

产品层，位于 [mlibs](https://github.com/meng-engine/mlibs)、[mpal](https://github.com/meng-engine/mpal)、[magent](https://github.com/meng-engine/magent)、[mrender](https://github.com/meng-engine/mrender)、[hanim](https://github.com/Sunrisepeak/hanim)、[omui](https://github.com/meng-engine/omui)、[gongfu](https://github.com/meng-engine/gongfu)、[oweb](https://github.com/meng-engine/oweb) 与 [meng](https://github.com/meng-engine/meng) 之上；没有谁依赖它。作品只用公开能力。Apache-2.0（`LICENSE`）。
