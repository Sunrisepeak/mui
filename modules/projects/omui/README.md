# omui

A UI framework in which one semantic tree drives pixels, strong motion, accessibility, agents and tests.

![The Markdown wall: a folder's documents as live windows on an infinite canvas](../../../showcase/markdown-wall/media/wall.png)

## Signature features

| Feature | Label | Evidence |
|---|---|---|
| One semantic tree drives pixels, accessibility, agents and tests, so they cannot disagree | stable | [semantic_test](tests/semantic/semantic_test.cpp), [sdl3_test](modules/host/sdl3/tests/sdl3/sdl3_test.cpp) |
| Agent-native: transactions, undo, dry runs, region pixels and authorisation (openas) built into the protocol, with tiers for development and release | stable | [agent_session_test](modules/agent/tests/agent/agent_session_test.cpp) |
| Strong motion with no animation code in components: any state change morphs (by node, meaning or glyph), interruptible and reducible, sampled at any time | stable | [motion_test](tests/view/motion_test.cpp), [component_motion_sweep_test](modules/viewdoc/tests/component_motion_sweep_test.cpp) |
| Headless pixels byte-identical across platforms and the Web | stable | [headless_test](modules/components/base/tests/headless_test.cpp), [the Web's drawing_test](modules/host/web/tests/drawing_test.cpp) |
| One tree, many renderings: window, terminal cells, a page's own HTML and Markdown read back without loss | stable | [terminal host](modules/host/terminal/README.md), [ui.markdown](modules/components/markdown/README.md) |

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

Every application is a subject `ui` at its agent endpoint ([omui.agent](modules/agent)): the tree as snapshots and deltas, queries, actions, waits and checks, region pixels and SVG, `ui.timeline` and `ui.explain` for causes, transactions and dry runs, decided by openas. Catalogs: [omui.ops.xdef.ts](modules/agent/omui.ops.xdef.ts), [jobs](modules/agent/jobs.ops.xdef.ts), [generate](modules/agent/generate.ops.xdef.ts); the command `omui` and `omui mcp` offer them; `describe` answers first. Tasks: [omui.ops.md](modules/agent/src/catalog/omui.ops.md).

## Packages

Thirty-four library and tool packages, by group (with them: two size samples, a plugin sample, eleven examples, two component works); one row a package with its label is [docs/packages.md](docs/packages.md).

| Group | Packages |
|---|---|
| The tree and views | the root package `omui.core` ([src](src): signals and input, the view, the semantic tree), [viewdoc](modules/viewdoc), [expr](modules/expr), [theme](modules/theme) |
| Components | [components](modules/components): `omui.ui.base`, `ui.canvas`, `ui.markdown`, `ui.timeline` |
| Scripts | [lang](modules/lang): `omui.lang`, `lang.js`, `lang.ts` (TypeScript over the C ABI); [native](modules/native) modules; [abi](modules/abi) (`openmui.h`) |
| Hosts | [host](modules/host): headless, SDL3 (and its GPU path), Web, terminal, Android |
| Agents and accessibility | [agent](modules/agent), [accessibility](modules/accessibility) (AT-SPI, UIA, NSAccessibility through AccessKit) |
| Running applications | [sdk](modules/sdk) (`import omui;`), [player](modules/player) and its designer slot's suite |
| Programs and tools | [apps](apps): `omui`, `omui-gen`, `omui-mcp`, the player and the launcher; [tools](tools): the build plugin, `omui-devtools` |
| Conformance and C++26 | [cts](modules/cts) (the specification's level S), [reflect](modules/reflect) |

## Status

Stable: the tree, views, components, scripts, desktop and Web hosts, headless, the agent surface, the SDK. Preview: the terminal and Android hosts, the launcher, runtime generation, the two component works. Experimental: `omui.reflect`. Labels and platforms: [docs/status.md](docs/status.md); errors: [docs/errors.md](docs/errors.md).

### Known limitations

- **Screen readers off Linux** (foundation): run against AT-SPI on Linux; UI Automation, NSAccessibility and the Web's implemented to the contract, unverified on machines.
- **Input methods on machines** (foundation): composition and candidates tested with synthetic events on every row; a real IME verified on Linux only.
- **A caret's blink is a hard cut** (part): drawn on or off, not faded on the runtime's clock.
- **A lost GPU device** (foundation): made again, the CPU drawing meanwhile; a third loss within a minute ends the application (exit code 3). A driver's reset and a resume from sleep on a machine are not run.
- **The GPU's first frame** (foundation): a window draws its first frames with the CPU and moves to its device at rest (Linux X11); macOS and Wayland as before, Windows unverified.

### Closure exceptions

- **6**: `omui.host.android` is tested by CI's Android job (example 01 packed as an APK and run on the emulator), not by a test of its own: a host test needs the emulator.

## In the system

Layer 3; the UI framework of [meng](https://github.com/meng-engine/meng), usable on its own. Depends on [mlibs](https://github.com/meng-engine/mlibs), [mpal](https://github.com/meng-engine/mpal), [mrender](https://github.com/meng-engine/mrender), [hanim](https://github.com/Sunrisepeak/hanim) and the [openmui specification](https://github.com/openlifa/openmui); never on a game layer. Used by [oweb](https://github.com/meng-engine/oweb), meng's bridge `meng.ui`, [Meng Studio](https://github.com/meng-engine/mstudio), the [showcase](https://github.com/meng-engine/showcase) and the [site](https://github.com/meng-engine/site).

## Licence

Apache-2.0 (`LICENSE`); the specification's text is CC BY-SA 4.0.
