# Meng Studio

Live Design's product: the application is its own designer, people and several agents work on one design, and its course replays as a work.

Live Design 的产品：应用即设计器，人与多个 Agent 在同一份设计上工作，过程可以回放成作品。

还没有自己的图：它的过程由 [meng-engine/site](https://github.com/meng-engine/site) 里由 Agent 现场设计的系统官网展示。

## 标志性特性

| 特性 | 标注 | 证据 |
|---|---|---|
| 应用即设计器：Agent 发 TypeScript 或 `design.*` 操作，编辑在回答之后的下一帧就上屏 | 预览 | [designer_test](designer/tests/designer/designer_test.cpp)、[slot_test](designer/tests/designer/slot_test.cpp) |
| 设计历史就是 git 的：提交、分支、切换、逐行合并、比较、标签、回退——不丢东西 | 预览 | [designer_test](designer/tests/designer/designer_test.cpp) |
| 替身里的预览与变体板：它们的画面与改动，选中之前应用不受影响 | 预览 | [designer_test](designer/tests/designer/designer_test.cpp) |
| 过程回放成作品：历史成为带字幕的影片（`mstudio design film`） | 预览 | [cli](tools/cli/README.md) |
| Agent 现场设计的设置页，对照人的期望核对 | 稳定 | [live_design_test](examples/live-design/tests/live_design_test.cpp) |

## 开始

```toml
[dependencies]
mstudio.player = { git = "https://github.com/meng-engine/mstudio", rev = "…" }  # 列车记下的提交；之后 `omui dev` 会找到它
```

示例里 Agent 起步时的应用——窗口开着时保存，立即显示，计数保留：

<!-- code: examples/live-design/design/start.ts#counter -->
```ts
import { signal, fmt, column, text, button, mount } from "openmui";

const clicks = signal(0);

export const App = () =>
  column({ padding: 24, gap: 12 }, [
    // The page's heading too (role and level): its document's h1 on the Web, a reader's first heading.
    text({ text: "Hello from subscription", style: "title", role: "heading", level: 1 }),
    text({ id: "count", text: fmt("Clicked {} times", clicks), style: "heading" }),
    button({ id: "click", text: "Click me", variant: "primary", onActivated: () => clicks.update((n: number) => n + 1) }),
  ]);

mount("main", App());
```

## Agent 面

设计器的操作是 `design.*`（`mstudio mcp` 下的 MCP `design_*`），在它链接进的应用的 omui Agent 端点上提供；操作名是协议的一部分（[design.ops.xdef.ts](designer/design.ops.xdef.ts)）。命令 `mstudio` 是工具内核之后的主体 `mstudio`（[mstudio.ops.xdef.ts](tools/cli/mstudio.ops.xdef.ts)）：`describe`、`find`，每个命令都是一个操作；`mstudio agent design.sources <app>` 可以到达运行中应用的设计动词。

## 包

| 包 | 标注 | 是什么 |
|---|---|---|
| [mstudio.designer](designer) | 预览 | 设计器：`design.*` 与它的目录、历史、预览与变体、时间线、演出；填上 omui 的设计器槽并通过它的套件 |
| [mstudio.workspace](workspace) | 实验 | 跨领域的 Live Design：界面与动画的文档在一个工作区、一份历史里 |
| [mstudio.cli](tools/cli) | 预览 | 命令 `mstudio`：`design sync`、`design film`、`agent`、`mcp` |
| [mstudio.player](tools/player) | 预览 | 开发播放器：链接了设计器的 omui 播放器（`mstudio-player --manifest DIR --dev`） |
| [mstudio.devhost](tools/devhost) | 稳定 | C++ 应用的开发宿主（`mstudio-devhost --project DIR`） |
| [mstudio.example.live_design](examples/live-design) | 稳定 | Agent 现场设计的订阅设置页（[examples](examples/README.md)） |

下层不依赖它：它的包在清单里提供自己（`dev-player`、`dev-host`、`designer`、`studio` 工具包），`omui dev`、`omui build` 与 `meng` 在运行时找到它们（D-313）。做法：[docs/contributions.md](docs/contributions.md)。

## 状态

预览。设计器在 TypeScript 上通过 omui 的设计器槽套件（编辑在回答后的下一帧上屏、提交、丢弃、拒绝带出路）。`mstudio.devhost` 是稳定的，用到一个预览的部分（设计器的历史动词）。

### 已知局限

- **工作台还没有做**（专用）：D-151 与 D-160 的多 Agent 画布、历史浏览与回放编辑器还不在这里。

## 在系统里的位置

第 5 层，一个产品：依赖 [mlibs](https://github.com/meng-engine/mlibs)（`mlibs.agent` 的历史、源与回放格式）、[hanim](https://github.com/Sunrisepeak/hanim)（演出的导演）与 [omui](https://github.com/meng-engine/omui)（设计器槽、播放器、Agent 端点）；为引擎写的适配将依赖 [meng](https://github.com/meng-engine/meng)。使用它的是 [site](https://github.com/meng-engine/site)，它的页面带着设计器。列车：[mui](https://github.com/Sunrisepeak/mui)。

## 许可

Apache-2.0（`LICENSE`）。
