# omui

A UI framework in which one semantic tree drives pixels, strong motion, accessibility, agents and tests.

![The Markdown wall: a folder's documents as live windows on an infinite canvas](apps/markdown-wall/media/wall.png)

## Signature features

| Feature | Label | Evidence |
|---|---|---|
| **One semantic tree** drives pixels, accessibility, agents and tests, so they cannot disagree | stable | [semantic_test](tests/semantic/semantic_test.cpp) |
| **Agent-native**: transactions, undo, dry runs, region pixels and authorisation are the protocol's | stable | [agent_session_test](modules/agent/tests/agent/agent_session_test.cpp) |
| **Strong motion, no animation code in components**: any change morphs, is interrupted, reduced and sampled at any time | stable | [motion_test](tests/view/motion_test.cpp) |
| **The same pixels everywhere**: a headless frame is byte-identical across platforms and the Web | stable | [headless_test](modules/components/base/tests/headless_test.cpp) |
| **Many renderings**: a window, terminal cells, a page's own HTML, Markdown read back without loss | stable | [ui.markdown](modules/components/markdown/README.md) |

## Start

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

## Layout

| Directory | What it holds |
|---|---|
| [src](src) | The main package `omui.core`: signals and input, the view, the semantic tree |
| [modules](modules) | [Components](modules/components), [scripts](modules/lang), [hosts](modules/host), [the agent endpoint](modules/agent), themes, documents, the [SDK](modules/sdk) |
| [apps](apps), [tools](tools) | The command `omui`, the player, the generator; two works made with the components; this repository's checks |
| [docs](docs) | [The design](docs/design.md), a document a topic, [every package](docs/packages.md) |

## Agent surface

Every application is the subject `ui` at its agent endpoint: snapshots, queries, actions, pixels, causes, transactions, decided by openas ([operations](modules/agent/omui.ops.xdef.ts), [how](docs/agent.md)).

## Status

Stable: the tree, views, components, scripts, desktop and Web hosts, the agent surface. Preview: terminal, Android, the launcher. Experimental: `omui.reflect` ([docs/status.md](docs/status.md)). Layer 3, on [mrender](https://github.com/meng-engine/mrender) and [hanim](https://github.com/Sunrisepeak/hanim); used by [meng](https://github.com/meng-engine/meng), on its own too. Apache-2.0.
