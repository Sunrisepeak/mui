# showcase

Works built on the whole system, each a real tool with a signature shot that replays exactly, and the system's benchmarks.

建在整个系统上的作品：每一件都是真实可用的工具，带一个能精确重放的招牌镜头；以及系统的基准。

![夜里的 Quay 港口：集装箱、灯、雨与防波堤尽头的信标，由 CPU 参考画出](quay/media/harbour.png)

## 标志性特性

| 特性 | 标注 | 证据 |
|---|---|---|
| Agent 像人一样玩的游戏：`world.state` 说出它的操控与任务，`world.observe`、`world.act`、`world.step` 在“常人档”上玩它，Agent 契约的套件在它上面通过 | 预览 | [swarm_test](swarm/headless/tests/swarm_test.cpp)、[playtest_test](quay/tests/playtest_test.cpp) |
| 整个游戏是一个值：复制即分叉，回退再重放逐位相同，同样的输入得到同样的校验和 | 预览 | [sim_test（kiln）](kiln/tests/kiln/sim_test.cpp)、[sim_test（quay）](quay/tests/sim_test.cpp) |
| 能精确重放的招牌镜头：Quay 在本机设备上的画面对照 CPU 参考（点亮的信标与参考的像素相差在 0.4% 以内） | 预览 | [device_test](quay/play/tests/device_test.cpp) |
| 作为数据的影片：任何一帧单独画出都是同样的字节，每个镜头都是活的场景，影片对照自己的验收 | 预览 | [promo_test](promo-video/tests/promo_test.cpp) |
| 带预算的系统基准，以及并排测量的各领域最好者 | 稳定 | [budgets_test](../tests/bench/tests/budgets_test.cpp)、[competitors](../tests/bench/competitors) |

## 开始

作品是用来运行的，不是用来依赖的。运行格斗游戏、Quay 的测试，以及由 Agent 经由行来玩 Swarm：

```sh
mcpp run -p showcase.fighting
mcpp test -p showcase.quay
echo '{"op":"world.state"}' | swarm-play run --session game.jsonl
```

## Agent 面

每个游戏都是 Agent 内核（`meng.agent`）的一个主体：`world.state`（它的操控，每个都带按住它的 `world.act`，以及开始的任务）、`world.observe`、`world.act`、`world.step`。经由行：`swarm-play run --session FILE`、`kiln-play run --session FILE`、`quay-play`；会话文件就是游戏，把其中的请求再播一遍得到同样的位。打砖块的目录是 [breakout.ops.xdef.ts](widget-breakout/breakout.ops.xdef.ts)。

## 作品

每件作品的 README 有它的招牌镜头，另有 `dev-story.md`：它如何用框架做成（含素材），以及一次自我审视。每个包一行的成员表：[docs/packages.md](docs/packages.md)。

| 作品 | 标注 | 是什么 |
|---|---|---|
| [quay](quay) | 预览 | 夜里港口的守望人要在涨潮前点亮信标，躲过只靠听与看找人的守卫（3D） |
| [kiln](kiln) | 预览 | 像素猫 Mui，一根能喷火、水与炸弹的魔杖，在一切皆物质的洞窟里（2D） |
| [widget-breakout](widget-breakout) | 预览 | 《组件打砖块：闹鬼的设置》：设置面板闹鬼了，每个控件都能用 |
| [promo-video](promo-video) | 预览 | openmui 的影片：六十秒与十五秒的剪辑，每个镜头都是活的场景 |
| [fighting](fighting) | 实验 | 格斗游戏，gongfu 的对局，键盘或 Agent 操作，带训练模式 |
| [glade](glade) | 实验 | 一个由物质构成的小山谷，几个动词拨弄它，它按规律回答 |
| [swarm](swarm) | 实验 | 一个俯视角的小射击：成波追来的敌人，三条命 |
| [markdown-wall](../modules/projects/omui/apps/markdown-wall)、[style-gallery](../modules/projects/omui/apps/style-gallery) | | omui 的组件作品（在它仓库的 `gallery/`，不在这里导出） |
| [tools](tools) | 稳定 | `showcase-devtools`：各仓库共用的命令，用于本仓库 |

基准是 `showcase.bench`（帧开销、单件、预算）与它的竞品，在这里是 `tests/bench`，导出的仓库里是 `bench/`。

## 状态

预览；格斗、Glade 与 Swarm 为实验，基准为稳定。实验的作品在 Linux x64 上构建并测试，各有一项无头检查；它们的 README 说明缺什么。平台：[docs/status.md](docs/status.md)。

### 已知局限

- **Kiln 的窗口在 120 Hz 的显示器上**（应用）：受 CPU 限制，每秒 41 帧；一帧 21.9 毫秒，其中 18.9 毫秒用于画那张列表（红灯 177）。
- **Quay 与 Kiln 的窗口**（应用）：在 120 Hz 的显示器上每秒呈现 60 幅，即步进的速率（红灯 178）。
- **Web 上的 Quay**（应用）：RTX 4080 上真实浏览器里一帧的 p99 为 83.2 毫秒，线是 16.7（红灯 179）。

## 在系统里的位置

第 5 层，产品：依赖 [mlibs](https://github.com/meng-engine/mlibs)、[mpal](https://github.com/meng-engine/mpal)、[mrender](https://github.com/meng-engine/mrender)、[hanim](https://github.com/Sunrisepeak/hanim)、[omui](https://github.com/meng-engine/omui)、[gongfu](https://github.com/meng-engine/gongfu)、[oweb](https://github.com/meng-engine/oweb) 与 [meng](https://github.com/meng-engine/meng)；没有谁依赖它。作品只消费公开的能力，缺口回到它的归属者。

## 许可

Apache-2.0（`LICENSE`）。
