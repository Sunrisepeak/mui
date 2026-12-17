# omui

A UI framework in which one semantic tree drives pixels, strong motion, accessibility, agents and tests.

用一棵语义树同时驱动像素、强动画、无障碍、Agent 和测试的 UI 框架。

![Markdown 墙：一个文件夹的文档作为活的窗口摆在无限画布上](../../../showcase/markdown-wall/media/wall.png)

## 标志性特性

| 特性 | 标注 | 证据 |
|---|---|---|
| 一棵语义树驱动像素、无障碍、Agent 与测试，它们不会不一致 | 稳定 | [semantic_test](semantic/tests/semantic_test.cpp)、[sdl3_test](host/sdl3/tests/sdl3/sdl3_test.cpp) |
| Agent 原生：事务、撤销、预演、区域像素与授权（openas）内建在协议里，开发与发布分级 | 稳定 | [agent_session_test](agent/tests/agent/agent_session_test.cpp) |
| 强动画而组件不写动画：任何状态变化都能变形（按节点、语义或字形匹配），可打断、可减弱，任意时刻可采样 | 稳定 | [motion_test](view/tests/view/motion_test.cpp)、[component_motion_sweep_test](host/headless/tests/component_motion_sweep_test.cpp) |
| 无头像素在各平台与 Web 上逐字节一致 | 稳定 | [headless_test](host/headless/tests/headless_test.cpp)、[Web 的 drawing_test](host/web/tests/drawing_test.cpp) |
| 一棵树多种渲染：窗口、终端字符格、页面自己的 HTML，Markdown 可无损读回 | 稳定 | [终端宿主](host/terminal/README.md)、[ui.markdown](components/markdown/README.md) |

## 开始

```toml
[dependencies]
omui.sdk = { git = "https://github.com/meng-engine/omui", rev = "…" }  # 列车记下的提交；`import omui;`
```

示例 01：一句问候、一个名字输入框和一个会计数的按钮，立即模式写成（`omui::run(app, argc, argv)` 在窗口里打开它，`--serve` 时无头）：

<!-- code: ../../../examples/01-hello-im/src/hello.cppm#readme -->
```cpp
ui.column({.padding = 24, .gap = 12}, [&] {
    ui.text("Hello, openmui", {.style = "title"});
    ui.text_box("Name", s.name, {.id = "name", .placeholder = "Your name"});
    ui.text(s.name.empty() ? std::string("Type your name above.") : std::format("Nice to meet you, {}!", s.name));
    if (ui.button(s.clicks == 0 ? std::string("Click me") : s.clicks == 1 ? std::string("Clicked once") : std::format("Clicked {} times", s.clicks), {.id = "click"}))
        ++s.clicks;
});
```

## Agent 面

每个应用在它的 Agent 端点（[omui.agent](agent)）上是主体 `ui`：树的快照与增量、查询、动作、等待与检查、区域像素与 SVG、查原因的 `ui.timeline` 与 `ui.explain`、事务与预演，由 openas 判定。目录：[omui.ops.xdef.ts](agent/omui.ops.xdef.ts)、[tasks](agent/tasks.ops.xdef.ts)、[generate](agent/generate.ops.xdef.ts)；命令 `omui` 与 `omui mcp` 提供它们；先回答 `describe`。Skill：[agent/skill.omui.md](agent/skill.omui.md)。

## 包

三十六个库与工具包，按组列出（另有两个体积样例、一个插件样例、十一个示例、两个组件作品）；每包一行并带标注的表在 [docs/packages.md](docs/packages.md)。

| 组 | 包 |
|---|---|
| 树与视图 | [core](core)、[semantic](semantic)、[view](view)、[viewdoc](viewdoc)、[expr](expr)、[theme](theme) |
| 组件 | [components](components)：`omui.ui.base`、`ui.canvas`、`ui.markdown`、`ui.timeline` |
| 脚本 | [lang](lang)：`omui.lang`、`lang.js`、`lang.ts`（经 C ABI 的 TypeScript）；[native](native) 模块；[abi](abi)（`openmui.h`） |
| 宿主 | [host](host)：无头、SDL3（及其 GPU 路径）、Web、终端、Android |
| Agent 与无障碍 | [agent](agent)、[accessibility](accessibility)（经 AccessKit 接 AT-SPI、UIA、NSAccessibility） |
| 运行应用 | [sdk](sdk)（`import omui;`）、[player](player) 与它的设计器槽的套件、[entry](entry)（播放器与启动器程序） |
| 工具 | [tools](tools)：`omui`、`omui-gen`、`omui-mcp`、构建插件、`omui-devtools` |
| 一致性与 C++26 | [cts](cts)（规范的 S 级）、[reflect](reflect) |

## 状态

稳定：树、视图、组件、脚本、桌面与 Web 宿主、无头、Agent 面、SDK。预览：终端与 Android 宿主、启动器、运行时生成、两个组件作品。实验：`omui.reflect`。标注与平台：[docs/status.md](docs/status.md)；错误：[docs/errors.md](docs/errors.md)。

### 已知局限

- **Linux 之外的读屏**（基础）：在 Linux 上对 AT-SPI 运行；UI Automation、NSAccessibility 与 Web 的按契约实现，未在实机验证。
- **实机上的输入法**（基础）：组字与候选在每一行上用合成事件测试；真实输入法只在 Linux 上验证。
- **光标闪烁是硬切换**（部件）：画上或不画，不随运行时的时钟淡入淡出。
- **树的箭头是变形而不是转动**（基础）：匹配变形沿直线插值；转动需要 hanim 的弧线路径。
- **GPU 设备丢失**（基础）：桌面宿主带一条消息结束应用（退出码 3）；不重建设备。
- **GPU 的第一帧**（基础）：窗口先用 CPU 画最初的几帧，静止时换到设备（Linux X11）；macOS 与 Wayland 照旧，Windows 未验证。

### 收口例外

- **6**：`omui.host.android` 由 CI 的 Android 作业测试（示例 01 打成 APK 在模拟器上运行），没有自己的测试：宿主测试需要模拟器。

## 在系统里的位置

第 3 层；[meng](https://github.com/meng-engine/meng) 的 UI 框架，也可单独使用。依赖 [mlibs](https://github.com/meng-engine/mlibs)、[mpal](https://github.com/meng-engine/mpal)、[mrender](https://github.com/meng-engine/mrender)、[hanim](https://github.com/Sunrisepeak/hanim) 与 [openmui 规范](https://github.com/openlifa/openmui)；不依赖任何游戏层。使用它的有 [oweb](https://github.com/meng-engine/oweb)、meng 的桥 `meng.ui`、[Meng Studio](https://github.com/meng-engine/mstudio)、[showcase](https://github.com/meng-engine/showcase) 与 [site](https://github.com/meng-engine/site)。列车：[mui](https://github.com/Sunrisepeak/mui)。

## 许可

Apache-2.0（`LICENSE`）；规范文本为 CC BY-SA 4.0。
