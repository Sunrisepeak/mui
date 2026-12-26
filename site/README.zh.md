# site

The system's site: one page designed live by an agent, and the documents behind it.

系统的网站：一页由 Agent 现场设计的页面，和它背后的文档。

![连接后的页面：标志的圆合上，里面是 Mui 的头像，访客的 Agent 与它的 omui 在旁边](media/state-connected.png)

## 标志性特性

| 特性 | 标注 | 证据 |
|---|---|---|
| 页面由 Agent 用 TypeScript 现场设计；设计历史是页面原地播放的重放，每一步都是当时真实的页面 | 预览 | [design_test](tests/design_test.cpp)、[main.replay.xdef.json](data/design/main.replay.xdef.json) |
| 访客自己的 Agent 连上页面，在自己的浏览器里重新设计它；没有任何东西送到服务器 | 预览 | [page_test](tests/page_test.cpp)、[visitor-agent.json](tests/visitor-agent.json) |
| 标志的圆就是设计的过程：一幅画四个状态，回到静止得到最初的那幅 | 预览 | [page_test](tests/page_test.cpp)、[页面](src/README.md) |
| 交付在冷访问上受预算约束；第一屏在程序运行之前就是一份文档 | 预览 | [delivery.budget.xdef.json](delivery.budget.xdef.json)、[build.mcpp](build.mcpp) |

## 开始

```sh
omui dev                  # design it
mcpp run                  # the page in a window
omui build --web          # the page as a static site
```

## 目录

| 目录 | 内容 |
|---|---|
| [src](src)、[media](media)、[tests](tests) | 页面（`main.ts`）与它设计的起点和声音（`design/`）、各状态的图、无头测试 |
| [assets/brand](assets/brand)、[data/design](data/design)、[tools](tools) | 标志与 Mui；设计的重放与演出；`site-devtools` |
| [docs](docs)、[en](../docs/en)、[zh](../docs/zh) | [网站的文档](docs/README.md)与用户文档 |

## Agent 面

页面提供 omui 的端点：`page.state`、语义树、截图；`omui connect <code>` 之后，是设计器的 `design.*` 动词，作用在那位访客的浏览器里。

## 状态

预览。平台：Web 与桌面窗口。其余见 [docs/status.md](docs/status.md)。

### 已知局限

- **第一帧之前的体积**（基础）：1,095,935 字节，在 1,099,000 字节的预算之内；第一帧 800 毫秒（红灯 148）。
- **浏览器里演出的声音**（基础）：与演出相差至多 40.0 毫秒，一帧是 16.7 毫秒（红灯 181）。
- **对呼吸的圆的检查**（应用）：在 CI 的软件帧上失败，本机 27 次全过（红灯 180）。

## 在系统里的位置

产品层，位于 [mlibs](https://github.com/meng-engine/mlibs)、[magent](https://github.com/meng-engine/magent)、[mrender](https://github.com/meng-engine/mrender)、[hanim](https://github.com/Sunrisepeak/hanim)、[omui](https://github.com/meng-engine/omui)、[oweb](https://github.com/meng-engine/oweb)、[meng](https://github.com/meng-engine/meng) 与 [mstudio](https://github.com/meng-engine/mstudio) 之上；没有谁依赖它。Apache-2.0（`LICENSE`）。
