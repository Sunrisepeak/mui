# Meng Studio

People and agents design one project together, an application, an animation, a film or a world, and the work itself plays back and becomes a film.

Live Design 的产品：应用即设计器，人与多个 Agent 在同一份设计上工作，过程可以回放成作品。

还没有自己的图：它的过程由 [meng-engine/site](https://github.com/meng-engine/site) 里由 Agent 现场设计的系统官网展示。

## 三个理念

1. **代码即一切，一切皆代码。** 界面、动画、影片与声音、插件，连它自己的状态栏，都是工程里的源码：像源码一样阅读、比较、合并、撤回。手上拖动的结果写进同一份代码，没有哪一部分只存在于工具里。
2. **现场设计，一处完成。** 正在运行的就是画布：改动在下一帧出现，状态保留。界面、动画、影片、声音与三维在同一个窗口里设计，人和 Agent 同时在场，做的过程可以回放成影片。
3. **Agent 来做，你来评审。** Agent 直接写代码，各用各的名字。你看着它发生，在画面上标出要改的地方，作决定，随时撤回；小的改动也可以自己动手。

## 标志性特性

| 特性 | 标注 | 证据 |
|---|---|---|
| 应用即设计器：Agent 发 TypeScript 或 `design.*` 操作，编辑在回答之后的下一帧就上屏 | 预览 | [designer_test](modules/designer/tests/designer/designer_test.cpp)、[slot_test](modules/designer/tests/designer/slot_test.cpp) |
| 设计历史就是 git 的：提交、分支、切换、逐行合并、比较、标签、回退——不丢东西 | 预览 | [designer_test](modules/designer/tests/designer/designer_test.cpp) |
| 替身里的预览与变体板：它们的画面与改动，选中之前应用不受影响 | 预览 | [designer_test](modules/designer/tests/designer/designer_test.cpp) |
| 过程回放成作品：历史成为带字幕的影片（`mstudio design film`） | 预览 | [cli](apps/mstudio/README.md) |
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

设计器的操作是 `design.*`（`mstudio mcp` 下的 MCP `design_*`），在它链接进的应用的 omui Agent 端点上提供；操作名是协议的一部分（[design.ops.xdef.ts](modules/designer/design.ops.xdef.ts)）。命令 `mstudio` 是工具内核之后的主体 `mstudio`（[mstudio.ops.xdef.ts](apps/mstudio/mstudio.ops.xdef.ts)）：`describe`、`find`，每个命令都是一个操作；`mstudio agent design.sources <app>` 可以到达运行中应用的设计动词。

## 包

| 包 | 标注 | 是什么 |
|---|---|---|
| `mstudio`（本目录的 `src/`） | 预览 | 核心，不依赖 omui：插件的清单（`plugin@1`）、工作台的布局（`workbench@1`）与插件的用例（`cases@1`），用 `mstudio/define` 声明；新插件的模板；插件宿主、工作台与它的目录（[设计](docs/design.md)） |
| [mstudio.plugin.cts](modules/plugin/cts) | 预览 | 插件套件：清单、经判定的操作、无头的命令、撤销逐字节还原、视图的显式 ID、预算、重载后的状态、作者的档位、插件的用例、领域的设计；`mstudio plugin check` 运行它 |
| [mstudio.editors](modules/editors) | 预览 | 设计服务之上的通用编辑器（大纲、预览）与工作台的窗口；`mstudio open` 在一个项目上打开它（[设计](docs/design.md#the-editors-and-the-window-mstudioeditors)） |
| [mstudio.assets](modules/assets) | 预览 | 项目的资产：`asset@1` 描述、历史旁的内容寻址存储、可重放到相同字节的图片与字体导入、资产浏览器 |
| [mstudio.designer](modules/designer) | 预览 | 设计器：`design.*` 与它的目录、历史、预览与变体、时间线、演出；填上 omui 的设计器槽并通过它的套件 |
| [mstudio.workspace](modules/workspace) | 实验 | 跨领域的 Live Design：界面与动画的文档在一个工作区、一份历史里 |
| [mstudio.cli](apps/mstudio) | 预览 | 命令 `mstudio`：`open`、`plugin new`、`plugin check`、`plugin dev`、`design sync`、`design film`、`agent`、`mcp` |
| [mstudio.player](apps/mstudio-player) | 预览 | 开发播放器：链接了设计器的 omui 播放器（`mstudio-player --manifest DIR --dev`） |
| [mstudio.devhost](apps/mstudio-devhost) | 稳定 | C++ 应用的开发宿主（`mstudio-devhost --project DIR`） |
| [mstudio.example.live_design](examples/live-design) | 稳定 | Agent 现场设计的订阅设置页（[examples](examples/README.md)） |

目录（D-327）：核心在 [src](src)，包在 [modules](modules)，人输入的程序在 [apps](apps)，本仓库的工具在 [tools](tools)（`mstudio-devtools`：评估与通用命令）。

下层不依赖它：它的包在清单里提供自己（`dev-player`、`dev-host`、`designer`、`studio` 工具包），`omui dev`、`omui build` 与 `meng` 在运行时找到它们（D-313）。做法：[docs/contributions.md](docs/contributions.md)。

## 状态

预览。设计器在 TypeScript 上通过 omui 的设计器槽套件（编辑在回答后的下一帧上屏、提交、丢弃、拒绝带出路）。`mstudio.devhost` 是稳定的，用到一个预览的部分（设计器的历史动词）。

### 已知局限

- **工作台只有一个窗口**（专用）：画布首页、区域与停靠、原地切换编辑器类型；多窗口与分离窗口还没有。
- **还没有的**（专用）：曲线、关键帧与三维视口编辑器；历史浏览与回放编辑；动画、状态机、公式、三维与骨骼设计器；远程协作；外部服务档；Web 版；打包与分发。

## 在系统里的位置

第 4 层，与 oweb 并列：既是产品，也是 omui 上每个应用的设计器。依赖 [mlibs](https://github.com/meng-engine/mlibs)（`meng.agent` 的历史、源与回放格式）、[hanim](https://github.com/Sunrisepeak/hanim)（演出的导演）与 [omui](https://github.com/meng-engine/omui)（设计器槽、播放器、Agent 端点）；为引擎写的适配将依赖 [meng](https://github.com/meng-engine/meng)。使用它的是 [site](https://github.com/meng-engine/site)，它的页面带着设计器。

## 许可

Apache-2.0（`LICENSE`）。
