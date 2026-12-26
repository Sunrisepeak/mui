# omui

A UI framework in which one semantic tree drives pixels, strong motion, accessibility, agents and tests.

用一棵语义树同时驱动像素、强动画、无障碍、Agent 和测试的 UI 框架。

![Markdown 墙：一个文件夹的文档作为活的窗口摆在无限画布上](apps/markdown-wall/media/wall.png)

## 标志性特性

| 特性 | 标注 | 证据 |
|---|---|---|
| **一棵语义树**驱动像素、无障碍、Agent 与测试，它们不会不一致 | 稳定 | [semantic_test](tests/semantic/semantic_test.cpp) |
| **Agent 原生**：事务、撤销、预演、区域像素与授权属于协议本身 | 稳定 | [agent_session_test](modules/agent/tests/agent/agent_session_test.cpp) |
| **强动画，组件不写动画**：任何变化都能变形，可打断、可减弱，任意时刻可采样 | 稳定 | [motion_test](tests/view/motion_test.cpp) |
| **处处相同的像素**：无头画面在各平台与 Web 上逐字节一致 | 稳定 | [headless_test](modules/components/base/tests/headless_test.cpp) |
| **多种渲染**：窗口、终端字符格、页面自己的 HTML，Markdown 可无损读回 | 稳定 | [ui.markdown](modules/components/markdown/README.md) |

## 开始

```toml
[dependencies]
omui.sdk = { git = "https://github.com/meng-engine/omui", rev = "…" }  # `import omui;`
```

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

## 布局

| 目录 | 内容 |
|---|---|
| [src](src) | 主包 `omui.core`：信号与输入、视图、语义树 |
| [modules](modules) | [组件](modules/components)、[脚本](modules/lang)、[宿主](modules/host)、[Agent 端点](modules/agent)、主题、文档数据、[SDK](modules/sdk) |
| [apps](apps)、[tools](tools) | 命令 `omui`、播放器、生成器；用组件做成的两个作品；本仓库的检查 |
| [docs](docs) | [设计](docs/design.zh.md)、分主题的文档、[每个包](docs/packages.md) |

## 状态

稳定：树、视图、组件、脚本、桌面与 Web 宿主、Agent 面。预览：终端、Android、启动器。实验：`omui.reflect`（[docs/status.md](docs/status.md)）。第 3 层，建立在 [mrender](https://github.com/meng-engine/mrender) 与 [hanim](https://github.com/Sunrisepeak/hanim) 之上，由 [meng](https://github.com/meng-engine/meng) 使用，也可单独使用。Agent 面见 [docs/agent.md](docs/agent.md)。Apache-2.0。
