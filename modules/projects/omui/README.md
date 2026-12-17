# omui

A UI framework in which one semantic tree drives pixels, strong motion, accessibility, agents and tests.

![The Markdown wall: a folder's documents as live windows on an infinite canvas](../../../showcase/markdown-wall/media/wall.png)

## Signature features

| Feature | Label | Evidence |
|---|---|---|
| One semantic tree drives pixels, accessibility, agents and tests, so they cannot disagree | stable | [semantic_test](semantic/tests/semantic_test.cpp), [sdl3_test](host/sdl3/tests/sdl3/sdl3_test.cpp) |
| Agent-native: transactions, undo, dry runs, region pixels and authorisation (openas) built into the protocol, with tiers for development and release | stable | [agent_session_test](agent/tests/agent/agent_session_test.cpp) |
| Strong motion with no animation code in components: any state change morphs (by node, meaning or glyph), interruptible and reducible, sampled at any time | stable | [motion_test](view/tests/view/motion_test.cpp), [component_motion_sweep_test](host/headless/tests/component_motion_sweep_test.cpp) |
| Headless pixels byte-identical across platforms and the Web | stable | [headless_test](host/headless/tests/headless_test.cpp), [the Web's drawing_test](host/web/tests/drawing_test.cpp) |
| One tree, many renderings: window, terminal cells, a page's own HTML and Markdown read back without loss | stable | [terminal host](host/terminal/README.md), [ui.markdown](components/markdown/README.md) |

## Start

```toml
[dependencies]
omui.sdk = { git = "https://github.com/meng-engine/omui", rev = "…" }  # the commit the train names; `import omui;`
```

Example 01: a greeting, a name field and a button that counts, in immediate mode (`omui::run(app, argc, argv)` opens it in a window, headless with `--serve`):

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

## Agent surface

Every application is a subject `ui` at its agent endpoint ([omui.agent](agent)): the tree as snapshots and deltas, queries, actions, waits and checks, region pixels and SVG, `ui.timeline` and `ui.explain` for causes, transactions and dry runs, decided by openas. Catalogs: [omui.ops.xdef.ts](agent/omui.ops.xdef.ts), [tasks](agent/tasks.ops.xdef.ts), [generate](agent/generate.ops.xdef.ts); the command `omui` and `omui mcp` offer them; `describe` answers first. Skill: [agent/skill.omui.md](agent/skill.omui.md).

## Packages

Thirty-six library and tool packages, by group (with them: two size samples, a plugin sample, eleven examples, two component works); one row a package with its label is [docs/packages.md](docs/packages.md).

| Group | Packages |
|---|---|
| The tree and views | [core](core), [semantic](semantic), [view](view), [viewdoc](viewdoc), [expr](expr), [theme](theme) |
| Components | [components](components): `omui.ui.base`, `ui.canvas`, `ui.markdown`, `ui.timeline` |
| Scripts | [lang](lang): `omui.lang`, `lang.js`, `lang.ts` (TypeScript over the C ABI); [native](native) modules; [abi](abi) (`openmui.h`) |
| Hosts | [host](host): headless, SDL3 (and its GPU path), Web, terminal, Android |
| Agents and accessibility | [agent](agent), [accessibility](accessibility) (AT-SPI, UIA, NSAccessibility through AccessKit) |
| Running applications | [sdk](sdk) (`import omui;`), [player](player) and its designer slot's suite, [entry](entry) (the player and launcher programs) |
| Tools | [tools](tools): `omui`, `omui-gen`, `omui-mcp`, the build plugin, `omui-devtools` |
| Conformance and C++26 | [cts](cts) (the specification's level S), [reflect](reflect) |

## Status

Stable: the tree, views, components, scripts, desktop and Web hosts, headless, the agent surface, the SDK. Preview: the terminal and Android hosts, the launcher, runtime generation, the two component works. Experimental: `omui.reflect`. Labels and platforms: [docs/status.md](docs/status.md); errors: [docs/errors.md](docs/errors.md).

### Known limitations

- **Screen readers off Linux** (foundation): run against AT-SPI on Linux; UI Automation, NSAccessibility and the Web's implemented to the contract, unverified on machines.
- **Input methods on machines** (foundation): composition and candidates tested with synthetic events on every row; a real IME verified on Linux only.
- **A caret's blink is a hard cut** (part): drawn on or off, not faded on the runtime's clock.
- **A tree's chevron morphs instead of turning** (foundation): a matched morph interpolates in a line; a turn needs an arc path in hanim.
- **A lost GPU device** (foundation): the desktop host ends the application with a message (exit code 3); remaking the device is not done.
- **The GPU's first frame** (foundation): a window draws its first frames with the CPU and moves to its device at rest (Linux X11); macOS and Wayland as before, Windows unverified.

### Closure exceptions

- **6**: `omui.host.android` is tested by CI's Android job (example 01 packed as an APK and run on the emulator), not by a test of its own: a host test needs the emulator.

## In the system

Layer 3; the UI framework of [meng](https://github.com/meng-engine/meng), usable on its own. Depends on [mlibs](https://github.com/meng-engine/mlibs), [mpal](https://github.com/meng-engine/mpal), [mrender](https://github.com/meng-engine/mrender), [hanim](https://github.com/Sunrisepeak/hanim) and the [openmui specification](https://github.com/openlifa/openmui); never on a game layer. Used by [oweb](https://github.com/meng-engine/oweb), meng's bridge `meng.ui`, [Meng Studio](https://github.com/meng-engine/mstudio), the [showcase](https://github.com/meng-engine/showcase) and the [site](https://github.com/meng-engine/site). The train: [mui](https://github.com/Sunrisepeak/mui).

## Licence

Apache-2.0 (`LICENSE`); the specification's text is CC BY-SA 4.0.
