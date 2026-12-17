# site

The system's site: one page designed live by an agent, and the documents behind it.

系统的网站：一页由 Agent 现场设计的页面，和它背后的文档。

![连接后的页面：标志的圆合上，里面是 Mui 的头像，访客的 Agent 与它的 omui 在旁边](media/state-connected.png)

## 标志性特性

| 特性 | 标注 | 证据 |
|---|---|---|
| 页面由 Agent 用 TypeScript 现场设计，设计历史是一份页面原地播放的重放，每一步都是当时真实的页面 | 预览 | [design_test](tests/design_test.cpp)、[main.replay.xdef.json](design/main.replay.xdef.json) |
| 访客自己的 Agent 连上页面，在自己的浏览器里重新设计它；没有任何东西送到服务器，重新加载就回到发布时的样子 | 预览 | [page_test](tests/page_test.cpp)、[visitor-agent.json](tests/visitor-agent.json) |
| 标志的圆就是设计的过程：一幅画四个状态（静止、Live Design、等待、已连接），每个状态是不同的画，回到静止得到最初的那幅 | 预览 | [page_test](tests/page_test.cpp)、[页面](app/README.md) |
| 交付在冷访问上受预算约束；页面的第一屏在程序运行之前就是一份文档 | 预览 | [delivery.budget.xdef.json](delivery.budget.xdef.json)、[build.mcpp](build.mcpp) |
| 文档是同一棵树（oweb 的）里的页面，有英文与中文，标题一一对应（lint `docs-code`） | 预览 | [docs/en](../docs/en)、[docs/zh](../docs/zh) |

## 开始

页面是由播放器运行的 TypeScript，与任何 omui 应用一样：

```sh
omui dev                  # design it (Meng Studio's development player)
mcpp run                  # the page in a window
omui build --web          # the page on the Web, as a static site
```

页面的源码是 [app/main.ts](app/main.ts)；Agent 经由协议驱动它：

```sh
omui-player --manifest site --serve --size 1280x800 --agent-name site
omui agent invoke site page.state '{"state":"waiting"}'
omui agent capture site --out waiting.png
```

## Agent 面

页面提供 omui 的 Agent 端点：`page.state`（它的四个状态）、语义树、任意区域的截图；访客的 Agent 连上（`omui connect <code>`）之后，还有设计器的 `design.*` 动词（`omui page design.sources`、`design.edit`），作用在那位访客的浏览器里。每个状态说了什么，从树里读出；设计器随页面一起发布（[omui.config.ts](omui.config.ts) 里的 `designer.release`），只在连接配对时才启动。

## 包

一个包，就是根：`site`（页面、它的测试、品牌与设计历史）。文档是 `docs/`；[tools](tools) 里是 `site-devtools`。

| 目录 | 是什么 |
|---|---|
| [app](app) | 页面的 TypeScript 与它的说明 |
| [brand](brand) | 标志的图形与 Mui 的精灵 |
| [design](design) | 设计的起点、作为重放的历史、演出的方向、时间线与声音 |
| [media](media) | 四个状态的图，由 `omui-devtools media site` 写入 |
| [tests](tests) | 页面、它的设计与它的演出，无头运行 |
| [docs](../docs) | 文档：指南、参考、收口与平台页面，`en` 与 `zh` |
| [tools](tools) | `site-devtools`：各仓库共用的命令，用于本仓库 |

## 状态

预览。平台：Web（由 Pages 发布）与桌面窗口。页面的细节、它的状态与它的决定：[app/README.md](app/README.md)。

### 已知局限

- **第一帧之前的体积**（基础）：1,190,677 字节，预算是 1.2 MB，D-247 的目标是 1.1 MB；第一帧 793 毫秒（红灯 148）。
- **浏览器里演出的声音**（基础）：与演出相差至多 40.0 毫秒，一帧是 16.7 毫秒（红灯 181）。
- **Pages 对呼吸的圆的检查**（应用）：在 CI 的软件帧上失败，本机 27 次全过（红灯 180）。

## 在系统里的位置

第 5 层，产品：依赖 [mlibs](https://github.com/meng-engine/mlibs)、[mrender](https://github.com/meng-engine/mrender)、[hanim](https://github.com/Sunrisepeak/hanim)、[omui](https://github.com/meng-engine/omui)、[oweb](https://github.com/meng-engine/oweb)（文档）、[meng](https://github.com/meng-engine/meng) 与 [mstudio](https://github.com/meng-engine/mstudio)（页面带着的设计器）；没有谁依赖它。它只画二维，不链接任何三维的东西。列车：[mui](https://github.com/Sunrisepeak/mui)。

## 许可

Apache-2.0（`LICENSE`）。
